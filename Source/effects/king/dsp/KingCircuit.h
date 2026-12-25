#pragma once
// ---------------------------------------------------------------------------
//  KingCircuit.h  -  analogue model of one channel of "The King"
//
//  Deliberately JUCE-free so it can be unit-tested with a plain compiler.
//  Signal path (per channel, see docs/circuit-notes.md):
//
//    input HPF -> IC1A gain stage -> C5 HPF -> IC1B (x33) -> rail limit
//      -> R9 + antiparallel diode clipper (DIP switch) -> tone/presence RC
//      -> volume -> output DC block
//
//  Everything is computed in double precision, in "volts" (1.0 sample = 1 V).
//  Runs at the host rate: the rails and the diode clipper are alias-suppressed without oversampling, with second-order
//  ADAA on the band below 6 kHz and their describing-function gain above (ufx::adaa::SplitShaper).
// ---------------------------------------------------------------------------

#include <algorithm>
#include <array>
#include <cmath>
#include "Adaa.h"

namespace king
{
constexpr double pi = 3.14159265358979323846;

// ------------------------------- parts list --------------------------------
namespace parts
{
    // input network (R1 to GND, R2 to VB, C1 coupling)
    constexpr double R1 = 1.0e6, R2 = 1.0e6, C1 = 10.0e-9;

    // stage 1 (IC1A, non-inverting)
    constexpr double gainPot = 100.0e3;   // GAIN, 100kB
    constexpr double C2      = 100.0e-12; // feedback cap
    constexpr double R3      = 10.0e3;
    constexpr double R5      = 27.0e3;
    constexpr double C4      = 10.0e-9;   // ground-leg cap

    // stage 2 (IC1B, non-inverting)
    constexpr double R7 = 220.0e3;        // feedback
    constexpr double R8 = 6.8e3;          // to VB
    constexpr double R9 = 1.0e3;          // series resistor into clipper

    // tone / presence
    constexpr double tonePot = 25.0e3;    // TONE, 25kB
    constexpr double presPot = 50.0e3;    // PRES, 50k
    constexpr double R10 = 6.8e3;
    constexpr double C6  = 10.0e-9;
    constexpr double C7  = 10.0e-9;

    // op-amp supply: 9 V, VB = 4.5 V, JRC4580 swings roughly +/-3.6 V
    constexpr double railVolts = 3.6;

    // 1N4148 (SPICE defaults)
    constexpr double diodeIs = 2.52e-9;
    constexpr double diodeN  = 1.752;
    constexpr double thermalV = 0.02585;
}

// --------------------------------- biquad ----------------------------------
struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

// Bilinear transform of  (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2)
inline BiquadCoeffs bilinear (double n0, double n1, double n2,
                              double d0, double d1, double d2, double fs)
{
    const double k = 2.0 * fs, k2 = k * k;
    const double B0 = n0 + n1 * k + n2 * k2, B1 = 2.0 * (n0 - n2 * k2), B2 = n0 - n1 * k + n2 * k2;
    const double A0 = d0 + d1 * k + d2 * k2, A1 = 2.0 * (d0 - d2 * k2), A2 = d0 - d1 * k + d2 * k2;
    return { B0 / A0, B1 / A0, B2 / A0, A1 / A0, A2 / A0 };
}

inline BiquadCoeffs highpass1 (double fc, double fs)
{
    const double tau = 1.0 / (2.0 * pi * fc);
    return bilinear (0, tau, 0, 1, tau, 0, fs);
}

struct Biquad
{
    BiquadCoeffs c;
    double z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    double process (double x)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

// Magnitude of a biquad at frequency f (for tests / docs)
inline double biquadMagnitude (const BiquadCoeffs& c, double f, double fs)
{
    const double w = 2.0 * pi * f / fs;
    const double cr = std::cos (w), sr = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
    const double nr = c.b0 + c.b1 * cr + c.b2 * c2, ni = -(c.b1 * sr + c.b2 * s2);
    const double dr = 1.0 + c.a1 * cr + c.a2 * c2,   di = -(c.a1 * sr + c.a2 * s2);
    return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
}

// -------------------------- circuit sections -------------------------------

// IC1A:  H(s) = 1 + Zf/Zg
//   Zf = Rg || C2                (Rg = GAIN pot)
//   Zg = (R3 + R5) + 1/(s C4)
inline BiquadCoeffs gainStageCoeffs (double gainKnob, double fs)
{
    using namespace parts;
    const double Rg = gainKnob * gainPot;
    const double a = Rg * C2;
    const double b = (R3 + R5) * C4;
    return bilinear (1.0, a + b + Rg * C4, a * b,
                     1.0, a + b,           a * b, fs);
}

// Passive tone/presence network after the clipper, unloaded:
//   series  Rs = (1 - tone) * 25k
//   shunt   C6  ||  (Rp + 1/sC7),  Rp = R10 + presence * 50k
inline BiquadCoeffs toneCoeffs (double toneKnob, double presKnob, double fs)
{
    using namespace parts;
    const double Rs = (1.0 - toneKnob) * tonePot;
    const double Rp = R10 + presKnob * presPot;
    return bilinear (1.0, Rp * C7, 0.0,
                     1.0, Rp * C7 + Rs * (C6 + C7), Rs * Rp * C6 * C7, fs);
}

// Series resistor R9 into diodes to VB.
// mode 0: no diodes
//      1: one diode each way          (soft, symmetric)
//      2: two in series each way      (hard, symmetric, higher level)
//      3: one diode up, two down      (asymmetric: adds even harmonics)
class DiodeClipper
{
public:
    void reset() { v = 0.0; }

