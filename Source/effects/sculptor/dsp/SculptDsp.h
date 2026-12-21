#pragma once
// JUCE-free DSP for The Sculptor: a passive-style program EQ, an impulse-response shaper and a gentle tube stage.
#include <algorithm>
#include <cmath>
#include <vector>
#include "Adaa.h"

namespace sculpt
{
constexpr double pi = 3.14159265358979323846;

inline double dbToLin (double db) { return std::pow (10.0, db / 20.0); }

//==============================================================================
struct BiquadCoeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

// RBJ cookbook filters. Frequencies above 0.45 * fs are clamped so the filter stays stable.
inline double clampFreq (double f, double fs) { return std::min (std::max (f, 10.0), 0.45 * fs); }

inline BiquadCoeffs makeCoeffs (double b0, double b1, double b2, double a0, double a1, double a2)
{
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

inline BiquadCoeffs lowShelf (double fs, double f, double gainDb, double q)
{
    if (std::abs (gainDb) < 1.0e-4) return {};
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * clampFreq (f, fs) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2.0 * q), sq = 2.0 * std::sqrt (A) * al;
    return makeCoeffs (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                       (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
}

inline BiquadCoeffs highShelf (double fs, double f, double gainDb, double q)
{
    if (std::abs (gainDb) < 1.0e-4) return {};
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * clampFreq (f, fs) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2.0 * q), sq = 2.0 * std::sqrt (A) * al;
    return makeCoeffs (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                       (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
}

inline BiquadCoeffs peaking (double fs, double f, double gainDb, double q)
{
    if (std::abs (gainDb) < 1.0e-4) return {};
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * clampFreq (f, fs) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
    return makeCoeffs (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}

struct Biquad
{
    BiquadCoeffs k;
    double z1 = 0.0, z2 = 0.0;
    void reset() { z1 = z2 = 0.0; }
    double process (double x)
    {
        const double y = k.b0 * x + z1;
        z1 = k.b1 * x - k.a1 * y + z2;
        z2 = k.b2 * x - k.a2 * y;
        return y;
    }
};

inline double magnitudeDb (const BiquadCoeffs& k, double fs, double f)
{
    const double w = 2.0 * pi * f / fs;
    const double c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
    const double nr = k.b0 + k.b1 * c1 + k.b2 * c2, ni = -(k.b1 * s1 + k.b2 * s2);
    const double dr = 1.0 + k.a1 * c1 + k.a2 * c2, di = -(k.a1 * s1 + k.a2 * s2);
    return 10.0 * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di));
}

//==============================================================================
// Passive-style program EQ: low boost + low attenuation sharing one corner frequency (the pair can be used together
// for the classic "boost and cut at the same frequency" shape: a bump in the lows with a dip above it), a switchable
// high boost with variable bandwidth, and a high attenuation shelf. Knobs run 0..10.
struct EqSettings
{
    bool   on = true;
    double lowFreq = 60.0;       // 20, 30, 60, 100 Hz
    double lowBoost = 0.0;       // 0..10  -> 0 .. +13.5 dB
    double lowAtten = 0.0;       // 0..10  -> 0 .. -16 dB
    double hiBoostFreq = 8000.0; // 3k, 4k, 5k, 8k, 10k, 12k, 16k
    double hiBoost = 0.0;        // 0..10  -> 0 .. +18 dB
    double bandwidth = 5.0;      // 0 = sharp, 10 = broad
    double hiAttenFreq = 10000.0;// 5k, 10k, 20k
    double hiAtten = 0.0;        // 0..10  -> 0 .. -16 dB

    bool operator== (const EqSettings& o) const
    {
        return on == o.on && lowFreq == o.lowFreq && lowBoost == o.lowBoost && lowAtten == o.lowAtten
            && hiBoostFreq == o.hiBoostFreq && hiBoost == o.hiBoost && bandwidth == o.bandwidth
            && hiAttenFreq == o.hiAttenFreq && hiAtten == o.hiAtten;
    }
};

constexpr double kLowBoostDb = 13.5, kLowAttenDb = 16.0, kHiBoostDb = 18.0, kHiAttenDb = 16.0;

inline double bandwidthToQ (double bw) { return 2.0 * std::pow (0.35 / 2.0, std::min (std::max (bw, 0.0), 10.0) / 10.0); }

struct EqCoeffs { BiquadCoeffs lowB, lowA, hiB, hiA; };

inline EqCoeffs makeEq (double fs, const EqSettings& s)
{
    EqCoeffs e;
    e.lowB = lowShelf  (fs, s.lowFreq, s.lowBoost * 0.1 * kLowBoostDb, 1.0);     // slightly resonant boost shelf
    e.lowA = lowShelf  (fs, s.lowFreq, -s.lowAtten * 0.1 * kLowAttenDb, 0.55);   // smoother attenuation shelf
    e.hiB  = peaking   (fs, s.hiBoostFreq, s.hiBoost * 0.1 * kHiBoostDb, bandwidthToQ (s.bandwidth));
    e.hiA  = highShelf (fs, s.hiAttenFreq, -s.hiAtten * 0.1 * kHiAttenDb, 0.7);
    if (s.hiAttenFreq > 0.45 * fs) e.hiA = {};   // 20 kHz shelf does not exist below ~44 kHz sample rate
    return e;
}

class PassiveEq
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); setSettings (st); }
    void reset() { for (auto& c : ch) for (auto& b : c) b.reset(); }

