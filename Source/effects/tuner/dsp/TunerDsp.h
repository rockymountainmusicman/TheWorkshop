#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

// JUCE-free tuner maths: YIN pitch detection plus note / cents for an adjustable reference pitch (A = 430..444 Hz).
namespace tunefx
{
    constexpr float kRefMin = 430.0f, kRefMax = 444.0f, kRefDefault = 440.0f;

    struct Pitch
    {
        bool  valid = false;
        float freq = 0.0f;
        float clarity = 0.0f;       // 0..1, how periodic the signal is
    };

    // x: n most recent mono samples (n >= 1024). Detects 25 Hz .. 1.4 kHz. The signal is decimated to about 24 kHz first,
    // which keeps the cost low enough to run on the message thread.
    inline Pitch detectPitch (const float* x, int n, double sampleRate)
    {
        Pitch out;
        if (n < 1024 || sampleRate < 8000.0) return out;

        const int factor = std::max (1, (int) (sampleRate / 24000.0));
        const double fs = sampleRate / factor;
        const int m = n / factor;
        std::vector<float> d ((size_t) m);
        double energy = 0.0;
        for (int i = 0; i < m; ++i)
        {
            float s = 0.0f;
            for (int k = 0; k < factor; ++k) s += x[i * factor + k];
            d[(size_t) i] = s / (float) factor;
            energy += (double) d[(size_t) i] * d[(size_t) i];
        }
        if (std::sqrt (energy / m) < 0.002) return out;                 // below about -54 dBFS: nothing to tune

        const int tauMin = std::max (2, (int) (fs / 1400.0));
        const int tauMax = std::min ((int) (fs / 25.0), m / 2 - 2);
        const int w = m - tauMax - 1;                                    // fixed window so every lag is compared fairly
        if (tauMax <= tauMin + 2 || w < 256) return out;

        std::vector<float> cm ((size_t) tauMax + 2, 1.0f);
        double running = 0.0;
        for (int tau = 1; tau <= tauMax + 1; ++tau)
        {
            double sum = 0.0;
            for (int j = 0; j < w; ++j)
            {
                const double diff = (double) d[(size_t) j] - (double) d[(size_t) (j + tau)];
                sum += diff * diff;
            }
            running += sum;
            cm[(size_t) tau] = running > 0.0 ? (float) (sum * tau / running) : 1.0f;   // cumulative mean normalised difference
        }

        // first dip below the threshold, followed down to its local minimum
        int best = -1;
        const float threshold = 0.15f;
        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            if (cm[(size_t) tau] < threshold)
            {
                while (tau + 1 <= tauMax && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)                                                    // no clear dip: accept the global minimum only if it is decent
        {
            float lo = 1.0f;
            for (int tau = tauMin; tau <= tauMax; ++tau)
                if (cm[(size_t) tau] < lo) { lo = cm[(size_t) tau]; best = tau; }
            if (lo > 0.3f) return out;
        }

        // parabolic interpolation for sub-sample precision
        double t = best;
        if (best > 1 && best < tauMax)
        {
            const double a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            if (std::abs (den) > 1.0e-12) t = best + 0.5 * (a - c) / den;
        }
        out.valid = true;
        out.freq = (float) (fs / t);
        out.clarity = std::max (0.0f, 1.0f - cm[(size_t) best]);
        return out;
    }

    struct Note
    {
        int   midi = 69;            // nearest note
        int   index = 9;            // 0 = C ... 11 = B
        int   octave = 4;
        float cents = 0.0f;         // -50 .. +50 from that note
    };

    inline const char* noteName (int index)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names[((index % 12) + 12) % 12];
    }

    inline Note noteFromFrequency (float freq, float refA)
    {
        Note n;
        const double midiF = 69.0 + 12.0 * std::log2 ((double) freq / (double) refA);
        n.midi = (int) std::lround (midiF);
        n.cents = (float) ((midiF - n.midi) * 100.0);
        n.index = ((n.midi % 12) + 12) % 12;
        n.octave = (int) std::floor (n.midi / 12.0) - 1;
        return n;
    }
}
