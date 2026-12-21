#include "VideoDecoder.h"
#include <juce_audio_formats/juce_audio_formats.h>

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace
{
    // COM und Media Foundation sind pro Thread zu initialisieren. Das Objekt muss auf dem Thread
    // zerstört werden, auf dem es erzeugt wurde.
    struct MediaFoundationScope
    {
        MediaFoundationScope()
        {
            const auto hr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
            comInitialised = SUCCEEDED (hr);
            mfStarted = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE));
        }

        ~MediaFoundationScope()
        {
            if (mfStarted)      MFShutdown();
            if (comInitialised) CoUninitialize();
        }

        bool ok() const { return mfStarted; }

        bool comInitialised = false, mfStarted = false;
    };

    ComPtr<IMFSourceReader> openReader (const juce::File& file, bool videoProcessing)
    {
        ComPtr<IMFAttributes> attributes;
        if (FAILED (MFCreateAttributes (&attributes, 1)))
            return {};

        if (videoProcessing)
            attributes->SetUINT32 (MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);

        ComPtr<IMFSourceReader> reader;
        if (FAILED (MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), attributes.Get(), &reader)))
            return {};

        return reader;
    }

    class WindowsVideoDecoder final : public VideoDecoder
    {
    public:
        ~WindowsVideoDecoder() override
        {
            reader.Reset();
        }

        bool open (const juce::File& file, juce::String& error) override
        {
            if (! mf.ok())
            {
                error = juce::String::fromUTF8 ("Media Foundation ist auf diesem System nicht verfügbar.");
                return false;
            }

            reader = openReader (file, true);
            if (reader == nullptr)
            {
                error = juce::String::fromUTF8 ("Die Datei konnte nicht geöffnet werden (Format von Windows nicht unterstützt?).");
                return false;
            }

            reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
            if (FAILED (reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE)))
            {
                error = juce::String::fromUTF8 ("Die Datei enthält keine Videospur.");
                return false;
            }

            ComPtr<IMFMediaType> type;
            MFCreateMediaType (&type);
            type->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
            type->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);

            if (FAILED (reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, type.Get())))
            {
                error = juce::String::fromUTF8 ("Für dieses Videoformat ist unter Windows kein Decoder installiert.");
                return false;
            }

            if (! readFormat())
            {
                error = "Das Videoformat konnte nicht gelesen werden.";
                return false;
            }

            PROPVARIANT var;
            PropVariantInit (&var);
            if (SUCCEEDED (reader->GetPresentationAttribute ((DWORD) MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &var)))
                duration = (double) var.uhVal.QuadPart / 1.0e7;
            PropVariantClear (&var);

            if (duration <= 0.0)
            {
                error = juce::String::fromUTF8 ("Die Länge des Videos konnte nicht ermittelt werden.");
                return false;
            }

            return true;
        }

        double getDuration() const override  { return duration; }
        double getFrameRate() const override { return frameRate; }
        int getWidth() const override        { return (rotation % 180 == 0) ? width : height; }
        int getHeight() const override       { return (rotation % 180 == 0) ? height : width; }

        bool seek (double time) override
        {
            if (reader == nullptr)
                return false;

            PROPVARIANT var;
            InitPropVariantFromInt64 ((LONGLONG) (juce::jmax (0.0, time) * 1.0e7), &var);
            const auto hr = reader->SetCurrentPosition (GUID_NULL, var);
            PropVariantClear (&var);
            return SUCCEEDED (hr);
        }

        bool readFrame (double& presentationTime, const FrameCallback& onPixels) override
        {
            if (reader == nullptr)
                return false;

            for (int attempts = 0; attempts < 100; ++attempts)
            {
                DWORD flags = 0;
                LONGLONG timestamp = 0;
                ComPtr<IMFSample> sample;

                if (FAILED (reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr,
                                                &flags, &timestamp, &sample)))
                    return false;

                if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0 || (flags & MF_SOURCE_READERF_ERROR) != 0)
                    return false;

                if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) != 0)
                    readFormat();

                if (sample == nullptr)
                    continue; // Lücke im Datenstrom, nächstes Sample lesen

                presentationTime = (double) timestamp / 1.0e7;

                ComPtr<IMFMediaBuffer> buffer;
                if (FAILED (sample->ConvertToContiguousBuffer (&buffer)))
                    return false;

                BYTE* scan0 = nullptr;
                LONG pitch = 0;
                ComPtr<IMF2DBuffer> buffer2D;
                bool locked2D = false;
                BYTE* raw = nullptr;

                if (SUCCEEDED (buffer.As (&buffer2D)) && SUCCEEDED (buffer2D->Lock2D (&scan0, &pitch)))
                {
                    locked2D = true;
                }
                else
                {
                    DWORD maxLen = 0, curLen = 0;
                    if (FAILED (buffer->Lock (&raw, &maxLen, &curLen)))
                        return false;

                    pitch = defaultStride;
                    scan0 = pitch >= 0 ? raw : raw + (size_t) (-pitch) * (size_t) (frameHeight - 1);
                }

                const auto* first = scan0 + (ptrdiff_t) cropY * pitch + cropX * 4;
                deliver (first, (int) pitch, onPixels);

                if (locked2D)
                    buffer2D->Unlock2D();
                else
                    buffer->Unlock();

                return true;
            }

            return false;
        }

    private:
        bool readFormat()
        {
            ComPtr<IMFMediaType> actual;
            if (FAILED (reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, &actual)))
                return false;

            UINT32 w = 0, h = 0;
            if (FAILED (MFGetAttributeSize (actual.Get(), MF_MT_FRAME_SIZE, &w, &h)) || w == 0 || h == 0)
                return false;

            frameWidth = (int) w;
            frameHeight = (int) h;
            width = frameWidth;
            height = frameHeight;
            cropX = cropY = 0;

            // Viele H.264-Videos haben intern 1088 statt 1080 Zeilen; der sichtbare Bereich steht hier.
            MFVideoArea area {};
            if (SUCCEEDED (actual->GetBlob (MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8*) &area, sizeof (area), nullptr)))
            {
                if (area.Area.cx > 0 && area.Area.cy > 0)
                {
                    cropX = area.OffsetX.value;
                    cropY = area.OffsetY.value;
                    width = juce::jmin ((int) area.Area.cx, frameWidth - cropX);
                    height = juce::jmin ((int) area.Area.cy, frameHeight - cropY);
                }
            }

            UINT32 num = 0, den = 0;
            if (SUCCEEDED (MFGetAttributeRatio (actual.Get(), MF_MT_FRAME_RATE, &num, &den)) && num > 0 && den > 0)
                frameRate = (double) num / (double) den;

            UINT32 stride = 0;
            if (SUCCEEDED (actual->GetUINT32 (MF_MT_DEFAULT_STRIDE, &stride)))
                defaultStride = (LONG) (INT32) stride;
            else
                defaultStride = frameWidth * 4;

            UINT32 rot = 0;
            rotation = SUCCEEDED (actual->GetUINT32 (MF_MT_VIDEO_ROTATION, &rot)) ? (int) rot : 0;

            return true;
        }

        void deliver (const BYTE* first, int pitch, const FrameCallback& onPixels)
        {
            if (rotation == 0)
            {
                onPixels (first, pitch, width, height);
                return;
            }

            // Handyvideos: Drehung aus den Metadaten anwenden (im Uhrzeigersinn).
            const int outW = getWidth(), outH = getHeight();
            rotated.resize ((size_t) outW * (size_t) outH);

            for (int y = 0; y < height; ++y)
            {
                const auto* row = reinterpret_cast<const juce::uint32*> (first + (ptrdiff_t) y * pitch);

                for (int x = 0; x < width; ++x)
                {
                    int dx = x, dy = y;

                    if (rotation == 90)       { dx = height - 1 - y; dy = x; }
                    else if (rotation == 180) { dx = width - 1 - x;  dy = height - 1 - y; }
                    else if (rotation == 270) { dx = y;              dy = width - 1 - x; }

                    rotated[(size_t) dy * (size_t) outW + (size_t) dx] = row[x];
                }
            }

            onPixels (reinterpret_cast<const juce::uint8*> (rotated.data()), outW * 4, outW, outH);
        }

        MediaFoundationScope mf;
        ComPtr<IMFSourceReader> reader;

        double duration = 0.0, frameRate = 30.0;
        int width = 0, height = 0, frameWidth = 0, frameHeight = 0, cropX = 0, cropY = 0, rotation = 0;
        LONG defaultStride = 0;
        std::vector<juce::uint32> rotated;
    };
}