    void setSettings (const EqSettings& s)
    {
        st = s;
        const auto e = makeEq (fs, s);
        for (auto& c : ch) { c[0].k = e.lowB; c[1].k = e.lowA; c[2].k = e.hiB; c[3].k = e.hiA; }
    }
    bool isActive() const { return st.on && (st.lowBoost > 0.0 || st.lowAtten > 0.0 || st.hiBoost > 0.0 || st.hiAtten > 0.0); }

    double process (int channel, double x)
    {
        for (auto& b : ch[(size_t) channel]) x = b.process (x);
        return x;
    }

private:
    double fs = 48000.0;
    EqSettings st;
    Biquad ch[2][4];
};

//==============================================================================
// Gentle tube-style stage: soft, slightly asymmetric saturation (adds mostly 2nd harmonic). drive 0..1; 0 is bypass.
struct Tube
{
    static double process (double x, double drive)
    {
        if (drive <= 0.0) return x;
        const double g = 1.0 + 5.0 * drive, bias = 0.12 * drive;
        return (std::tanh (g * x + bias) - std::tanh (bias)) / (g * (1.0 - std::tanh (bias) * std::tanh (bias)));
    }
};

// The same stage, stateful and alias-suppressed without oversampling (second-order ADAA on the tanh, see Adaa.h).
// Use this one on audio; Tube::process stays for drawing the curve.
struct TubeStage
{
    ufx::adaa::Shaper<ufx::adaa::Tanh> shaper[2];
    bool primed[2] {};

    void reset() { primed[0] = primed[1] = false; }

    double process (int channel, double x, double drive)
    {
        const int c = channel & 1;
        if (drive <= 0.0) { primed[c] = false; return x; }
        const double g = 1.0 + 5.0 * drive, bias = 0.12 * drive, tb = std::tanh (bias);
        const double u = g * x + bias;
        if (! primed[c]) { shaper[c].reset (u); primed[c] = true; }
        return (shaper[c].process (u) - tb) / (g * (1.0 - tb * tb));
    }
};