    double process (double vin, int mode)
    {
        if (mode <= 0) { v = vin; return vin; }

        using namespace parts;
        const double nVt = diodeN * thermalV;
        const double fwd = (mode == 2 ? 2.0 : 1.0) * nVt;   // positive half
        const double rev = (mode == 1 ? 1.0 : 2.0) * nVt;   // negative half

        // Solve (vin - v)/R9 = diode current with damped Newton
        for (int it = 0; it < 12; ++it)
        {
            const double e1 = std::exp (std::clamp ( v / fwd, -40.0, 40.0));
            const double e2 = std::exp (std::clamp (-v / rev, -40.0, 40.0));
            const double i  = diodeIs * (e1 - e2);
            const double di = diodeIs * (e1 / fwd + e2 / rev);
            const double F  = (vin - v) / R9 - i;
            const double dF = -1.0 / R9 - di;
            const double dv = std::clamp (-F / dF, -0.25, 0.25);
            v += dv;
            if (std::abs (dv) < 1.0e-9) break;
        }
        return v;
    }

private:
    double v = 0.0;
};

// Stage 1's rail, C5, stage 2 (x33) and its rail as one curve (C5's 16 Hz coupling runs just before it), then R9
// into the diodes as a second curve per DIP setting (setting 0, no diodes, is a straight wire). Both are the same
// circuit equations solved once for every input voltage into ADAA tables, shared by all channels.
inline double railChainRaw (double v)
{
    using namespace parts;
    auto rail = [] (double x) { return railVolts * std::tanh (x / railVolts); };
    return rail (rail (v) * (1.0 + R7 / R8));
}

inline ufx::adaa::DiodePairSolver diodeSolver (int mode)
{
    ufx::adaa::DiodePairSolver d;
    const double nVt = parts::diodeN * parts::thermalV;
    d.R = parts::R9; d.Is = parts::diodeIs;
    d.vf = (mode == 2 ? 2.0 : 1.0) * nVt;
    d.vr = (mode == 1 ? 1.0 : 2.0) * nVt;
    return d;
}

inline const ufx::adaa::TableCurve* railTable()
{
    static const ufx::adaa::TableCurve t = [] { ufx::adaa::TableCurve c; c.build ([] (double v) { return railChainRaw (v); }, 64.0, 0.005, 2048); return c; }();
    return &t;
}

inline const ufx::adaa::TableCurve* clipperTable (int mode)
{
    static const std::array<ufx::adaa::TableCurve, 3> t = []
    {
        std::array<ufx::adaa::TableCurve, 3> a;
        for (int m = 1; m <= 3; ++m) a[(size_t) m - 1].build (diodeSolver (m), 64.0, 0.05, 2048);
        return a;
    }();
    return mode >= 1 && mode <= 3 ? &t[(size_t) mode - 1] : nullptr;
}

// the largest output of a DIP setting's diodes (for the band split's ceiling)
inline double clipperLimit (int mode)
{
    if (mode < 1 || mode > 3) return 0.0;
    const auto d = diodeSolver (mode);
    return std::max (std::abs (d (parts::railVolts)), std::abs (d (-parts::railVolts)));
}

// ------------------------------- one channel -------------------------------
struct ChannelParams
{
    double gain = 0.5, tone = 0.7, presence = 0.5, volume = 0.5;  // 0..1
    int    clipMode = 1;                                          // 0..3
    bool   active = true;
};

class KingChannel
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        inHP.c  = highpass1 (1.0 / (2.0 * pi * (parts::R1 * parts::R2 / (parts::R1 + parts::R2)) * parts::C1), fs);
        c5HP.c  = highpass1 (16.0, fs);   // C5 100n into an assumed ~100k bias network
        outHP.c = highpass1 (1.6, fs);    // C9 1uF into the volume pot
        current = target;
        railsOnly.curve.table = clipped.curve.table = railTable();
        clipped.curve2.table = clipperTable (std::max (1, current.clipMode));
        railsOnly.prepare (fs, kSplitHz, parts::railVolts);
        clipped.prepare (fs, kSplitHz, clipperLimit (std::max (1, current.clipMode)));
        reset();
        refreshCoefficients();
    }

