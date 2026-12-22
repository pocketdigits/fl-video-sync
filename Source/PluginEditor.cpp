#include "PluginEditor.h"
#include "TimeFormat.h"

namespace
{
    constexpr int rowHeight = 30;
    constexpr int barPadding = 8;
    constexpr int itemGap = 3;
    constexpr int updateBannerHeight = 38;

    const juce::Colour background (0xff1c1d21);
    const juce::Colour panel (0xff26282e);
    const juce::Colour accent (0xff4fa3ff);

    // Weitere Einstellungen im Aufklapp-Fenster („Mehr …“)
    class SettingsPanel final : public juce::Component
    {
    public:
        SettingsPanel (VideoSyncProcessor& p, bool checkForUpdates, std::function<void (bool)> onUpdatesToggled)
            : videoProcessor (p)
        {
            updateToggle.setToggleState (checkForUpdates, juce::dontSendNotification);
            updateToggle.setTooltip (juce::String::fromUTF8 ("Fragt höchstens einmal am Tag bei GitHub nach der neuesten Version. "
                                     "Es werden keine Daten über dich gesendet und nichts automatisch installiert."));
            updateToggle.onClick = [this, onUpdatesToggled] { onUpdatesToggled (updateToggle.getToggleState()); };
            addAndMakeVisible (updateToggle);

            gainSlider.setRange (-60.0, 12.0, 0.5);
            gainSlider.setTextValueSuffix (" dB");
            gainSlider.setValue (videoProcessor.getVideoAudioGainDb(), juce::dontSendNotification);
            gainSlider.onValueChange = [this] { videoProcessor.setVideoAudioGainDb ((float) gainSlider.getValue()); };
            gainSlider.setTooltip (juce::String::fromUTF8 ("Lautstärke des Videotons im FL-Mixer."));

            trimSlider.setRange (-500.0, 500.0, 1.0);
            trimSlider.setTextValueSuffix (" ms");
            trimSlider.setValue (videoProcessor.getPictureTrimMs(), juce::dontSendNotification);
            trimSlider.onValueChange = [this] { videoProcessor.setPictureTrimMs (trimSlider.getValue()); };
            trimSlider.setTooltip (juce::String::fromUTF8 ("Verschiebt nur das Bild gegenüber dem Ton, falls es wegen der "
                                   "Audio-Latenz minimal zu früh oder zu spät wirkt."));

            for (auto* s : { &gainSlider, &trimSlider })
            {
                s->setSliderStyle (juce::Slider::LinearHorizontal);
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
                addAndMakeVisible (*s);
            }

            for (auto* l : { &gainLabel, &trimLabel, &infoLabel })
                addAndMakeVisible (*l);

            const auto info = videoProcessor.getFrameProvider().getInfo();
            juce::String text;
            text << "FL Video Sync " << JucePlugin_VersionString << "\n";

            if (info.loaded)
                text << info.file.getFileName() << "\n"
                     << info.width << " x " << info.height << ", "
                     << juce::String (info.frameRate, 2) << juce::String::fromUTF8 (" fps, Länge ") << TimeFormat::format (info.duration);
            else
                text << "Kein Video geladen";

            infoLabel.setText (text, juce::dontSendNotification);
            infoLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.6f));
            infoLabel.setJustificationType (juce::Justification::topLeft);

            setSize (380, 200);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (10);

            auto row = area.removeFromTop (26);
            gainLabel.setBounds (row.removeFromLeft (110));
            gainSlider.setBounds (row);
            area.removeFromTop (6);

            row = area.removeFromTop (26);
            trimLabel.setBounds (row.removeFromLeft (110));
            trimSlider.setBounds (row);
            area.removeFromTop (10);

            updateToggle.setBounds (area.removeFromTop (26));
            area.removeFromTop (6);

            infoLabel.setBounds (area);
        }

    private:
        VideoSyncProcessor& videoProcessor;
        juce::Slider gainSlider, trimSlider;
        juce::ToggleButton updateToggle { "Bei neuen Versionen benachrichtigen" };
        juce::Label gainLabel { {}, "Videoton" }, trimLabel { {}, "Bild-Feinabgleich" }, infoLabel;
    };
}

//==============================================================================
void PlayPauseButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto bounds = getLocalBounds().toFloat().reduced (1.0f);

    g.setColour (down ? accent.darker (0.3f) : (highlighted ? accent.brighter (0.15f) : accent));
    g.fillRoundedRectangle (bounds, 4.0f);

    auto icon = bounds.withSizeKeepingCentre (12.0f, 12.0f);
    g.setColour (juce::Colours::white.withAlpha (isEnabled() ? 1.0f : 0.4f));

    if (showsPause)
    {
        g.fillRect (icon.removeFromLeft (4.0f));
        g.fillRect (icon.removeFromRight (4.0f));
    }
    else
    {
        juce::Path triangle;
        triangle.addTriangle (icon.getX() + 1.0f, icon.getY(), icon.getX() + 1.0f, icon.getBottom(),
                              icon.getRight(), icon.getCentreY());
        g.fillPath (triangle);
    }
}

