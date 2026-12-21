#pragma once

#include "VideoDecoder.h"
#include <juce_events/juce_events.h>

// Liefert zu einer gewünschten Videozeit das passende Einzelbild.
// Dekodiert auf einem eigenen Thread: beim Abspielen fortlaufend, bei Sprüngen per Suchlauf
// zum vorherigen Schlüsselbild und anschließendem Vordekodieren bis zum exakten Bild.
class FrameProvider : private juce::Thread,
                      private juce::AsyncUpdater
{
public:
    struct Info
    {
        bool loaded = false;
        bool loading = false;
        juce::String error;
        juce::File file;
        double duration = 0.0, frameRate = 30.0;
        int width = 0, height = 0;
    };

    FrameProvider();
    ~FrameProvider() override;

    void load (const juce::File& file);
    void unload();

    // Gewünschte Position im Video (Sekunden). Darf beliebig oft aufgerufen werden.
    void setTargetTime (double seconds);
    void setHalfResolution (bool shouldUseHalf);

    Info getInfo() const;

    // Aktuelles Bild samt Zeitstempel; serial ändert sich bei jedem neuen Bild.
    juce::Image getCurrentFrame (double& presentationTime, juce::uint32& serial) const;
    juce::uint32 getFrameSerial() const noexcept { return frameSerial.load(); }

    std::function<void()> onInfoChanged; // wird auf dem Message-Thread aufgerufen

private:
    struct Frame
    {
        juce::Image image;
        double time = 0.0;
        bool valid = false;
    };

    void run() override;
    void handleAsyncUpdate() override;
    void openPending (const juce::File& file);
    bool decodeNext (Frame& into);
    juce::Image obtainImage (int w, int h);
    void publish (const Frame& frame);
    void setInfo (const Info& newInfo);

    std::unique_ptr<VideoDecoder> decoder; // wird nur auf dem Dekodier-Thread benutzt

    mutable juce::CriticalSection lock;
    Info info;
    juce::File pendingFile;
    bool loadRequested = false, unloadRequested = false;

    juce::Image publishedImage;
    double publishedTime = 0.0;
    std::atomic<juce::uint32> frameSerial { 0 };

    std::atomic<double> targetTime { 0.0 };
    std::atomic<bool> halfResolution { false };
    juce::WaitableEvent wakeUp;

    // Nur auf dem Dekodier-Thread
    Frame current, next;
    bool endOfStream = false;
    bool lastHalf = false;
    juce::Array<juce::Image> imagePool;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FrameProvider)
};