//==============================================================================
// Impulse-response shaping, applied to a copy of the loaded IR (never to the original).
struct IrShape
{
    double attackMs = 0.0;       // fade-in length of the IR start
    double predelayMs = 0.0;     // silence inserted before the IR
    double decayPercent = 100.0; // 100 = natural tail; lower = shorter tail (tail time constant shrinks)
    bool   forceMono = false;    // sum all channels to one
    double startMs = 0.0;        // trims this much off the start of the IR (before anything else)
    double lengthMs = 0.0;       // keeps this much of the IR (after the trim and size), with a short fade out; 0 = all of it
    double sizePercent = 100.0;  // stretches (> 100) or squeezes (< 100) the IR in time, like a bigger or smaller room / cab
    double gatePercent = 0.0;    // 0 = natural / exponential decay; 100 = a wall: the tail is held level, then gated shut
                                 // at the decay time (the classic gated reverb). In between morphs from one to the other.
};

// Resamples one channel by 'factor' (2 = twice as long) with linear interpolation (factor 0.25 .. 4).
inline std::vector<float> stretch (const std::vector<float>& x, double factor)
{
    factor = std::min (std::max (factor, 0.25), 4.0);
    if (x.size() < 2 || std::abs (factor - 1.0) < 1.0e-6) return x;
    const size_t n = std::max<size_t> (2, (size_t) std::llround ((double) x.size() * factor));
    std::vector<float> y (n);
    const double step = (double) (x.size() - 1) / (double) (n - 1);
    for (size_t i = 0; i < n; ++i)
    {
        const double pos = (double) i * step;
        const size_t k = std::min ((size_t) pos, x.size() - 2);
        const double f = pos - (double) k;
        y[i] = (float) (x[k] * (1.0 - f) + x[k + 1] * f);
    }
    // a squeezed IR would alias: a gentle 2-point average for each halving keeps the top end tame
    for (double f = factor; f < 0.75; f *= 2.0)
        for (size_t i = y.size() - 1; i > 0; --i) y[i] = 0.5f * (y[i] + y[i - 1]);
    return y;
}

// Time for the added decay envelope to fall by 60 dB. 100 % -> no envelope.
inline double decayT60 (double percent) { return 2.0 * std::pow (0.005, 1.0 - std::min (std::max (percent, 0.0), 100.0) / 100.0); }

// With the gate on, the decay knob sets the gate time (when the tail is shut off): 10 ms .. 2 s, the same scale as decayT60.
inline double gateTime (double decayPercent) { return decayT60 (decayPercent); }

// Turns the tail into a wall: evens out the IR's own decay by 'amount' (0..1, up to +36 dB of make-up), then closes the
// gate at 'gateSec' with a release that gets shorter as the amount goes up (a slow fade at low amounts, a hard edge at 1).
// The level detector runs on the sum of the channels so a stereo image stays as it is.
inline void gateTail (std::vector<std::vector<float>>& out, double sampleRate, double gateSec, double amount)
{
    if (out.empty() || out[0].empty() || amount <= 0.0) return;
    amount = std::min (amount, 1.0);
    const size_t n = out[0].size();
    const size_t close = std::min (n, std::max<size_t> (16, (size_t) std::llround (gateSec * sampleRate)));

    // smoothed RMS envelope (centred 20 ms window)
    std::vector<double> pw (n, 0.0);
    for (const auto& c : out) for (size_t i = 0; i < n && i < c.size(); ++i) pw[i] += (double) c[i] * c[i] / (double) out.size();
    const size_t half = std::max<size_t> (4, (size_t) (0.01 * sampleRate));
    std::vector<double> csum (n + 1, 0.0);
    for (size_t i = 0; i < n; ++i) csum[i + 1] = csum[i] + pw[i];
    std::vector<double> env (close);
    size_t peakAt = 0;
    double peak = 0.0;
    for (size_t i = 0; i < close; ++i)
    {
        const size_t a = i > half ? i - half : 0, b = std::min (n, i + half + 1);
        env[i] = std::sqrt ((csum[b] - csum[a]) / (double) (b - a));
        if (env[i] > peak) { peak = env[i]; peakAt = i; }
    }

    const double maxBoost = dbToLin (36.0 * amount), floorLevel = peak * 1.0e-6;
    const size_t release = std::max<size_t> ((size_t) (0.003 * sampleRate),
                                             (size_t) ((1.0 - amount) * (1.0 - amount) * 0.5 * (double) close));
    const size_t releaseStart = close > release ? close - release : 0;
    for (size_t i = 0; i < close; ++i)
    {
        double g = 1.0;
        if (i > peakAt && peak > 0.0) g = std::min (maxBoost, std::pow (peak / std::max (env[i], floorLevel), amount));
        if (i >= releaseStart)
        {
            const double r = std::cos (0.5 * pi * (double) (i - releaseStart + 1) / (double) (close - releaseStart));
            g *= r * r;
        }
        for (auto& c : out) if (i < c.size()) c[i] = (float) (c[i] * g);
    }
    for (auto& c : out) if (c.size() > close) c.resize (close);   // the gate is shut: nothing after it
}

