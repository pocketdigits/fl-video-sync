#include "VideoAudio.h"
#include "VideoDecoder.h"

VideoAudio::VideoAudio() : juce::Thread ("FL Video Sync Audio")
{
    startThread (juce::Thread::Priority::low);
}

VideoAudio::~VideoAudio()
{
    cancel = true;
    signalThreadShouldExit();
    notify();
    stopThread (10000);
    cancelPendingUpdate();
}

void VideoAudio::load (const juce::File& video)
{
    unload(); // bricht auch eine laufende Extraktion ab

    {
        const juce::ScopedLock sl (jobLock);
        jobFile = video;
    }

    setState (State::preparing, juce::String::fromUTF8 ("Tonspur wird vorbereitet …"));
    notify();
}

void VideoAudio::unload()
{
    std::unique_ptr<juce::MemoryMappedAudioFormatReader> old;

    cancel = true;

    {
        const juce::SpinLock::ScopedLockType sl (readerLock);
        std::swap (old, reader);
    }

    {
        const juce::ScopedLock sl (jobLock);
        jobFile = juce::File();
    }
    setState (State::none, {});
}

juce::String VideoAudio::getMessage() const
{
    const juce::ScopedLock sl (jobLock);
    return message;
}

void VideoAudio::setState (State newState, const juce::String& newMessage)
{
    {
        const juce::ScopedLock sl (jobLock);
        message = newMessage;
    }

    state = newState;
    triggerAsyncUpdate();
}

void VideoAudio::handleAsyncUpdate()
{
    if (onStateChanged != nullptr)
        onStateChanged();
}

void VideoAudio::prepare (int maximumBlockSize)
{
    // Platz für Resampling bis Faktor 8 (z. B. 96-kHz-Ton in einem 12-kHz-Projekt).
    scratch.setSize (2, juce::jmax (1, maximumBlockSize) * 8 + 16, false, true, false);
}

juce::File VideoAudio::getCacheFile (const juce::File& video)
{
    const auto key = video.getFullPathName()
                   + "|" + juce::String (video.getSize())
                   + "|" + juce::String (video.getLastModificationTime().toMilliseconds());

    return juce::File::getSpecialLocation (juce::File::tempDirectory)
               .getChildFile ("FL Video Sync")
               .getChildFile (juce::String::toHexString (key.hashCode64()) + ".wav");
}

void VideoAudio::cleanUpCache()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("FL Video Sync");
    const auto cutoff = juce::Time::getCurrentTime() - juce::RelativeTime::days (14);

    for (const auto& entry : juce::RangedDirectoryIterator (dir, false, "*.wav;*.part"))
        if (entry.getModificationTime() < cutoff)
            entry.getFile().deleteFile();
}

void VideoAudio::run()
{
    cleanUpCache();

    while (! threadShouldExit())
    {
        juce::File video;

        {
            const juce::ScopedLock sl (jobLock);
            video = std::exchange (jobFile, juce::File());

            if (video != juce::File())
                cancel = false;
        }

        if (video == juce::File())
        {
            wait (-1);
            continue;
        }

        const auto cacheFile = getCacheFile (video);
        cacheFile.getParentDirectory().createDirectory();

        if (! cacheFile.existsAsFile())
        {
            const auto partFile = cacheFile.withFileExtension ("part");
            juce::String error;

            if (! extractVideoAudioToWav (video, partFile, cancel, error))
            {
                partFile.deleteFile();

                if (! cancel.load())
                    setState (error.contains ("keine Tonspur") ? State::noAudio : State::failed, error);

                continue;
            }

            partFile.moveFileTo (cacheFile);
        }
        else
        {
            cacheFile.setLastModificationTime (juce::Time::getCurrentTime()); // für die Cache-Bereinigung
        }

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::MemoryMappedAudioFormatReader> newReader (wav.createMemoryMappedReader (cacheFile));

        if (newReader == nullptr || ! newReader->mapEntireFile())
        {
            setState (State::failed, "Die Tonspur konnte nicht geladen werden.");
            continue;
        }

        // Datei vorab in den Speicher holen, damit der Audio-Thread nicht auf die Festplatte wartet.
        for (juce::int64 i = 0; i < newReader->lengthInSamples && ! cancel.load(); i += 1024)
            newReader->touchSample (i);

        if (cancel.load())
            continue;

        {
            const juce::SpinLock::ScopedLockType sl (readerLock);
            std::swap (reader, newReader);
        }

        setState (State::ready, {});
    }
}

void VideoAudio::render (juce::AudioBuffer<float>& buffer, int numSamples, double videoTime, double hostSampleRate, float gain)
{
    const juce::SpinLock::ScopedTryLockType sl (readerLock);

    if (! sl.isLocked() || reader == nullptr || hostSampleRate <= 0.0 || numSamples <= 0)
        return;

    const double sourceRate = reader->sampleRate;
    const double ratio = sourceRate / hostSampleRate;
    const double startPos = videoTime * sourceRate;
    const auto firstSample = (juce::int64) std::floor (startPos);
    const double fraction = startPos - (double) firstSample;
    const int needed = (int) std::ceil (fraction + numSamples * ratio) + 2;

    if (needed > scratch.getNumSamples() || firstSample + needed < 0 || firstSample > reader->lengthInSamples)
        return;

    reader->read (scratch.getArrayOfWritePointers(), 2, firstSample, needed);

    const int outChannels = buffer.getNumChannels();

    for (int ch = 0; ch < outChannels; ++ch)
    {
        const auto* src = scratch.getReadPointer (juce::jmin (ch, 1));
        const auto* srcRight = scratch.getReadPointer (1);
        auto* out = buffer.getWritePointer (ch);
        const bool mono = outChannels == 1;

        for (int i = 0; i < numSamples; ++i)
        {
            const double pos = fraction + i * ratio;
            const int idx = (int) pos;
            const float f = (float) (pos - idx);

            float value = src[idx] + f * (src[idx + 1] - src[idx]);

            if (mono)
                value = 0.5f * (value + srcRight[idx] + f * (srcRight[idx + 1] - srcRight[idx]));

            out[i] += gain * value;
        }
    }
}
