#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class VideoSyncProcessor;

// Zeigt das zur FL-Studio-Position passende Videobild. Wird im Plugin-Fenster und im
// separaten Videofenster verwendet.
class VideoView final : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
{
public:
    VideoView (VideoSyncProcessor& processor, bool isInsideEditor);
    ~VideoView() override;

    void paint (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

    static bool isVideoFile (const juce::File& file);
    static juce::String getVideoWildcard() { return "*.mp4;*.mov;*.m4v;*.avi;*.wmv;*.mkv;*.mpg;*.mpeg"; }

private:
    void timerCallback() override;
    void updateTimerRate();

    VideoSyncProcessor& processor;
    const bool insideEditor;

    juce::uint32 lastSerial = 0;
    juce::String lastOverlay;
    double songTime = 0.0, videoTime = 0.0;
    int currentRateHz = 0;
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VideoView)
};

// Separates, frei skalierbares Videofenster (z. B. für einen zweiten Bildschirm).
class VideoWindow final : public juce::DocumentWindow
{
public:
    explicit VideoWindow (VideoSyncProcessor& processor);
    void closeButtonPressed() override;

private:
    VideoSyncProcessor& processor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VideoWindow)
};
