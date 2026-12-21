#pragma once

#include <juce_core/juce_core.h>
#include <optional>

namespace TimeFormat
{
    // 83.5 -> "1:23.500", 3725 -> "1:02:05.000", -2 -> "-0:02.000"
    inline juce::String format (double seconds)
    {
        const bool negative = seconds < 0.0;
        auto totalMs = (juce::int64) std::llround (std::abs (seconds) * 1000.0);

        const auto ms = (int) (totalMs % 1000); totalMs /= 1000;
        const auto s  = (int) (totalMs % 60);   totalMs /= 60;
        const auto m  = (int) (totalMs % 60);
        const auto h  = (int) (totalMs / 60);

        juce::String result (negative ? "-" : "");

        if (h > 0)
            result << h << ":" << juce::String (m).paddedLeft ('0', 2);
        else
            result << m;

        return result << ":" << juce::String (s).paddedLeft ('0', 2) << "." << juce::String (ms).paddedLeft ('0', 3);
    }

    // Akzeptiert "10", "10.5", "1:30", "1:02:05.25", "-0:05", auch mit Komma statt Punkt.
    inline std::optional<double> parse (juce::String text)
    {
        text = text.trim().replaceCharacter (',', '.');
        if (text.isEmpty())
            return {};

        const bool negative = text.startsWithChar ('-');
        if (negative)
            text = text.substring (1).trim();

        juce::StringArray parts;
        parts.addTokens (text, ":", {});

        if (parts.isEmpty() || parts.size() > 3)
            return {};

        double total = 0.0;

        for (const auto& part : parts)
        {
            if (part.isEmpty() || ! part.containsOnly ("0123456789."))
                return {};

            total = total * 60.0 + part.getDoubleValue();
        }

        return negative ? -total : total;
    }
}