//==============================================================================
VideoSyncEditor::VideoSyncEditor (VideoSyncProcessor& p)
    : AudioProcessorEditor (p), videoProcessor (p), videoView (p, true)
{
    lookAndFeel.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    lookAndFeel.setColour (juce::TextButton::buttonColourId, panel.brighter (0.1f));
    lookAndFeel.setColour (juce::TextButton::buttonOnColourId, accent);
    lookAndFeel.setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.1f));
    lookAndFeel.setColour (juce::TextEditor::backgroundColourId, panel.brighter (0.1f));
    lookAndFeel.setColour (juce::ToggleButton::tickColourId, accent);
    lookAndFeel.setColour (juce::Slider::thumbColourId, accent);
    lookAndFeel.setColour (juce::ResizableWindow::backgroundColourId, background);
    setLookAndFeel (&lookAndFeel);

    addAndMakeVisible (videoView);

    loadButton.onClick = [this] { chooseVideo(); };
    loadButton.setTooltip (juce::String::fromUTF8 ("Videodatei öffnen (MP4, MOV …). Du kannst ein Video auch auf das Bild ziehen."));

    playButton.onClick = [this] { videoProcessor.toggleLocalPlayback(); };
    playButton.setTooltip (juce::String::fromUTF8 ("Vorschau abspielen/anhalten, solange FL Studio gestoppt ist. "
                           "Läuft FL Studio, folgt das Video immer der Timeline."));

    offsetLabel.setJustificationType (juce::Justification::centredRight);
    offsetLabel.setTooltip (juce::String::fromUTF8 ("Welche Stelle des Videos bei FL 0:00 zu sehen ist. Beispiel: 0:10 heißt "
                            "FL 0:00 = Video 0:10. Negativ: Das Video beginnt später in der Timeline."));

    offsetEditor.setJustification (juce::Justification::centred);
    offsetEditor.setTooltip (offsetLabel.getTooltip() + "\nFormat: Sekunden, m:ss.mmm oder h:mm:ss");
    offsetEditor.setSelectAllWhenFocused (true);
    offsetEditor.onReturnKey = [this] { commitOffsetText(); unfocusAllComponents(); };
    offsetEditor.onFocusLost = [this] { commitOffsetText(); };
    offsetEditor.onEscapeKey = [this] { refreshControls(); unfocusAllComponents(); };

    nudgeBack.onClick = [this] { nudgeOffset (-1); };
    nudgeForward.onClick = [this] { nudgeOffset (1); };
    nudgeBack.setTooltip (juce::String::fromUTF8 ("Clip-Start ein Bild früher"));
    nudgeForward.setTooltip (juce::String::fromUTF8 ("Clip-Start ein Bild später"));

    modeBox.addItem ("Frame-genau", 1);
    modeBox.addItem ("Ausgewogen", 2);
    modeBox.addItem ("Sparsam", 3);
    modeBox.setTooltip (juce::String::fromUTF8 ("Frame-genau: jedes Bild in voller Auflösung, 60 Aktualisierungen/s.\n"
                        "Ausgewogen: volle Auflösung, 30 Aktualisierungen/s (empfohlen).\n"
                        "Sparsam: halbe Auflösung, 15 Aktualisierungen/s, für schwächere Rechner.\n"
                        "Das angezeigte Bild passt in jedem Modus zur Timeline-Position."));
    modeBox.onChange = [this]
    {
        if (modeBox.getSelectedId() > 0)
            videoProcessor.setSyncMode ((VideoSyncProcessor::SyncMode) (modeBox.getSelectedId() - 1));
    };

    audioToggle.setTooltip (juce::String::fromUTF8 ("Ton des Videos synchron über diesen Mixer-Kanal ausgeben."));
    audioToggle.onClick = [this] { videoProcessor.setVideoAudioEnabled (audioToggle.getToggleState()); };

    sizeBox.setTextWhenNothingSelected (juce::String::fromUTF8 ("Größe"));
    sizeBox.addItem ("640 x 360", 1);
    sizeBox.addItem ("960 x 540", 2);
    sizeBox.addItem ("1280 x 720", 3);
    sizeBox.addItem ("1600 x 900", 4);
    sizeBox.addSeparator();
    sizeBox.addItem ("An Video anpassen", 5);
    sizeBox.setTooltip (juce::String::fromUTF8 ("Größe des Plugin-Fensters. Du kannst das Fenster auch an der Ecke unten rechts ziehen."));
    sizeBox.onChange = [this]
    {
        applySizePreset (sizeBox.getSelectedId());
        sizeBox.setSelectedId (0, juce::dontSendNotification);
    };

    windowButton.setClickingTogglesState (false);
    windowButton.setTooltip ("Video in einem eigenen, frei skalierbaren Fenster zeigen (z. B. auf einem zweiten Bildschirm).");
    windowButton.onClick = [this]
    {
        videoProcessor.showVideoWindow (! videoProcessor.isVideoWindowVisible());
        refreshControls();
    };

    moreButton.setTooltip (juce::String::fromUTF8 ("Lautstärke des Videotons, Bild-Feinabgleich und Videoinfos"));
    moreButton.onClick = [this] { showMoreSettings(); };

    for (juce::Component* c : { (juce::Component*) &loadButton, (juce::Component*) &playButton,
                                (juce::Component*) &offsetLabel, (juce::Component*) &offsetEditor,
                                (juce::Component*) &nudgeBack, (juce::Component*) &nudgeForward,
                                (juce::Component*) &modeBox, (juce::Component*) &audioToggle,
                                (juce::Component*) &sizeBox, (juce::Component*) &windowButton,
                                (juce::Component*) &moreButton })
        addAndMakeVisible (c);

    updateLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    updateButton.setColour (juce::TextButton::buttonColourId, background);
    updateDismiss.setColour (juce::TextButton::buttonColourId, accent.darker (0.6f));
    updateButton.onClick = [] { UpdateChecker::getDownloadPage().launchInDefaultBrowser(); };
    updateDismiss.setTooltip (juce::String::fromUTF8 ("Hinweis für diese Version ausblenden"));
    updateDismiss.onClick = [this] { updates.dismissBanner(); };
    addChildComponent (updateLabel);
    addChildComponent (updateButton);
    addChildComponent (updateDismiss);

    setResizable (true, true);
    setResizeLimits (560, 380, 4000, 3000);

    const auto size = videoProcessor.getEditorSize();
    setSize (juce::jlimit (560, 4000, size.x), juce::jlimit (380, 3000, size.y));

    refreshControls();

    updates.onChange = [this] { refreshUpdateBanner(); };
    refreshUpdateBanner();
    updates.checkIfDue();

    startTimerHz (15);
}

