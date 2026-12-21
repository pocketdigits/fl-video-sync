#include "FrameProvider.h"

namespace
{
    constexpr double timeEpsilon = 1.0e-4;
    // Weiter entfernte Sprünge nach vorn werden per Suchlauf erledigt statt durch Vordekodieren.
    constexpr double maxForwardDecode = 1.5;
    constexpr int maxPoolSize = 8;
}

FrameProvider::FrameProvider() : juce::Thread ("FL Video Sync Decoder")
{
    startThread (juce::Thread::Priority::high);
}

FrameProvider::~FrameProvider()
{
    signalThreadShouldExit();
    wakeUp.signal();
    stopThread (5000);
    cancelPendingUpdate();
}

void FrameProvider::load (const juce::File& file)
{
    {
        const juce::ScopedLock sl (lock);
        pendingFile = file;
        loadRequested = true;
        unloadRequested = false;

        info = {};
        info.loading = true;
        info.file = file;
    }

    triggerAsyncUpdate();
    wakeUp.signal();
}

void FrameProvider::unload()
{
    {
        const juce::ScopedLock sl (lock);
        loadRequested = false;
        unloadRequested = true;
        info = {};
    }

    triggerAsyncUpdate();
    wakeUp.signal();
}

void FrameProvider::setTargetTime (double seconds)
{
    if (! juce::exactlyEqual (targetTime.exchange (seconds), seconds))
        wakeUp.signal();
}

void FrameProvider::setHalfResolution (bool shouldUseHalf)
{
    if (halfResolution.exchange (shouldUseHalf) != shouldUseHalf)
        wakeUp.signal();
}

FrameProvider::Info FrameProvider::getInfo() const
{
    const juce::ScopedLock sl (lock);
    return info;
}

juce::Image FrameProvider::getCurrentFrame (double& presentationTime, juce::uint32& serial) const
{
    const juce::ScopedLock sl (lock);
    presentationTime = publishedTime;
    serial = frameSerial.load();
    return publishedImage;
}

void FrameProvider::handleAsyncUpdate()
{
    if (onInfoChanged != nullptr)
        onInfoChanged();
}

void FrameProvider::setInfo (const Info& newInfo)
{
    {
        const juce::ScopedLock sl (lock);
        info = newInfo;
    }

    triggerAsyncUpdate();
}

void FrameProvider::publish (const Frame& frame)
{
    const juce::ScopedLock sl (lock);

    if (frame.image == publishedImage)
        return;

    publishedImage = frame.image;
    publishedTime = frame.time;
    ++frameSerial;
}

juce::Image FrameProvider::obtainImage (int w, int h)
{
    for (auto& img : imagePool)
        if (img.getReferenceCount() == 1 && img.getWidth() == w && img.getHeight() == h)
            return img;

    juce::Image img (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());

    if (imagePool.size() < maxPoolSize)
        imagePool.add (img);

    return img;
}

bool FrameProvider::decodeNext (Frame& into)
{
    const bool half = lastHalf;
    bool gotPixels = false;
    double time = 0.0;

    const bool ok = decoder->readFrame (time, [&] (const juce::uint8* pixels, int stride, int width, int height)
    {
        if (pixels == nullptr || width <= 0 || height <= 0)
            return;

        const int step = half ? 2 : 1;
        const int outW = juce::jmax (1, width / step);
        const int outH = juce::jmax (1, height / step);

        auto image = obtainImage (outW, outH);
        juce::Image::BitmapData dest (image, juce::Image::BitmapData::writeOnly);

        for (int y = 0; y < outH; ++y)
        {
            const auto* src = reinterpret_cast<const juce::uint32*> (pixels + (ptrdiff_t) (y * step) * stride);
            auto* dst = reinterpret_cast<juce::uint32*> (dest.getLinePointer (y));

            // BGRA im Speicher entspricht JUCEs ARGB-Format; Alphakanal fest auf deckend setzen.
            if (step == 1)
                for (int x = 0; x < outW; ++x)
                    dst[x] = src[x] | 0xff000000u;
            else
                for (int x = 0; x < outW; ++x)
                    dst[x] = src[x * 2] | 0xff000000u;
        }

        into.image = image;
        gotPixels = true;
    });

    if (! ok)
        return false;

    into.time = time;
    into.valid = gotPixels;
    return true;
}