std::unique_ptr<VideoDecoder> VideoDecoder::create()
{
    return std::make_unique<WindowsVideoDecoder>();
}

bool extractVideoAudioToWav (const juce::File& video, const juce::File& wavOut,
                             const std::atomic<bool>& cancel, juce::String& error)
{
    MediaFoundationScope mf;
    if (! mf.ok())
    {
        error = juce::String::fromUTF8 ("Media Foundation ist auf diesem System nicht verfügbar.");
        return false;
    }

    auto reader = openReader (video, false);
    if (reader == nullptr)
    {
        error = juce::String::fromUTF8 ("Die Tonspur konnte nicht geöffnet werden.");
        return false;
    }

    reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED (reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE)))
    {
        error = "Das Video hat keine Tonspur.";
        return false;
    }

    ComPtr<IMFMediaType> type;
    MFCreateMediaType (&type);
    type->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    type->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float);

    if (FAILED (reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, type.Get())))
    {
        error = juce::String::fromUTF8 ("Für das Tonformat ist unter Windows kein Decoder installiert.");
        return false;
    }

    ComPtr<IMFMediaType> actual;
    reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, &actual);

    const auto sourceChannels = (int) MFGetAttributeUINT32 (actual.Get(), MF_MT_AUDIO_NUM_CHANNELS, 2);
    const auto sampleRate = (double) MFGetAttributeUINT32 (actual.Get(), MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000);

    if (sourceChannels <= 0 || sampleRate <= 0.0)
    {
        error = juce::String::fromUTF8 ("Das Tonformat wird nicht unterstützt.");
        return false;
    }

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
                                                   .withNumChannels (2)
                                                   .withBitsPerSample (16));
    if (writer == nullptr)
    {
        error = "Die Audio-Zwischendatei konnte nicht angelegt werden.";
        return false;
    }

    juce::AudioBuffer<float> buffer (2, 4096);
    bool failed = false;
    juce::int64 framesWritten = 0;

    while (! cancel.load())
    {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        ComPtr<IMFSample> sample;

        if (FAILED (reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, &timestamp, &sample)))
        {
            failed = true;
            break;
        }

        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
            break;

        if (sample == nullptr)
            continue;

        ComPtr<IMFMediaBuffer> mediaBuffer;
        if (FAILED (sample->ConvertToContiguousBuffer (&mediaBuffer)))
            continue;

        BYTE* data = nullptr;
        DWORD maxLen = 0, curLen = 0;
        if (FAILED (mediaBuffer->Lock (&data, &maxLen, &curLen)))
            continue;

        if (framesWritten == 0 && timestamp > 0)
        {
            // Tonspur beginnt später als das Video: mit Stille auffüllen, damit alles synchron bleibt.
            auto silence = (juce::int64) ((double) timestamp / 1.0e7 * sampleRate);
            buffer.setSize (2, 4096, false, false, true);
            buffer.clear();

            while (silence > 0)
            {
                const auto n = (int) juce::jmin<juce::int64> (silence, 4096);
                writer->writeFromAudioSampleBuffer (buffer, 0, n);
                silence -= n;
                framesWritten += n;
            }
        }

        const auto* interleaved = reinterpret_cast<const float*> (data);
        const int frames = (int) (curLen / (sizeof (float) * (DWORD) sourceChannels));
        framesWritten += frames;
        buffer.setSize (2, frames, false, false, true);

        auto* left = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);

        for (int i = 0; i < frames; ++i)
        {
            const auto* f = interleaved + (size_t) i * (size_t) sourceChannels;

            if (sourceChannels == 1)
            {
                left[i] = right[i] = f[0];
            }
            else if (sourceChannels >= 6)
            {
                // 5.1 (L, R, C, LFE, Ls, Rs) auf Stereo heruntermischen
                left[i]  = 0.5f * (f[0] + 0.707f * f[2] + 0.707f * f[4]);
                right[i] = 0.5f * (f[1] + 0.707f * f[2] + 0.707f * f[5]);
            }
            else
            {
                left[i] = f[0];
                right[i] = f[1];
            }
        }

        mediaBuffer->Unlock();
        writer->writeFromAudioSampleBuffer (buffer, 0, frames);
    }

    writer.reset();

    if (cancel.load() || failed)
    {
        wavOut.deleteFile();
        if (failed)
            error = "Die Tonspur konnte nicht dekodiert werden.";
        return false;
    }

    return true;
}
