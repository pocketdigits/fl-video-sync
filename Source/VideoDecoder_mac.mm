#include "VideoDecoder.h"
#include <juce_audio_formats/juce_audio_formats.h>

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>

// Die synchronen AVAsset-Eigenschaften sind seit macOS 13 als veraltet markiert, funktionieren
// aber weiterhin und passen hier besser als die asynchronen Varianten (eigener Dekodier-Thread).
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace
{
    CMTime toCMTime (double seconds) { return CMTimeMakeWithSeconds (seconds, 90000); }

    class MacVideoDecoder final : public VideoDecoder
    {
    public:
        ~MacVideoDecoder() override { closeReader(); }

        bool open (const juce::File& file, juce::String& error) override
        {
            @autoreleasepool
            {
                NSURL* url = [NSURL fileURLWithPath: juceStringToNS (file.getFullPathName())];
                asset = [AVURLAsset URLAssetWithURL: url options: @{ AVURLAssetPreferPreciseDurationAndTimingKey: @YES }];

                NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType: AVMediaTypeVideo];
                if (tracks.count == 0)
                {
                    error = juce::String::fromUTF8 ("Die Datei enthält keine Videospur oder das Format wird von macOS nicht unterstützt.");
                    asset = nil;
                    return false;
                }

                AVAssetTrack* track = tracks.firstObject;
                // Übernimmt Drehung (z. B. Handyvideos im Hochformat) und Bildgröße automatisch.
                composition = [AVVideoComposition videoCompositionWithPropertiesOfAsset: asset];

                width  = (int) composition.renderSize.width;
                height = (int) composition.renderSize.height;
                frameRate = track.nominalFrameRate > 0 ? track.nominalFrameRate : 30.0;
                duration = CMTimeGetSeconds (asset.duration);

                if (width <= 0 || height <= 0 || ! std::isfinite (duration))
                {
                    error = "Das Video konnte nicht gelesen werden.";
                    asset = nil;
                    return false;
                }

                return seek (0.0);
            }
        }

        double getDuration() const override  { return duration; }
        double getFrameRate() const override { return frameRate; }
        int getWidth() const override        { return width; }
        int getHeight() const override       { return height; }

        bool seek (double time) override
        {
            @autoreleasepool
            {
                closeReader();

                NSError* err = nil;
                reader = [[AVAssetReader alloc] initWithAsset: asset error: &err];
                if (reader == nil)
                    return false;

                reader.timeRange = CMTimeRangeMake (toCMTime (juce::jlimit (0.0, duration, time)), kCMTimePositiveInfinity);

                NSDictionary* settings = @{ (id) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) };
                NSArray* videoTracks = [asset tracksWithMediaType: AVMediaTypeVideo];
                output = [AVAssetReaderVideoCompositionOutput assetReaderVideoCompositionOutputWithVideoTracks: videoTracks
                                                                                                 videoSettings: settings];
                output.videoComposition = composition;
                output.alwaysCopiesSampleData = NO;

                if (! [reader canAddOutput: output])
                {
                    closeReader();
                    return false;
                }

                [reader addOutput: output];

                if (! [reader startReading])
                {
                    closeReader();
                    return false;
                }

                return true;
            }
        }

        bool readFrame (double& presentationTime, const FrameCallback& onPixels) override
        {
            @autoreleasepool
            {
                if (reader == nil || reader.status != AVAssetReaderStatusReading)
                    return false;

                CMSampleBufferRef sample = [output copyNextSampleBuffer];
                if (sample == nullptr)
                    return false;

                presentationTime = CMTimeGetSeconds (CMSampleBufferGetPresentationTimeStamp (sample));

                if (CVImageBufferRef image = CMSampleBufferGetImageBuffer (sample))
                {
                    CVPixelBufferLockBaseAddress (image, kCVPixelBufferLock_ReadOnly);

                    onPixels ((const juce::uint8*) CVPixelBufferGetBaseAddress (image),
                              (int) CVPixelBufferGetBytesPerRow (image),
                              (int) CVPixelBufferGetWidth (image),
                              (int) CVPixelBufferGetHeight (image));

                    CVPixelBufferUnlockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
                }

                CFRelease (sample);
                return true;
            }
        }

    private:
        static NSString* juceStringToNS (const juce::String& s) { return [NSString stringWithUTF8String: s.toRawUTF8()]; }

        void closeReader()
        {
            if (reader != nil && reader.status == AVAssetReaderStatusReading)
                [reader cancelReading];

            reader = nil;
            output = nil;
        }

        AVURLAsset* asset = nil;
        AVVideoComposition* composition = nil;
        AVAssetReader* reader = nil;
        AVAssetReaderVideoCompositionOutput* output = nil;

        double duration = 0.0, frameRate = 30.0;
        int width = 0, height = 0;
    };
}

