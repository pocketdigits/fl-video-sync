#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <atomic>

// Tonspur des Videos: wird einmal im Hintergrund in eine WAV-Zwischendatei dekodiert und dann
// sample-genau passend zur FL-Studio-Position über den Plugin-Ausgang wiedergegeben.
class VideoAudio : private juce::Thread,
                   private juce::AsyncUpdater
{
public:
    enum class State { none, preparing, ready, noAudio, failed };

    VideoAudio();
    ~VideoAudio() override;

    void load (const juce::File& video);
    void unload();

    State getState() const noexcept { return state.load(); }
    juce::String getMessage() const;

    void prepare (int maximumBlockSize);

    // Audio-Thread: mischt die Tonspur ab videoTime (Sekunden) in den Puffer.
    void render (juce::AudioBuffer<float>& buffer, int numSamples, double videoTime, double hostSampleRate, float gain);

    std::function<void()> onStateChanged; // Message-Thread

private:
    void run() override;
    void handleAsyncUpdate() override;
    void setState (State newState, const juce::String& message);
    static juce::File getCacheFile (const juce::File& video);
    static void cleanUpCache();

    juce::SpinLock readerLock;
    std::unique_ptr<juce::MemoryMappedAudioFormatReader> reader; // geschützt durch readerLock

    juce::CriticalSection jobLock;
    juce::File jobFile;
    std::atomic<bool> cancel { false };
    std::atomic<State> state { State::none };
    juce::String message;

    juce::AudioBuffer<float> scratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VideoAudio)
};
