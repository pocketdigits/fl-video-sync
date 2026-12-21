// Automatischer Test (nur macOS): erzeugt ein Testvideo, in dem jedes Bild seine Nummer als
// Binärmuster trägt, plus eine Tonspur mit einem Klick bei genau 2,000 s. Danach wird geprüft,
// ob das Plugin zu jeder Timeline-Position das exakte Bild und den Ton sample-genau liefert.

#include "../Source/PluginProcessor.h"
#include "../Source/TimeFormat.h"

#import <AVFoundation/AVFoundation.h>
#include <random>

namespace
{
    const bool hd = std::getenv ("FLVS_TEST_HD") != nullptr;
    const int videoW = hd ? 1920 : 320, videoH = hd ? 1080 : 192, keyInterval = hd ? 250 : 60;
    constexpr int fps = 30, seconds = 12, bits = 10;
    constexpr double sampleRate = 48000.0, clickTime = 2.0;

    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        if (! ok)
        {
            ++failures;
            std::cout << "  FEHLER: " << what << std::endl;
        }
    }

    // --- Testvideo erzeugen ------------------------------------------------------------------
    bool writeTestVideo (const juce::File& file)
    {
        file.deleteFile();
        NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]];
        NSError* err = nil;
        AVAssetWriter* writer = [[AVAssetWriter alloc] initWithURL: url fileType: AVFileTypeMPEG4 error: &err];

        AVAssetWriterInput* video = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeVideo outputSettings: @{
            AVVideoCodecKey: AVVideoCodecTypeH264, AVVideoWidthKey: @(videoW), AVVideoHeightKey: @(videoH),
            AVVideoCompressionPropertiesKey: @{ AVVideoMaxKeyFrameIntervalKey: @(keyInterval) } }];
        AVAssetWriterInputPixelBufferAdaptor* adaptor = [AVAssetWriterInputPixelBufferAdaptor
            assetWriterInputPixelBufferAdaptorWithAssetWriterInput: video
                                       sourcePixelBufferAttributes: @{ (id) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
                                                                       (id) kCVPixelBufferWidthKey: @(videoW),
                                                                       (id) kCVPixelBufferHeightKey: @(videoH) }];

        AudioChannelLayout layout {};
        layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;
        AVAssetWriterInput* audio = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeAudio outputSettings: @{
            AVFormatIDKey: @(kAudioFormatMPEG4AAC), AVSampleRateKey: @(sampleRate), AVNumberOfChannelsKey: @2,
            AVEncoderBitRateKey: @192000, AVChannelLayoutKey: [NSData dataWithBytes: &layout length: sizeof (layout)] }];

        video.expectsMediaDataInRealTime = NO;
        audio.expectsMediaDataInRealTime = NO;
        [writer addInput: video];
        [writer addInput: audio];
        [writer startWriting];
        [writer startSessionAtSourceTime: kCMTimeZero];

        // Bild und Ton abwechselnd schreiben (AVAssetWriter verlangt verschachtelte Daten).
        const int totalFrames = fps * seconds;
        const int totalSamples = (int) (sampleRate * seconds);
        const int chunk = 1024;
        int frame = 0, audioPos = 0;

        auto appendFrame = [&]
        {
            // 10 Felder (schwarz/weiß) kodieren die Bildnummer.
            CVPixelBufferRef pb = nullptr;
            CVPixelBufferPoolCreatePixelBuffer (nullptr, adaptor.pixelBufferPool, &pb);
            CVPixelBufferLockBaseAddress (pb, 0);
            auto* base = (juce::uint8*) CVPixelBufferGetBaseAddress (pb);
            const auto stride = CVPixelBufferGetBytesPerRow (pb);

            for (int y = 0; y < videoH; ++y)
                for (int x = 0; x < videoW; ++x)
                {
                    const int bit = x / (videoW / bits);
                    const bool on = bit < bits && ((frame >> bit) & 1) != 0;
                    auto* px = base + (size_t) y * stride + (size_t) x * 4;
                    px[0] = px[1] = px[2] = on ? 235 : 20;
                    px[3] = 255;
                }

            CVPixelBufferUnlockBaseAddress (pb, 0);
            [adaptor appendPixelBuffer: pb withPresentationTime: CMTimeMake (frame, fps)];
            CVPixelBufferRelease (pb);
            ++frame;
        };

        auto appendAudio = [&]
        {
            // Stille mit einem kurzen Klick bei genau 2,000 s.
            const int start = audioPos;
            const int n = juce::jmin (chunk, totalSamples - start);
            std::vector<float> data ((size_t) n * 2, 0.0f);

            for (int i = 0; i < n; ++i)
            {
                const int s = start + i - (int) (clickTime * sampleRate);
                if (s >= 0 && s < 48)
                    data[(size_t) i * 2] = data[(size_t) i * 2 + 1] = 0.9f * std::sin (juce::MathConstants<float>::pi * (float) s / 48.0f);
            }

            AudioStreamBasicDescription asbd {};
            asbd.mSampleRate = sampleRate;
            asbd.mFormatID = kAudioFormatLinearPCM;
            asbd.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
            asbd.mBytesPerPacket = asbd.mBytesPerFrame = 8;
            asbd.mFramesPerPacket = 1;
            asbd.mChannelsPerFrame = 2;
            asbd.mBitsPerChannel = 32;

            CMAudioFormatDescriptionRef fmt = nullptr;
            CMAudioFormatDescriptionCreate (nullptr, &asbd, sizeof (layout), &layout, 0, nullptr, nullptr, &fmt);

            CMBlockBufferRef block = nullptr;
            const size_t bytes = data.size() * sizeof (float);
            CMBlockBufferCreateWithMemoryBlock (nullptr, nullptr, bytes, nullptr, nullptr, 0, bytes, 0, &block);
            CMBlockBufferReplaceDataBytes (data.data(), block, 0, bytes);

            CMSampleBufferRef sample = nullptr;
            CMAudioSampleBufferCreateReadyWithPacketDescriptions (nullptr, block, fmt, n, CMTimeMake (start, (int) sampleRate), nullptr, &sample);
            [audio appendSampleBuffer: sample];

            CFRelease (sample);
            CFRelease (block);
            CFRelease (fmt);
            audioPos += n;
        };

        // Zeitlimit: Auf Rechnern ohne Videokodierung (z. B. virtuelle Macs in der CI) bleibt der
        // Writer sonst endlos stehen.
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 120000.0;

        while (frame < totalFrames || audioPos < totalSamples)
        {
            if (juce::Time::getMillisecondCounterHiRes() > deadline)
            {
                [writer cancelWriting];
                return false;
            }

            bool progressed = false;

            if (frame < totalFrames && video.readyForMoreMediaData
                && (audioPos >= totalSamples || (double) frame / fps <= (double) audioPos / sampleRate + 0.1))
            {
                appendFrame();
                progressed = true;

                if (frame == totalFrames)
                    [video markAsFinished];
            }

            if (audioPos < totalSamples && audio.readyForMoreMediaData
                && (frame >= totalFrames || (double) audioPos / sampleRate <= (double) frame / fps + 0.1))
            {
                appendAudio();
                progressed = true;

                if (audioPos >= totalSamples)
                    [audio markAsFinished];
            }

            if (! progressed)
                [NSThread sleepForTimeInterval: 0.001];

            if (writer.status == AVAssetWriterStatusFailed)
                return false;
        }

        __block bool done = false;
        [writer finishWritingWithCompletionHandler: ^{ done = true; }];
        while (! done && juce::Time::getMillisecondCounterHiRes() < deadline)
            [NSThread sleepForTimeInterval: 0.01];

        return writer.status == AVAssetWriterStatusCompleted;
    }

    int decodeFrameNumber (const juce::Image& img)
    {
        int value = 0;
        const int cellW = img.getWidth() / bits;

        for (int bit = 0; bit < bits; ++bit)
            if (img.getPixelAt (bit * cellW + cellW / 2, img.getHeight() / 2).getBrightness() > 0.5f)
                value |= 1 << bit;

        return value;
    }

    struct FakePlayHead final : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setIsPlaying (playing);
            info.setTimeInSamples (samples);
            info.setTimeInSeconds ((double) samples / sampleRate);
            info.setBpm (120.0);
            return info;
        }

        juce::int64 samples = 0;
        bool playing = false;
    };

    // Wartet, bis der Decoder das Bild zur Zielzeit veröffentlicht hat; gibt die Bildnummer zurück.
    int frameAt (FrameProvider& frames, double t, double& waitedMs)
    {
        const auto expected = (int) std::floor (t * fps + 1.0e-6);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        frames.setTargetTime (t);

        int got = -1;
        while (juce::Time::getMillisecondCounterHiRes() - start < 3000.0)
        {
            double pts = 0.0;
            juce::uint32 serial = 0;
            const auto img = frames.getCurrentFrame (pts, serial);

            if (img.isValid())
            {
                got = decodeFrameNumber (img);
                if (got == expected)
                    break;
            }

            juce::Thread::sleep (1);
        }

        waitedMs = juce::Time::getMillisecondCounterHiRes() - start;
        return got;
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto testFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (hd ? "fl-video-sync-test-hd.mp4" : "fl-video-sync-test.mp4");
    std::cout << "Erzeuge Testvideo: " << testFile.getFullPathName() << std::endl;
    if (! writeTestVideo (testFile))
    {
        std::cout << "Testvideo konnte nicht erzeugt werden (keine Videokodierung verfügbar?)" << std::endl;

        // In der CI ohne Videokodierung: Tests überspringen statt fehlschlagen.
        if (std::getenv ("FLVS_SKIP_IF_NO_ENCODER") != nullptr)
        {
            std::cout << "TESTS ÜBERSPRUNGEN" << std::endl;
            return 0;
        }

        return 1;
    }

    VideoSyncProcessor processor;
    FakePlayHead playHead;
    processor.setPlayHead (&playHead);
    processor.setPlayConfigDetails (2, 2, sampleRate, 512);
    processor.prepareToPlay (sampleRate, 512);

    processor.loadVideo (testFile);

    auto& frames = processor.getFrameProvider();
    const auto loadStart = juce::Time::getMillisecondCounterHiRes();
    while ((frames.getInfo().loading || processor.getVideoAudio().getState() == VideoAudio::State::preparing)
           && juce::Time::getMillisecondCounterHiRes() - loadStart < 20000.0)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

    const auto info = frames.getInfo();
    std::cout << "Geladen: " << info.width << "x" << info.height << ", " << info.frameRate << " fps, "
              << info.duration << " s, Ton: " << (int) processor.getVideoAudio().getState() << std::endl;
    check (info.loaded, "Video nicht geladen: " + info.error);
    check (info.width == videoW && info.height == videoH, "falsche Bildgröße");
    check (std::abs (info.frameRate - fps) < 0.01, "falsche Bildrate");
    check (processor.getVideoAudio().getState() == VideoAudio::State::ready, "Tonspur nicht bereit");

    // 1) Abspielen: alle 1/60 s ein Ziel, wie der 60-Hz-Timer im Modus "Frame-genau".
    std::cout << "Test 1: fortlaufendes Abspielen (0 bis 10 s)" << std::endl;
    int wrong = 0;
    double worst = 0.0, total = 0.0;
    for (int i = 0; i < 600; ++i)
    {
        const double t = i / 60.0 + 0.001;
        double ms = 0.0;
        const int got = frameAt (frames, t, ms);
        if (got != (int) std::floor (t * fps)) ++wrong;
        worst = juce::jmax (worst, ms);
        total += ms;
    }
    std::cout << "  falsche Bilder: " << wrong << ", Ø " << total / 600.0 << " ms, max " << worst << " ms pro Bild" << std::endl;
    check (wrong == 0, "beim Abspielen falsche Bilder");

    // 2) Springen / Scrubbing: zufällige Positionen, auch rückwärts.
    std::cout << "Test 2: 200 zufällige Sprünge" << std::endl;
    std::mt19937 rng (42);
    std::uniform_real_distribution<double> dist (0.0, seconds - 0.1);
    wrong = 0; worst = 0.0; total = 0.0;
    for (int i = 0; i < 200; ++i)
    {
        const double t = std::floor (dist (rng) * fps) / fps + 0.004; // knapp nach Bildbeginn
        double ms = 0.0;
        const int got = frameAt (frames, t, ms);
        if (got != (int) std::floor (t * fps))
        {
            ++wrong;
            std::cout << "    t=" << t << " erwartet " << (int) std::floor (t * fps) << " bekommen " << got << std::endl;
        }
        worst = juce::jmax (worst, ms);
        total += ms;
    }
    std::cout << "  falsche Bilder: " << wrong << ", Ø " << total / 200.0 << " ms, max " << worst << " ms pro Sprung" << std::endl;
    check (wrong == 0, "beim Springen falsche Bilder");

    // 3) Einzelbild rückwärts (Grenzfall für Suchlauf rückwärts)
    std::cout << "Test 3: Bild für Bild rückwärts" << std::endl;
    wrong = 0;
    for (int f = 100; f > 60; --f)
    {
        double ms = 0.0;
        if (frameAt (frames, f / (double) fps + 0.002, ms) != f) ++wrong;
    }
    check (wrong == 0, "rückwärts falsche Bilder: " + juce::String (wrong));

    // 3b) Stopp mit Rücksprung: Sprung an eine Stelle, von dort abspielen, dann (wie FL beim Stoppen)
    //     zurück an genau dieselbe Stelle. Das Bild muss wieder dazu passen.
    std::cout << "Test 3b: Abspielen und Rücksprung an den Startpunkt" << std::endl;
    {
        double ms = 0.0;
        frameAt (frames, 6.0, ms);                       // irgendwo anders stehen
        const double startPoint = 2.0 + 0.4 / fps;       // Sprung zum Startpunkt (Suchlauf)
        frameAt (frames, startPoint, ms);
        for (int i = 1; i <= 90; ++i)                    // 1,5 s abspielen
            frameAt (frames, startPoint + i / 60.0, ms);
        const int got = frameAt (frames, startPoint, ms); // Stopp: zurück zum Startpunkt
        std::cout << "  erwartet " << (int) std::floor (startPoint * fps) << ", bekommen " << got << std::endl;
        check (got == (int) std::floor (startPoint * fps), "nach Rücksprung an den Startpunkt altes Bild");
    }

    // 4) Transport: FL-Position -> Videozeit (mit Clip-Start)
    std::cout << "Test 4: FL-Position und Clip-Start" << std::endl;
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    processor.setOffset (1.5);
    playHead.playing = false;
    playHead.samples = (juce::int64) (3.0 * sampleRate);
    buffer.clear();
    processor.processBlock (buffer, midi);
    const double song = processor.getCurrentSongTime();
    check (std::abs (song - 3.0) < 1.0e-6, "Songzeit im Stillstand falsch: " + juce::String (song));
    check (std::abs (processor.songToVideoTime (song) - 4.5) < 1.0e-6, "Clip-Start nicht angewendet");
    processor.setOffset (0.0);

    // 5) Ton: Klick muss bei FL 2,000 s liegen (sample-genau, ±2 Samples wegen AAC).
    std::cout << "Test 5: Videoton sample-genau" << std::endl;
    playHead.playing = true;
    const auto startSample = (juce::int64) ((clickTime - 0.1) * sampleRate);
    juce::int64 peakAt = -1;
    float peak = 0.0f;
    for (juce::int64 pos = startSample; pos < startSample + (juce::int64) (0.2 * sampleRate); pos += 512)
    {
        playHead.samples = pos;
        buffer.clear();
        processor.processBlock (buffer, midi);
        for (int i = 0; i < 512; ++i)
            if (std::abs (buffer.getSample (0, i)) > peak)
            {
                peak = std::abs (buffer.getSample (0, i));
                peakAt = pos + i;
            }
    }
    const auto expectedPeak = (juce::int64) (clickTime * sampleRate) + 24;
    std::cout << "  Klick bei Sample " << peakAt << " (erwartet ~" << expectedPeak << "), Pegel " << peak << std::endl;
    check (peak > 0.3f && std::abs (peakAt - expectedPeak) <= 4, "Ton nicht synchron");

    // 6) Ton aus
    processor.setVideoAudioEnabled (false);
    playHead.samples = (juce::int64) (clickTime * sampleRate);
    buffer.clear();
    processor.processBlock (buffer, midi);
    check (buffer.getMagnitude (0, 512) == 0.0f, "Videoton lässt sich nicht abschalten");

    // 7) Zustand speichern/laden
    std::cout << "Test 6: Projekt speichern/laden" << std::endl;
    processor.setOffset (-2.25);
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    VideoSyncProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (restored.getOffset() + 2.25) < 1.0e-9, "Clip-Start nicht wiederhergestellt");
    check (restored.getVideoFile() == testFile, "Videopfad nicht wiederhergestellt");
    check (! restored.isVideoAudioEnabled(), "Ton-Einstellung nicht wiederhergestellt");

    // 8) Zeitformat
    check (TimeFormat::parse ("1:30").value_or (0) == 90.0, "Parser 1:30");
    check (TimeFormat::parse ("-0:02,5").value_or (0) == -2.5, "Parser -0:02,5");
    check (TimeFormat::format (3725.25) == "1:02:05.250", "Format 1:02:05.250");

    // Optional: Bildschirmfoto der Oberfläche (FLVS_SNAPSHOT=/pfad/zum/bild.png)
    if (const char* snapshotPath = std::getenv ("FLVS_SNAPSHOT"))
    {
        processor.setOffset (0.0);
        processor.setVideoAudioEnabled (true);
        playHead.playing = false;
        playHead.samples = (juce::int64) (5.3 * sampleRate);
        processor.processBlock (buffer, midi);

        for (int width : { 960, 620 })
        {
            std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorIfNeeded());
            editor->setSize (width, width == 960 ? 640 : 460);
            editor->setVisible (true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            const auto shot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            juce::File out (juce::String (snapshotPath).replace (".png", "-" + juce::String (width) + ".png"));
            out.deleteFile();
            juce::FileOutputStream stream (out);
            juce::PNGImageFormat().writeImageToStream (shot, stream);
            processor.editorBeingDeleted (editor.get());
        }
    }

    processor.setPlayHead (nullptr);
    std::cout << (failures == 0 ? "ALLE TESTS BESTANDEN" : "TESTS FEHLGESCHLAGEN: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
