#pragma once
// JUCE-free DSP for The Pool Deck EQ: a hybrid of a passive-style low/high program EQ (shelves with a boost-and-cut pair
// at one corner) and a three-section tube mid-range EQ (low peak, dip, high peak), followed by a gentle tube stage.
// These are original approximations of the circuit behaviour, not models of any particular unit.
#include <algorithm>
#include <cmath>
#include "Adaa.h"

namespace pooldeck
{
constexpr double pi = 3.14159265358979323846;

//==============================================================================
struct BiquadCoeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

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
// All knobs run 0..10.
struct Settings
{
    // passive-style low / high section
    bool   passiveOn = true;
    double lowFreq = 60.0;        // 20, 30, 60, 100 Hz
    double lowBoost = 0.0;        // 0 .. +13.5 dB
    double lowAtten = 0.0;        // 0 .. -16 dB
    double hiBoostFreq = 8000.0;  // 3k, 4k, 5k, 8k, 10k, 12k, 16k
    double hiBoost = 0.0;         // 0 .. +18 dB
    double bandwidth = 5.0;       // 0 = sharp, 10 = broad
    double hiAttenFreq = 10000.0; // 5k, 10k, 20k
    double hiAtten = 0.0;         // 0 .. -16 dB

    // tube mid-range section
    bool   midsOn = true;
    double midLowFreq = 500.0;    // 200, 300, 500, 700, 1000 Hz
    double midLow = 0.0;          // 0 .. +10 dB peak
    double dipFreq = 1000.0;      // 200, 300, 500, 700, 1k, 1.5k, 2k, 3k, 4k, 5k, 7k Hz
    double dip = 0.0;             // 0 .. -10 dB
    double midHighFreq = 3000.0;  // 1.5k, 2k, 3k, 4k, 5k Hz
    double midHigh = 0.0;         // 0 .. +8 dB peak

    bool operator== (const Settings& o) const
    {
        return passiveOn == o.passiveOn && lowFreq == o.lowFreq && lowBoost == o.lowBoost && lowAtten == o.lowAtten
            && hiBoostFreq == o.hiBoostFreq && hiBoost == o.hiBoost && bandwidth == o.bandwidth
            && hiAttenFreq == o.hiAttenFreq && hiAtten == o.hiAtten && midsOn == o.midsOn
            && midLowFreq == o.midLowFreq && midLow == o.midLow && dipFreq == o.dipFreq && dip == o.dip
            && midHighFreq == o.midHighFreq && midHigh == o.midHigh;
    }
};

constexpr double kLowBoostDb = 13.5, kLowAttenDb = 16.0, kHiBoostDb = 18.0, kHiAttenDb = 16.0;
constexpr double kMidLowDb = 10.0, kDipDb = 10.0, kMidHighDb = 8.0;
constexpr double kMidLowQ = 0.9, kDipQ = 0.8, kMidHighQ = 1.1;
constexpr int kNumBands = 7;

inline double bandwidthToQ (double bw) { return 2.0 * std::pow (0.35 / 2.0, std::min (std::max (bw, 0.0), 10.0) / 10.0); }

struct Coeffs { BiquadCoeffs band[kNumBands]; };   // lowBoost, lowAtten, hiBoost, hiAtten, midLow, dip, midHigh

inline Coeffs makeCoeffs (double fs, const Settings& s)
{
    Coeffs e;
    if (s.passiveOn)
    {
        e.band[0] = lowShelf  (fs, s.lowFreq, s.lowBoost * 0.1 * kLowBoostDb, 1.0);
        e.band[1] = lowShelf  (fs, s.lowFreq, -s.lowAtten * 0.1 * kLowAttenDb, 0.55);
        e.band[2] = peaking   (fs, s.hiBoostFreq, s.hiBoost * 0.1 * kHiBoostDb, bandwidthToQ (s.bandwidth));
        e.band[3] = highShelf (fs, s.hiAttenFreq, -s.hiAtten * 0.1 * kHiAttenDb, 0.7);
        if (s.hiAttenFreq > 0.45 * fs) e.band[3] = {};
    }
    if (s.midsOn)
    {
        e.band[4] = peaking (fs, s.midLowFreq,  s.midLow * 0.1 * kMidLowDb, kMidLowQ);
        e.band[5] = peaking (fs, s.dipFreq,    -s.dip * 0.1 * kDipDb, kDipQ);
        e.band[6] = peaking (fs, s.midHighFreq, s.midHigh * 0.1 * kMidHighDb, kMidHighQ);
    }
    return e;
}

// Combined response in dB at frequency f (used by the editor's curve and by the tests)
inline double responseDb (const Settings& s, double fs, double f)
{
    const auto e = makeCoeffs (fs, s);
    double db = 0.0;
    for (const auto& b : e.band) db += magnitudeDb (b, fs, f);
    return db;
}

inline bool isActive (const Settings& s)
{
    return (s.passiveOn && (s.lowBoost > 0.0 || s.lowAtten > 0.0 || s.hiBoost > 0.0 || s.hiAtten > 0.0))
        || (s.midsOn && (s.midLow > 0.0 || s.dip > 0.0 || s.midHigh > 0.0));
}

class HybridEq
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); setSettings (st); }
    void reset() { for (auto& c : ch) for (auto& b : c) b.reset(); }

    void setSettings (const Settings& s)
    {
        st = s;
        const auto e = makeCoeffs (fs, s);
        for (auto& c : ch) for (int i = 0; i < kNumBands; ++i) c[i].k = e.band[i];
    }

    double process (int channel, double x)
    {
        for (auto& b : ch[(size_t) channel]) x = b.process (x);
        return x;
    }

private:
    double fs = 48000.0;
    Settings st;
    Biquad ch[2][kNumBands];
};

//==============================================================================
// Gentle tube-style stage: soft, slightly asymmetric saturation (mostly 2nd harmonic). drive 0..1; 0 is bypass.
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
}
