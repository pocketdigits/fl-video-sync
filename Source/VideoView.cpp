#include "VideoView.h"
#include "PluginProcessor.h"
#include "TimeFormat.h"

VideoView::VideoView (VideoSyncProcessor& p, bool isInsideEditor)
    : processor (p), insideEditor (isInsideEditor)
{
    setOpaque (true);
    updateTimerRate();
}

VideoView::~VideoView()
{
    stopTimer();
}

bool VideoView::isVideoFile (const juce::File& file)
{
    return file.hasFileExtension (getVideoWildcard().removeCharacters ("*."));
}

void VideoView::updateTimerRate()
{
    int hz = 30;

    switch (processor.getSyncMode())
    {
        case VideoSyncProcessor::SyncMode::frameAccurate: hz = 60; break;
        case VideoSyncProcessor::SyncMode::balanced:      hz = 30; break;
        case VideoSyncProcessor::SyncMode::eco:           hz = 15; break;
    }

    if (hz != currentRateHz)
    {
        currentRateHz = hz;
        startTimerHz (hz);
    }
}

void VideoView::timerCallback()
{
    updateTimerRate();

    // Im Plugin-Fenster nichts zeichnen, solange das separate Fenster das Video zeigt.
    if (insideEditor && processor.isVideoWindowVisible())
    {
        if (lastOverlay != "window")
        {
            lastOverlay = "window";
            repaint();
        }

        return;
    }

    songTime = processor.getCurrentSongTime();
    videoTime = processor.songToVideoTime (songTime);

    auto& frames = processor.getFrameProvider();
    frames.setTargetTime (videoTime);

    const auto serial = frames.getFrameSerial();
    const auto overlay = TimeFormat::format (songTime) + TimeFormat::format (videoTime)
                       + processor.getVideoAudio().getMessage();

    if (serial != lastSerial || overlay != lastOverlay)
    {
        lastSerial = serial;
        lastOverlay = overlay;
        repaint();
    }
}

void VideoView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);

    auto area = getLocalBounds();
    const auto info = processor.getFrameProvider().getInfo();

    auto drawCentredText = [&] (const juce::String& text, float alpha = 0.75f)
    {
        g.setColour (juce::Colours::white.withAlpha (alpha));
        g.setFont (juce::FontOptions (16.0f));
        g.drawFittedText (text, area.reduced (24), juce::Justification::centred, 4);
    };

    if (insideEditor && processor.isVideoWindowVisible())
    {
        drawCentredText ("Das Video wird im separaten Fenster angezeigt.");
        return;
    }

    if (dragHover)
    {
        g.setColour (juce::Colour (0xff4fa3ff));
        g.drawRect (area, 3);
        drawCentredText ("Video hier ablegen", 0.9f);
        return;
    }

    if (info.loading)
    {
        drawCentredText (juce::String::fromUTF8 ("Video wird geladen …"));
        return;
    }

    if (! info.loaded)
    {
        drawCentredText (info.error.isNotEmpty()
                             ? info.error + juce::String::fromUTF8 ("\n\nÜber „Video laden …“ eine andere Datei wählen.")
                             : juce::String::fromUTF8 ("Kein Video geladen.\n\n„Video laden …“ klicken oder eine Videodatei hierher ziehen."));
        return;
    }

    double frameTime = 0.0;
    juce::uint32 serial = 0;
    const auto frame = processor.getFrameProvider().getCurrentFrame (frameTime, serial);

    const bool beforeStart = videoTime < 0.0;
    const bool afterEnd = videoTime > info.duration;

    if (frame.isValid() && ! beforeStart)
    {
        // Seitenverhältnis des Originals beibehalten (auch bei halber Auflösung im Sparmodus).
        const auto aspect = (float) info.width / (float) juce::jmax (1, info.height);
        auto target = area.toFloat();
        auto w = target.getWidth(), h = w / aspect;

        if (h > target.getHeight())
        {
            h = target.getHeight();
            w = h * aspect;
        }

        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (frame, target.withSizeKeepingCentre (w, h));
    }

    if (beforeStart)
        drawCentredText ("Das Video beginnt bei FL " + TimeFormat::format (-processor.getOffset()), 0.6f);

    // Zeitanzeige oben links
    const auto frameNumber = (juce::int64) std::floor (juce::jmax (0.0, videoTime) * info.frameRate + 1.0e-6);
    juce::String text;
    text << "FL " << TimeFormat::format (songTime)
         << "   Video " << TimeFormat::format (videoTime)
         << "   Bild " << frameNumber;

    if (afterEnd)
        text << "   (Videoende)";

    g.setFont (juce::FontOptions (13.0f));
    const auto textWidth = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 16;
    auto badge = juce::Rectangle<int> (8, 8, textWidth, 22);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (badge.toFloat(), 4.0f);
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.drawText (text, badge, juce::Justification::centred);

    // Status der Tonspur unten links
    const auto audioMessage = processor.getVideoAudio().getMessage();
    if (audioMessage.isNotEmpty() && processor.isVideoAudioEnabled())
    {
        const auto w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), audioMessage) + 16;
        auto status = juce::Rectangle<int> (8, getHeight() - 30, w, 22);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (status.toFloat(), 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawText (audioMessage, status, juce::Justification::centred);
    }
}

bool VideoView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && isVideoFile (juce::File (files[0]));
}

void VideoView::fileDragEnter (const juce::StringArray&, int, int)
{
    dragHover = true;
    repaint();
}

void VideoView::fileDragExit (const juce::StringArray&)
{
    dragHover = false;
    repaint();
}

void VideoView::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    processor.loadVideo (juce::File (files[0]));
    repaint();
}

//==============================================================================
VideoWindow::VideoWindow (VideoSyncProcessor& p)
    : juce::DocumentWindow ("FL Video Sync", juce::Colours::black,
                            juce::DocumentWindow::allButtons, true),
      processor (p)
{
    setUsingNativeTitleBar (true);
    setContentOwned (new VideoView (processor, false), false);
    setResizable (true, false);
    setResizeLimits (240, 135, 8000, 5000);

    const auto info = processor.getFrameProvider().getInfo();
    const int w = 960;
    const int h = info.width > 0 ? juce::roundToInt (w * (double) info.height / info.width) : 540;
    centreWithSize (w, juce::jlimit (135, 1200, h));
    setAlwaysOnTop (true);
}

void VideoWindow::closeButtonPressed()
{
    // Nicht sofort löschen (wir sind im eigenen Callback); der Prozessor räumt beim nächsten Öffnen auf.
    setVisible (false);
}