inline std::vector<std::vector<float>> shapeIr (const std::vector<std::vector<float>>& in, double sampleRate, const IrShape& s)
{
    std::vector<std::vector<float>> out;
    if (in.empty() || in[0].empty()) return out;

    if (s.forceMono && in.size() > 1)
    {
        std::vector<float> m (in[0].size(), 0.0f);
        for (const auto& c : in) for (size_t i = 0; i < m.size() && i < c.size(); ++i) m[i] += c[i] / (float) in.size();
        out.push_back (std::move (m));
    }
    else
        for (size_t c = 0; c < std::min<size_t> (2, in.size()); ++c) out.push_back (in[c]);

    // start trim, size and length (the time / duration of the IR)
    const size_t trim = (size_t) std::llround (std::max (0.0, s.startMs) * 0.001 * sampleRate);
    for (auto& ch : out)
    {
        if (trim > 0) ch.erase (ch.begin(), ch.begin() + (std::ptrdiff_t) std::min (trim, ch.size() > 16 ? ch.size() - 16 : (size_t) 0));
        if (std::abs (s.sizePercent - 100.0) > 0.05) ch = stretch (ch, s.sizePercent / 100.0);
        if (s.lengthMs > 0.0)
        {
            const size_t keep = std::max<size_t> (16, (size_t) std::llround (s.lengthMs * 0.001 * sampleRate));
            if (keep < ch.size())
            {
                ch.resize (keep);
                const size_t fade = std::max<size_t> (8, std::min<size_t> (keep / 5, (size_t) (0.03 * sampleRate)));   // up to 30 ms
                for (size_t i = 0; i < fade && i < keep; ++i)
                {
                    const double r = std::cos (0.5 * pi * (double) (i + 1) / (double) fade);
                    ch[keep - fade + i] = (float) (ch[keep - fade + i] * r * r);
                }
            }
        }
    }

    const size_t pre = (size_t) std::llround (std::max (0.0, s.predelayMs) * 0.001 * sampleRate);
    const size_t attack = (size_t) std::llround (std::max (0.0, s.attackMs) * 0.001 * sampleRate);
    // gated decay: the decay time becomes the gate time and the exponential decay fades out as the gate amount goes up
    const double gate = std::min (std::max (s.gatePercent, 0.0), 100.0) / 100.0;
    if (gate > 0.0) gateTail (out, sampleRate, gateTime (s.decayPercent), gate);

    const bool decay = s.decayPercent < 99.9 && gate < 1.0;
    const double k = decay ? (1.0 - gate) * (1.0 - gate) * 3.0 * std::log (10.0) / (decayT60 (s.decayPercent) * sampleRate) : 0.0;   // per-sample rate

    for (auto& ch : out)
    {
        for (size_t i = 0; i < ch.size(); ++i)
        {
            double g = 1.0;
            if (attack > 0 && i < attack) { const double r = std::sin (0.5 * pi * (double) i / (double) attack); g *= r * r; }
            if (decay) g *= std::exp (-k * (double) i);
            ch[i] = (float) (ch[i] * g);
        }
        if (pre > 0) ch.insert (ch.begin(), pre, 0.0f);
    }
    return out;
}
}