VideoSyncEditor::~VideoSyncEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void VideoSyncEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    if (updateLabel.isVisible())
    {
        g.setColour (accent.darker (0.6f));
        g.fillRect (getLocalBounds().removeFromTop (updateBannerHeight));
    }
}

namespace
{
    struct BarItem { juce::Component* component; int width; };

    // Ordnet die Bedienelemente in Zeilen an (bricht bei schmalem Fenster um) und gibt die Höhe zurück.
    int layoutBar (const std::vector<BarItem>& items, juce::Rectangle<int> area)
    {
        juce::FlexBox box;
        box.flexWrap = juce::FlexBox::Wrap::wrap;
        box.justifyContent = juce::FlexBox::JustifyContent::center;
        box.alignContent = juce::FlexBox::AlignContent::flexStart;

        for (const auto& item : items)
            box.items.add (juce::FlexItem (*item.component)
                               .withWidth ((float) item.width)
                               .withHeight ((float) rowHeight)
                               .withMargin ((float) itemGap));

        box.performLayout (area.withHeight (10000).toFloat());

        int bottom = area.getY();
        for (const auto& item : box.items)
            bottom = juce::jmax (bottom, (int) std::ceil (item.currentBounds.getBottom() + itemGap));

        return bottom - area.getY();
    }
}

void VideoSyncEditor::resized()
{
    const std::vector<BarItem> items {
        { &loadButton, 112 }, { &playButton, 40 },
        { &offsetLabel, 66 }, { &offsetEditor, 96 }, { &nudgeBack, 28 }, { &nudgeForward, 28 },
        { &modeBox, 118 }, { &audioToggle, 92 }, { &sizeBox, 92 }, { &windowButton, 118 }, { &moreButton, 72 }
    };

    auto area = getLocalBounds();

    if (updateLabel.isVisible())
    {
        auto banner = area.removeFromTop (updateBannerHeight).reduced (barPadding, 5);
        updateDismiss.setBounds (banner.removeFromRight (96));
        banner.removeFromRight (6);
        updateButton.setBounds (banner.removeFromRight (120));
        updateLabel.setBounds (banner);
    }

    const auto barWidthArea = area.reduced (barPadding, 0);
    const int barHeight = layoutBar (items, barWidthArea.withY (0)) + 2 * barPadding - 2 * itemGap;

    auto bar = area.removeFromBottom (barHeight).reduced (barPadding - itemGap, barPadding - itemGap);
    layoutBar (items, bar);

    videoView.setBounds (area);
    videoProcessor.setEditorSize ({ getWidth(), getHeight() });
}

