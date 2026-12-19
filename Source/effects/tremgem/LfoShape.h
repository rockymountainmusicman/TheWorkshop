#pragma once
#include <juce_core/juce_core.h>
#include <cmath>

// Shared by the audio code and the editor's waveform display.
namespace tg
{
constexpr int kTable = 64;                 // points in the drawable "Free" wave
enum Shape { Sine = 0, Triangle, Square, SawUp, SawDown, Free };

// Returns the tremolo level at a phase (0..1): 1 = full volume, 0 = silent.
inline float evalShape (int shape, float ph, const float* table)
{
    ph -= std::floor (ph);
    switch (shape)
    {
        case Sine:     return 0.5f + 0.5f * std::cos (juce::MathConstants<float>::twoPi * ph);
        case Triangle: return std::abs (2.0f * ph - 1.0f);
        case Square:   return ph < 0.5f ? 1.0f : 0.0f;
        case SawUp:    return ph;
        case SawDown:  return 1.0f - ph;
        default:
        {
            const float pos = ph * (float) kTable;
            int i = (int) pos;
            const float f = pos - (float) i;
            i %= kTable;
            const int j = (i + 1) % kTable;
            return table[i] + (table[j] - table[i]) * f;
        }
    }
}

// Length of one note in quarter-note beats. div: 0..7 = 4/1 2/1 1/1 1/2 1/4 1/8 1/16 1/32; feel: 0 straight, 1 triplet, 2 dotted
inline double noteBeats (int div, int feel)
{
    static const double beats[] = { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125 };
    double b = beats[juce::jlimit (0, 7, div)];
    if (feel == 1) b *= 2.0 / 3.0;
    else if (feel == 2) b *= 1.5;
    return b;
}
}
