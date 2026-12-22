#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UpdateChecker.h"
#include "VideoView.h"

class PlayPauseButton final : public juce::Button
{
public:
    PlayPauseButton() : juce::Button ("Play/Pause") {}
    void setShowsPause (bool pause) { if (pause != showsPause) { showsPause = pause; repaint(); } }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool showsPause = false;
};

class VideoSyncEditor final : public juce::AudioProcessorEditor,
                              private juce::Timer
{
public:
    explicit VideoSyncEditor (VideoSyncProcessor&);
    ~VideoSyncEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshControls();
    void chooseVideo();
    void commitOffsetText();
    void nudgeOffset (int frames);
    void applySizePreset (int id);
    void showMoreSettings();
    void refreshUpdateBanner();

    VideoSyncProcessor& videoProcessor;
    juce::LookAndFeel_V4 lookAndFeel;

    VideoView videoView;

    juce::TextButton loadButton { juce::String::fromUTF8 ("Video laden …") };
    PlayPauseButton playButton;
    juce::Label offsetLabel { {}, "Clip-Start" };
    juce::TextEditor offsetEditor;
    juce::TextButton nudgeBack { "<" }, nudgeForward { ">" };
    juce::ComboBox modeBox;
    juce::ToggleButton audioToggle { "Videoton" };
    juce::ComboBox sizeBox;
    juce::TextButton windowButton { "Eigenes Fenster" };
    juce::TextButton moreButton { juce::String::fromUTF8 ("Mehr …") };

    UpdateChecker updates;
    juce::Label updateLabel;
    juce::TextButton updateButton { "Herunterladen" }, updateDismiss { "Ausblenden" };

    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> fileChooser;
    int lastSettingsSerial = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VideoSyncEditor)
};