void VideoSyncEditor::timerCallback()
{
    playButton.setShowsPause (videoProcessor.isRolling());
    playButton.setEnabled (! videoProcessor.isHostPlaying());

    if (videoProcessor.getSettingsSerial() != lastSettingsSerial)
        refreshControls();

    windowButton.setToggleState (videoProcessor.isVideoWindowVisible(), juce::dontSendNotification);
}

void VideoSyncEditor::refreshControls()
{
    lastSettingsSerial = videoProcessor.getSettingsSerial();

    if (! offsetEditor.hasKeyboardFocus (true))
        offsetEditor.setText (TimeFormat::format (videoProcessor.getOffset()), juce::dontSendNotification);

    modeBox.setSelectedId ((int) videoProcessor.getSyncMode() + 1, juce::dontSendNotification);
    audioToggle.setToggleState (videoProcessor.isVideoAudioEnabled(), juce::dontSendNotification);
    windowButton.setToggleState (videoProcessor.isVideoWindowVisible(), juce::dontSendNotification);

    const auto size = videoProcessor.getEditorSize();
    if (size.x != getWidth() || size.y != getHeight())
        setSize (juce::jlimit (560, 4000, size.x), juce::jlimit (380, 3000, size.y));
}

void VideoSyncEditor::chooseVideo()
{
    auto start = videoProcessor.getVideoFile();
    if (! start.existsAsFile())
        start = juce::File::getSpecialLocation (juce::File::userMoviesDirectory);

    fileChooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Video auswählen"), start, VideoView::getVideoWildcard());
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = juce::Component::SafePointer<VideoSyncEditor> (this)] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (safeThis != nullptr && file.existsAsFile())
                                      safeThis->videoProcessor.loadVideo (file);
                              });
}

void VideoSyncEditor::commitOffsetText()
{
    if (const auto seconds = TimeFormat::parse (offsetEditor.getText()))
        videoProcessor.setOffset (*seconds);

    offsetEditor.setText (TimeFormat::format (videoProcessor.getOffset()), juce::dontSendNotification);
}

void VideoSyncEditor::nudgeOffset (int frames)
{
    const auto info = videoProcessor.getFrameProvider().getInfo();
    const double fps = info.loaded && info.frameRate > 0.0 ? info.frameRate : 30.0;

    videoProcessor.setOffset (videoProcessor.getOffset() + frames / fps);
    offsetEditor.setText (TimeFormat::format (videoProcessor.getOffset()), juce::dontSendNotification);
}

void VideoSyncEditor::applySizePreset (int id)
{
    int videoW = 0, videoH = 0;

    switch (id)
    {
        case 1: videoW = 640;  videoH = 360; break;
        case 2: videoW = 960;  videoH = 540; break;
        case 3: videoW = 1280; videoH = 720; break;
        case 4: videoW = 1600; videoH = 900; break;
        case 5:
        {
            const auto info = videoProcessor.getFrameProvider().getInfo();
            videoW = getWidth();
            videoH = info.width > 0 ? juce::roundToInt (videoW * (double) info.height / info.width) : videoView.getHeight();
            break;
        }
        default: return;
    }

    const int barHeight = getHeight() - videoView.getHeight();
    setSize (juce::jlimit (560, 4000, videoW), juce::jlimit (380, 3000, videoH + barHeight));
}

void VideoSyncEditor::showMoreSettings()
{
    juce::CallOutBox::launchAsynchronously (std::make_unique<SettingsPanel> (videoProcessor, updates.isEnabled(),
                                                [safeThis = juce::Component::SafePointer<VideoSyncEditor> (this)] (bool on)
                                                {
                                                    if (safeThis != nullptr)
                                                        safeThis->updates.setEnabled (on);
                                                }),
                                            moreButton.getScreenBounds(), nullptr);
}

void VideoSyncEditor::refreshUpdateBanner()
{
    const bool show = updates.shouldShowBanner();
    updateLabel.setText (juce::String::fromUTF8 ("Neue Version ") + updates.getLatestVersion()
                             + juce::String::fromUTF8 (" verfügbar (installiert: ") + JucePlugin_VersionString + ")",
                         juce::dontSendNotification);

    for (juce::Component* c : { (juce::Component*) &updateLabel, (juce::Component*) &updateButton, (juce::Component*) &updateDismiss })
        c->setVisible (show);

    resized();
    repaint();
}