void FrameProvider::openPending (const juce::File& file)
{
    Info newInfo;
    newInfo.file = file;

    decoder = VideoDecoder::create();
    juce::String error;

    if (! file.existsAsFile())
    {
        error = "Datei nicht gefunden: " + file.getFullPathName();
    }
    else if (decoder->open (file, error))
    {
        newInfo.loaded = true;
        newInfo.duration = decoder->getDuration();
        newInfo.frameRate = decoder->getFrameRate();
        newInfo.width = decoder->getWidth();
        newInfo.height = decoder->getHeight();
    }

    if (! newInfo.loaded)
    {
        decoder.reset();
        newInfo.error = error.isNotEmpty() ? error : juce::String (juce::String::fromUTF8 ("Das Video konnte nicht geöffnet werden."));
    }

    // Eine neuere Ladeanforderung hat Vorrang; dann diese Info verwerfen.
    {
        const juce::ScopedLock sl (lock);
        if (loadRequested || unloadRequested)
            return;
    }

    setInfo (newInfo);
}

void FrameProvider::run()
{
    double seekAnchor = -1.0;

    while (! threadShouldExit())
    {
        juce::File fileToLoad;
        bool doLoad = false, doUnload = false;

        {
            const juce::ScopedLock sl (lock);
            doLoad = std::exchange (loadRequested, false);
            doUnload = std::exchange (unloadRequested, false);
            fileToLoad = pendingFile;
        }

        if (doLoad || doUnload)
        {
            decoder.reset();
            current = {};
            next = {};
            endOfStream = false;
            seekAnchor = -1.0;
            {
                const juce::ScopedLock sl (lock);
                publishedImage = {};
                publishedTime = 0.0;
                ++frameSerial;
            }
            imagePool.clear();
        }

        if (doLoad)
            openPending (fileToLoad);

        if (decoder == nullptr)
        {
            wakeUp.wait (200);
            continue;
        }

        if (halfResolution.load() != lastHalf)
        {
            lastHalf = halfResolution.load();
            current = {};
            next = {};
        }

        const double duration = decoder->getDuration();
        const double frameDuration = 1.0 / juce::jmax (1.0, decoder->getFrameRate());
        auto clampTime = [&] (double t) { return juce::jlimit (0.0, juce::jmax (0.0, duration - frameDuration * 0.5), t); };

        double t = clampTime (targetTime.load());

        const bool backwards = current.valid && t < current.time - timeEpsilon && std::abs (t - seekAnchor) > timeEpsilon;
        const bool farAhead = current.valid && ! endOfStream && t > current.time + maxForwardDecode;

        if (! current.valid || backwards || farAhead)
        {
            decoder->seek (t);
            seekAnchor = t;
            current = {};
            next = {};
            endOfStream = false;

            if (! decodeNext (next))
            {
                endOfStream = true;
                wakeUp.wait (50);
                continue;
            }

            // Liegt das erste Bild nach dem Ziel (z. B. vor Videobeginn), dieses anzeigen.
            if (next.time > t + timeEpsilon)
            {
                current = std::move (next);
                next = {};
            }
        }

        if (! next.valid && ! endOfStream)
            if (! decodeNext (next))
                endOfStream = true;

        auto lastPublish = juce::Time::getMillisecondCounterHiRes();

        while (next.valid && next.time <= t + timeEpsilon && ! threadShouldExit())
        {
            current = std::move (next);
            next = {};

            // Das Bild stammt nicht mehr direkt aus dem letzten Suchlauf: ein späteres Ziel an der
            // alten Sprungstelle (z. B. FL springt beim Stoppen zurück) muss wieder suchen.
            seekAnchor = -1.0;

            if (! decodeNext (next))
            {
                endOfStream = true;
                break;
            }

            // Bei längerem Vordekodieren (Scrubbing) Zwischenbilder zeigen und neue Ziele beachten.
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (now - lastPublish > 40.0)
            {
                publish (current);
                lastPublish = now;

                const double newTarget = clampTime (targetTime.load());
                if (newTarget < current.time - timeEpsilon || newTarget > current.time + maxForwardDecode)
                    break;

                t = newTarget;
            }
        }

        if (current.valid)
            publish (current);

        // Nur schlafen, wenn das Ziel erreicht ist; sonst sofort weiterarbeiten.
        if (juce::exactlyEqual (clampTime (targetTime.load()), t))
            wakeUp.wait (100);
    }

    decoder.reset();
}
