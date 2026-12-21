#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "FrameProvider.h"
#include "VideoAudio.h"

class VideoWindow;

class VideoSyncProcessor final : public juce::AudioProcessor
{
public:
    enum class SyncMode { frameAccurate = 0, balanced = 1, eco = 2 };

    VideoSyncProcessor();
    ~VideoSyncProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Video ---------------------------------------------------------------------------------
    void loadVideo (const juce::File& file);
    FrameProvider& getFrameProvider() noexcept { return frames; }
    VideoAudio& getVideoAudio() noexcept { return videoAudio; }

    // Aktuelle FL-Studio-Position (Sekunden), wie sie gerade zu sehen/hören ist.
    double getCurrentSongTime();
    bool isRolling() const noexcept { return rolling.load() || localPlaying.load(); }
    bool isHostPlaying() const noexcept { return hostPlaying.load(); }
    bool hasHostTransport() const noexcept { return hasTransport.load(); }

    // Videozeit, die zur Songzeit gehört (Clip-Start eingerechnet).
    double songToVideoTime (double songTime) const noexcept { return songTime + offsetSeconds.load(); }

    // Play/Pause im Plugin: spielt das Video als Vorschau ab, solange FL Studio gestoppt ist.
    void toggleLocalPlayback();

    // --- Einstellungen --------------------------------------------------------------------------
    double getOffset() const noexcept { return offsetSeconds.load(); }
    void setOffset (double seconds);

    SyncMode getSyncMode() const noexcept { return (SyncMode) syncMode.load(); }
    void setSyncMode (SyncMode mode);

    bool isVideoAudioEnabled() const noexcept { return audioEnabled.load(); }
    void setVideoAudioEnabled (bool enabled) { audioEnabled = enabled; }

    float getVideoAudioGainDb() const noexcept { return audioGainDb.load(); }
    void setVideoAudioGainDb (float db) { audioGainDb = db; }

    double getPictureTrimMs() const noexcept { return pictureTrimMs.load(); }
    void setPictureTrimMs (double ms) { pictureTrimMs = ms; }

    juce::Point<int> getEditorSize() const noexcept { return editorSize; }
    void setEditorSize (juce::Point<int> size) { editorSize = size; }

    void showVideoWindow (bool shouldShow);
    bool isVideoWindowVisible() const;

    juce::File getVideoFile() const { return videoFile; }

    // Wird erhöht, wenn Einstellungen von außen (Projekt laden) geändert wurden.
    int getSettingsSerial() const noexcept { return settingsSerial.load(); }

private:
    FrameProvider frames;
    VideoAudio videoAudio;
    std::unique_ptr<VideoWindow> videoWindow;

    // Einstellungen
    std::atomic<double> offsetSeconds { 0.0 };
    std::atomic<int> syncMode { (int) SyncMode::balanced };
    std::atomic<bool> audioEnabled { true };
    std::atomic<float> audioGainDb { 0.0f };
    std::atomic<double> pictureTrimMs { 0.0 };
    juce::Point<int> editorSize { 960, 640 };
    juce::File videoFile;
    std::atomic<int> settingsSerial { 0 };

    // Transport, vom Audio-Thread geschrieben
    std::atomic<double> blockSongTime { 0.0 };
    std::atomic<double> blockTimestampMs { 0.0 };
    std::atomic<double> blockDuration { 0.0 };
    std::atomic<bool> rolling { false }, hostPlaying { false }, hasTransport { false };

    // Vorschau-Wiedergabe
    std::atomic<bool> localPlaying { false };
    std::atomic<double> localTime { 0.0 };
    double lastStoppedHostTime = -1.0;
    double lastUiAdvanceMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VideoSyncProcessor)
};
