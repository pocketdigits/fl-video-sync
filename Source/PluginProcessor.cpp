#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "VideoView.h"

VideoSyncProcessor::VideoSyncProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    setSyncMode (SyncMode::balanced);
}

VideoSyncProcessor::~VideoSyncProcessor()
{
    videoWindow.reset();
}

bool VideoSyncProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == out;
}

void VideoSyncProcessor::prepareToPlay (double, int samplesPerBlock)
{
    videoAudio.prepare (samplesPerBlock);
}

void VideoSyncProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const double sampleRate = getSampleRate();

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (sampleRate <= 0.0)
        return;

    bool playing = false, havePosition = false;
    double song = 0.0;

    if (auto* playHead = getPlayHead())
    {
        if (const auto pos = playHead->getPosition())
        {
            playing = pos->getIsPlaying();

            if (const auto samples = pos->getTimeInSamples())
            {
                song = (double) *samples / sampleRate;
                havePosition = true;
            }
            else if (const auto seconds = pos->getTimeInSeconds())
            {
                song = *seconds;
                havePosition = true;
            }
            else if (const auto ppq = pos->getPpqPosition())
            {
                if (const auto bpm = pos->getBpm(); bpm.hasValue() && *bpm > 0.0)
                {
                    song = *ppq * 60.0 / *bpm;
                    havePosition = true;
                }
            }
        }
    }

    hasTransport = havePosition;
    hostPlaying = playing;

    double effective = 0.0;

    if (playing)
    {
        // FL Studio spielt: Timeline hat immer Vorrang.
        localPlaying = false;
        localTime = song;
        lastStoppedHostTime = -1.0;
        effective = song;
    }
    else
    {
        // Gestoppt: Wird die Abspielposition verschoben/gescrubbt, springt das Video mit.
        if (havePosition && std::abs (song - lastStoppedHostTime) > 1.0e-9)
        {
            localTime = song;
            lastStoppedHostTime = song;
        }

        effective = localTime.load();

        if (localPlaying.load())
            localTime = effective + numSamples / sampleRate;
    }

    const bool isRollingNow = playing || localPlaying.load();

    blockSongTime = effective;
    blockDuration = numSamples / sampleRate;
    rolling = isRollingNow;
    blockTimestampMs = juce::Time::getMillisecondCounterHiRes();

    if (audioEnabled.load() && isRollingNow)
        videoAudio.render (buffer, numSamples, songToVideoTime (effective), sampleRate,
                           juce::Decibels::decibelsToGain (audioGainDb.load()));
}

double VideoSyncProcessor::getCurrentSongTime()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double sinceBlock = now - blockTimestampMs.load();

    if (sinceBlock > 250.0)
    {
        // FL Studio ruft das Plugin gerade nicht auf (z. B. im Stillstand): Vorschau selbst weiterzählen.
        if (localPlaying.load())
            localTime = localTime.load() + juce::jlimit (0.0, 0.1, (now - lastUiAdvanceMs) / 1000.0);

        lastUiAdvanceMs = now;
        return localTime.load() + pictureTrimMs.load() / 1000.0;
    }

    lastUiAdvanceMs = now;
    double t = blockSongTime.load();

    // Zwischen zwei Audioblöcken weiterrechnen; der gerade berechnete Block ist erst einen
    // Puffer später zu hören.
    if (rolling.load())
        t += juce::jmin (sinceBlock, 250.0) / 1000.0 - blockDuration.load();

    return t + pictureTrimMs.load() / 1000.0;
}

void VideoSyncProcessor::toggleLocalPlayback()
{
    if (hostPlaying.load())
        return;

    lastUiAdvanceMs = juce::Time::getMillisecondCounterHiRes();
    localPlaying = ! localPlaying.load();
}

void VideoSyncProcessor::loadVideo (const juce::File& file)
{
    videoFile = file;
    frames.load (file);
    videoAudio.load (file);
}

void VideoSyncProcessor::setOffset (double seconds)
{
    offsetSeconds = seconds;
}

void VideoSyncProcessor::setSyncMode (SyncMode mode)
{
    syncMode = (int) mode;
    frames.setHalfResolution (mode == SyncMode::eco);
}

void VideoSyncProcessor::showVideoWindow (bool shouldShow)
{
    if (shouldShow)
    {
        if (videoWindow == nullptr)
            videoWindow = std::make_unique<VideoWindow> (*this);

        videoWindow->setVisible (true);
        videoWindow->toFront (true);
    }
    else if (videoWindow != nullptr)
    {
        videoWindow->setVisible (false);
    }

    ++settingsSerial;
}

bool VideoSyncProcessor::isVideoWindowVisible() const
{
    return videoWindow != nullptr && videoWindow->isVisible();
}

void VideoSyncProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("FLVideoSync");
    state.setProperty ("version", 1, nullptr);
    state.setProperty ("video", videoFile.getFullPathName(), nullptr);
    state.setProperty ("offset", offsetSeconds.load(), nullptr);
    state.setProperty ("mode", syncMode.load(), nullptr);
    state.setProperty ("audio", audioEnabled.load(), nullptr);
    state.setProperty ("gainDb", audioGainDb.load(), nullptr);
    state.setProperty ("trimMs", pictureTrimMs.load(), nullptr);
    state.setProperty ("width", editorSize.x, nullptr);
    state.setProperty ("height", editorSize.y, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VideoSyncProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType ("FLVideoSync"))
        return;

    offsetSeconds = (double) state.getProperty ("offset", 0.0);
    setSyncMode ((SyncMode) juce::jlimit (0, 2, (int) state.getProperty ("mode", (int) SyncMode::balanced)));
    audioEnabled = (bool) state.getProperty ("audio", true);
    audioGainDb = (float) (double) state.getProperty ("gainDb", 0.0);
    pictureTrimMs = (double) state.getProperty ("trimMs", 0.0);
    editorSize = { (int) state.getProperty ("width", 960), (int) state.getProperty ("height", 640) };

    const juce::String path = state.getProperty ("video", {}).toString();
    const juce::File file = path.isNotEmpty() ? juce::File (path) : juce::File();

    if (file != videoFile)
    {
        if (file == juce::File())
        {
            videoFile = juce::File();
            frames.unload();
            videoAudio.unload();
        }
        else
        {
            loadVideo (file);
        }
    }

    ++settingsSerial;
}

juce::AudioProcessorEditor* VideoSyncProcessor::createEditor()
{
    return new VideoSyncEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VideoSyncProcessor();
}
