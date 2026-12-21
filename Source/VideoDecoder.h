#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <atomic>
#include <functional>
#include <memory>

// Plattformunabhängige Schnittstelle zum Dekodieren von Videodateien.
// Implementierungen: VideoDecoder_mac.mm (AVFoundation), VideoDecoder_win.cpp (Media Foundation).
class VideoDecoder
{
public:
    virtual ~VideoDecoder() = default;

    virtual bool open (const juce::File& file, juce::String& error) = 0;

    virtual double getDuration() const = 0;      // Sekunden
    virtual double getFrameRate() const = 0;     // Bilder pro Sekunde (Schätzung, falls variabel)
    virtual int getWidth() const = 0;
    virtual int getHeight() const = 0;

    // Positioniert den Leser so, dass der nächste readFrame() ein Bild <= time liefert
    // (in der Regel das vorherige Schlüsselbild).
    virtual bool seek (double time) = 0;

    // Liest das nächste Bild in Dekodierreihenfolge der Präsentation.
    // pixels: BGRA, 4 Byte pro Pixel, Zeilenabstand "stride" (kann negativ sein).
    // Gibt false am Dateiende oder bei Fehlern zurück.
    using FrameCallback = std::function<void (const juce::uint8* pixels, int stride, int width, int height)>;
    virtual bool readFrame (double& presentationTime, const FrameCallback& onPixels) = 0;

    static std::unique_ptr<VideoDecoder> create();
};

// Schreibt die erste Tonspur des Videos als WAV (16 Bit). Gibt false zurück, wenn keine
// Tonspur existiert oder das Dekodieren fehlschlägt.
bool extractVideoAudioToWav (const juce::File& video, const juce::File& wavOut,
                             const std::atomic<bool>& cancel, juce::String& error);