std::unique_ptr<VideoDecoder> VideoDecoder::create()
{
    return std::make_unique<MacVideoDecoder>();
}

bool extractVideoAudioToWav (const juce::File& video, const juce::File& wavOut,
                             const std::atomic<bool>& cancel, juce::String& error)
{
    @autoreleasepool
    {
        constexpr double sampleRate = 48000.0;
        constexpr int numChannels = 2;

        NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: video.getFullPathName().toRawUTF8()]];
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL: url options: nil];
        NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType: AVMediaTypeAudio];

        if (tracks.count == 0)
        {
            error = "Das Video hat keine Tonspur.";
            return false;
        }

        NSError* err = nil;
        AVAssetReader* reader = [[AVAssetReader alloc] initWithAsset: asset error: &err];
        if (reader == nil)
        {
            error = juce::String::fromUTF8 ("Die Tonspur konnte nicht geöffnet werden.");
            return false;
        }

        AudioChannelLayout layout {};
        layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;

        NSDictionary* settings = @{
            AVFormatIDKey: @(kAudioFormatLinearPCM),
            AVLinearPCMBitDepthKey: @32,
            AVLinearPCMIsFloatKey: @YES,
            AVLinearPCMIsNonInterleaved: @NO,
            AVLinearPCMIsBigEndianKey: @NO,
            AVSampleRateKey: @(sampleRate),
            AVNumberOfChannelsKey: @(numChannels),
            AVChannelLayoutKey: [NSData dataWithBytes: &layout length: sizeof (layout)]
        };

        // Mischt alle Tonspuren zusammen, wie ein normaler Player sie abspielen würde.
        AVAssetReaderAudioMixOutput* output = [AVAssetReaderAudioMixOutput assetReaderAudioMixOutputWithAudioTracks: tracks
                                                                                                    audioSettings: settings];
        if (! [reader canAddOutput: output])
        {
            error = juce::String::fromUTF8 ("Das Tonformat wird nicht unterstützt.");
            return false;
        }

        [reader addOutput: output];
        [reader startReading];

        wavOut.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (wavOut);
        if (! static_cast<juce::FileOutputStream*> (stream.get())->openedOk())
        {
            error = "Die Audio-Zwischendatei konnte nicht angelegt werden.";
            return false;
        }

        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (sampleRate)
                                                       .withNumChannels (numChannels)
                                                       .withBitsPerSample (16));
        if (writer == nullptr)
        {
            error = "Die Audio-Zwischendatei konnte nicht angelegt werden.";
            return false;
        }

        juce::AudioBuffer<float> buffer (numChannels, 4096);

        while (! cancel.load())
        {
            @autoreleasepool
            {
                CMSampleBufferRef sample = [output copyNextSampleBuffer];
                if (sample == nullptr)
                    break;

                CMBlockBufferRef block = CMSampleBufferGetDataBuffer (sample);
                size_t length = 0;
                char* data = nullptr;

                if (block != nullptr
                    && CMBlockBufferGetDataPointer (block, 0, nullptr, &length, &data) == kCMBlockBufferNoErr)
                {
                    const auto* interleaved = reinterpret_cast<const float*> (data);
                    const int frames = (int) (length / (sizeof (float) * numChannels));
                    buffer.setSize (numChannels, frames, false, false, true);

                    for (int ch = 0; ch < numChannels; ++ch)
                    {
                        auto* dest = buffer.getWritePointer (ch);
                        for (int i = 0; i < frames; ++i)
                            dest[i] = interleaved[i * numChannels + ch];
                    }

                    writer->writeFromAudioSampleBuffer (buffer, 0, frames);
                }

                CFRelease (sample);
            }
        }

        if (cancel.load())
        {
            [reader cancelReading];
            writer.reset();
            wavOut.deleteFile();
            return false;
        }

        if (reader.status == AVAssetReaderStatusFailed)
        {
            writer.reset();
            wavOut.deleteFile();
            error = "Die Tonspur konnte nicht dekodiert werden.";
            return false;
        }

        return true;
    }
}

#pragma clang diagnostic pop
