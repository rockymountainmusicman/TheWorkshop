#pragma once
// TheMitch DSP: a micro pitch-shift doubler. JUCE-free so it can be tested on its own.
//
// Each voice is a delay-line pitch shifter: two read taps sweep through a short delay line a half cycle apart and are crossfaded with
// sin^2 / cos^2 windows (they always sum to unity gain). A voice shifted by a few cents moves its taps slowly, so the crossfades are rare and
// gentle. The left channel is shifted up, the right channel down, with slightly different base delays, then the voices are blended
// across the stereo field by "width".
#include <vector>
#include <cmath>
#include <algorithm>

namespace mitch
{
constexpr double pi = 3.14159265358979323846;

struct Params
{
    double cents = 12.0;     // 0..50 : detune of each voice (left up, right down)
    double delayMs = 12.0;   // 0..40 : base delay of the voices
    double width = 100.0;    // 0..100 %
    double mix = 50.0;       // 0..100 %
    double toneHz = 20000.0; // wet low-pass, 2k..20k (20k = off)
    double outDb = 0.0;
};

class Voice
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        windowSamples = 0.050 * fs;                                    // 50 ms sweep window
        const int size = (int) std::ceil (0.050 * fs + windowSamples + 16.0);   // 40 ms, and 25 % more on the right voice
        int n = 1; while (n < size + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        reset();
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; phase = 0.0; }

    // ratio: pitch ratio of the output (e.g. 1.0058 for +10 cents); baseDelay in samples
    float process (float x, double ratio, double baseDelay)
    {
        buf[(size_t) pos] = x;
        phase += (1.0 - ratio) / windowSamples;       // delay grows when shifting down, shrinks when shifting up
        phase -= std::floor (phase);
        const double p2 = phase + 0.5 - std::floor (phase + 0.5);
        const double d1 = baseDelay + phase * windowSamples, d2 = baseDelay + p2 * windowSamples;
        const double s1 = std::sin (pi * phase), s2 = std::sin (pi * p2);
        const float y = (float) (s1 * s1 * read (d1) + s2 * s2 * read (d2));
        pos = (pos + 1) & mask;
        return y;
    }

private:
    float read (double delay) const
    {
        // 4-point Hermite interpolation
        const double rp = (double) pos - delay;
        const double fl = std::floor (rp);
        const float t = (float) (rp - fl);
        const int i = (int) fl;
        const float ym1 = buf[(size_t) ((i - 1) & mask)], y0 = buf[(size_t) (i & mask)];
        const float y1 = buf[(size_t) ((i + 1) & mask)], y2 = buf[(size_t) ((i + 2) & mask)];
        const float c0 = y0, c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }

    std::vector<float> buf;
    int mask = 0, pos = 0;
    double fs = 48000.0, windowSamples = 2400.0, phase = 0.0;
};

struct OnePole
{
    double a = 1.0, z = 0.0;
    void set (double fs, double hz) { a = hz >= 19000.0 ? 1.0 : 1.0 - std::exp (-2.0 * pi * hz / fs); }
    void reset() { z = 0.0; }
    float process (float x) { z += a * ((double) x - z); return (float) z; }
};

class Doubler
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& v : voice) v.prepare (sampleRate);
        for (auto& t : tone) t.reset();
        // the right voice starts its sweep half a window later so the two channels never cross-fade together
        for (int i = 0; i < (int) (0.025 * fs); ++i) voice[1].process (0.0f, 1.0, 0.0);
    }
    void reset() { for (auto& v : voice) v.reset(); for (auto& t : tone) t.reset(); }

    // In-place stereo processing. Pass the same pointer twice (or a copy) for a mono source.
    void process (float* l, float* r, int n, const Params& p)
    {
        const double rUp = std::pow (2.0, p.cents / 1200.0), rDn = std::pow (2.0, -p.cents / 1200.0);
        const double dL = p.delayMs * 0.001 * fs, dR = p.delayMs * 0.001 * fs * 1.25;
        const double w = std::min (std::max (p.width, 0.0), 100.0) * 0.01;
        const float cross = (float) (0.5 - 0.5 * w), straight = 1.0f - cross;
        const float m = (float) (std::min (std::max (p.mix, 0.0), 100.0) * 0.01);
        const float g = (float) std::pow (10.0, p.outDb / 20.0);
        for (auto& t : tone) t.set (fs, p.toneHz);
        for (int i = 0; i < n; ++i)
        {
            const float xl = l[i], xr = r[i];
            const float vl = voice[0].process (xl, rUp, dL + 4.0), vr = voice[1].process (xr, rDn, dR + 4.0);
            const float wl = tone[0].process (vl * straight + vr * cross);
            const float wr = tone[1].process (vr * straight + vl * cross);
            // equal-power-ish blend: dry stays full until half way
            const float dry = std::min (1.0f, 2.0f * (1.0f - m)), wet = std::min (1.0f, 2.0f * m);
            l[i] = (xl * dry + wl * wet) * g;
            r[i] = (xr * dry + wr * wet) * g;
        }
    }

private:
    double fs = 48000.0;
    Voice voice[2];
    OnePole tone[2];
};
}