    void reset()
    {
        inHP.reset(); c5HP.reset(); outHP.reset();
        stage1.reset(); tone.reset(); clipper.reset();
        if (railsOnly.curve.table != nullptr) { railsOnly.reset(); clipped.reset(); }
    }

    void setTarget (const ChannelParams& p) { target = p; }

    // Call once per sub-block (e.g. every 64 oversampled samples).
    void updateCoefficients()
    {
        const double s = 0.2;
        current.gain     += (target.gain     - current.gain)     * s;
        current.tone     += (target.tone     - current.tone)     * s;
        current.presence += (target.presence - current.presence) * s;
        current.volume   += (target.volume   - current.volume)   * s;
        current.clipMode  = target.clipMode;
        bypassMix        += ((target.active ? 1.0 : 0.0) - bypassMix) * s;
        refreshCoefficients();
    }

    double process (double x)
    {
        using namespace parts;

        // stage 1
        double v = inHP.process (x);
        v = stage1.process (v);

        // rail, C5 coupling, stage 2 (x33) into the rail, then R9 + diodes: alias-suppressed with the band split
        v = c5HP.process (v);
        const auto* t = clipperTable (current.clipMode);
        if (t != nullptr)
        {
            if (clipped.curve2.table != t) { clipped.curve2.table = t; clipped.curveChanged(); clipped.setCeiling (clipperLimit (current.clipMode)); }
            v = clipped.process (v);
        }
        else v = railsOnly.process (v);

        // tone / presence, volume (audio taper), output coupling
        v = tone.process (v);
        v *= current.volume * current.volume;
        v = outHP.process (v);

        return bypassMix * v + (1.0 - bypassMix) * x;
    }

private:
    static constexpr double kSplitHz = 6000.0;   // a guitar's fundamentals and overtones up to 6 kHz clip in full (2 kHz dulled the top end, Dec 25)

    void refreshCoefficients()
    {
        stage1.c = gainStageCoeffs (current.gain, fs);
        tone.c   = toneCoeffs (current.tone, current.presence, fs);
    }

    double fs = 48000.0;
    ChannelParams target, current;
    double bypassMix = 1.0;
    Biquad inHP, c5HP, outHP, stage1, tone;
    DiodeClipper clipper;                                    // the plain clipper (kept for the tests and the editor)
    ufx::adaa::SplitShaper<ufx::adaa::TableRef> railsOnly;                        // DIP setting 0: no diodes
    ufx::adaa::SplitShaper<ufx::adaa::TableRef, ufx::adaa::TableRef> clipped;     // the rails, then the diodes
};

} // namespace king
