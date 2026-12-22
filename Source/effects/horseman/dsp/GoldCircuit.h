#pragma once
// ---------------------------------------------------------------------------
//  GoldCircuit.h  -  model of a clean-blend overdrive
//
//  JUCE-free so it can be unit-tested with a plain compiler.
//  Signal path (see docs/circuit-notes.md):
//
//    input buffer -+-> clean path (HPF) ------------------------+
//                  |                                            v
//                  +-> gain stage (frequency-dependent gain)    sum -> treble shelf
//                        -> germanium diode clipper -> LPF ----^        -> level
//
//  Everything is double precision in "volts" (1.0 = 1 V). Runs at the host rate: the rails and the diode clipper
//  are alias-suppressed with second-order ADAA (Adaa.h) instead of oversampling.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include "Adaa.h"

namespace gold
{
constexpr double pi = 3.14159265358979323846;

// ------------------------------- parts list --------------------------------
namespace parts
{
    // gain stage (U2:B, non-inverting)
    constexpr double gainPot = 100.0e3;   // RV-GAIN_A
    constexpr double R10 = 2.0e3, R11 = 15.0e3, C7 = 82.0e-9;
    constexpr double R12 = 422.0e3, C8 = 390.0e-12;

    // clipper
    constexpr double R13 = 1.0e3;
    constexpr double diodeIs = 2.0e-7;    // germanium 1N34A-ish (knee ~0.3 V at 1 mA)
    constexpr double diodeN  = 1.3;
    constexpr double thermalV = 0.02585;

    // summing amp
    constexpr double R16 = 47.0e3, R20 = 392.0e3;
    constexpr double clippedGain = R20 / R16;          // ~8.3x
    constexpr double railVolts = 8.0;
}

// --------------------------------- biquad ----------------------------------
struct BiquadCoeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

// Bilinear transform of (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2)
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

inline BiquadCoeffs lowpass1 (double fc, double fs)
{
    const double tau = 1.0 / (2.0 * pi * fc);
    return bilinear (1, 0, 0, 1, tau, 0, fs);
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

inline double biquadMagnitude (const BiquadCoeffs& c, double f, double fs)
{
    const double w = 2.0 * pi * f / fs;
    const double cr = std::cos (w), sr = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
    const double nr = c.b0 + c.b1 * cr + c.b2 * c2, ni = -(c.b1 * sr + c.b2 * s2);
    const double dr = 1.0 + c.a1 * cr + c.a2 * c2,   di = -(c.a1 * sr + c.a2 * s2);
    return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
}

// -------------------------- circuit sections -------------------------------

// Non-inverting stage, H = 1 + Zf / Zg
//   Zf = R12 || C8
//   Zg = (R10 + Rp) || (R11 + 1/(s C7)),  Rp = (1 - gain) * 100k  (reverse-wired pot)
inline BiquadCoeffs gainStageCoeffs (double gainKnob, double fs)
{
    using namespace parts;
    const double Rp = (1.0 - gainKnob) * gainPot;
    const double Ra = R10 + Rp;
    const double t1 = C7 * R11, t2 = R12 * C8;
    const double n0 = Ra + R12;
    const double n1 = Ra * (t1 + t2) + R12 * C7 * (R11 + Ra);
    const double n2 = Ra * t1 * t2;
    return bilinear (n0, n1, n2, Ra, Ra * (t1 + t2), Ra * t1 * t2, fs);
}

// Treble control: first-order shelf, unity at DC, +-14 dB at high frequencies.
inline BiquadCoeffs trebleCoeffs (double trebleKnob, double fs)
{
    const double G  = std::pow (10.0, (trebleKnob - 0.5) * 2.0 * 14.0 / 20.0);
    const double w0 = 2.0 * pi * 2000.0;
    return bilinear (1.0, G / w0, 0.0, 1.0, 1.0 / w0, 0.0, fs);
}

// R13 into an antiparallel germanium pair to ground (centred on the 4.5 V bias).
class DiodeClipper
{
public:
    void reset() { v = 0.0; }

    double process (double vin)
    {
        using namespace parts;
        const double nVt = diodeN * thermalV;
        for (int it = 0; it < 12; ++it)
        {
            const double x  = std::clamp (v / nVt, -40.0, 40.0);
            const double e  = std::exp (x), ei = 1.0 / e;
            const double i  = diodeIs * (e - ei);
            const double di = diodeIs / nVt * (e + ei);
            const double F  = (vin - v) / R13 - i;
            const double dF = -1.0 / R13 - di;
            const double dv = std::clamp (-F / dF, -0.25, 0.25);
            v += dv;
            if (std::abs (dv) < 1.0e-9) break;
        }
        return v;
    }

private:
    double v = 0.0;
};

// The clipper's curve as an ADAA table (the same circuit equation, solved once for every input voltage), shared by all
// channels.
inline const ufx::adaa::TableCurve& clipperTable()
{
    static const ufx::adaa::TableCurve t = []
    {
        ufx::adaa::DiodePairSolver d;
        d.R = parts::R13; d.Is = parts::diodeIs; d.vf = d.vr = parts::diodeN * parts::thermalV;
        ufx::adaa::TableCurve c; c.build (d, 64.0, 0.05, 2048); return c;
    }();
    return t;
}

// ------------------------------- the effect --------------------------------
struct ChannelParams
{
    double gain = 0.4, treble = 0.5, volume = 0.7;   // 0..1
    double cleanFade = 0.7;                          // 0 = clean level constant, 1 = clean fades out at full gain
    double clipFreq = 1500.0;                        // Hz, low-pass on the clipped path
    double inGain = 1.0, outGain = 1.0;              // linear, applied to FS audio
    bool   active = true;
};

class GoldChannel
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        inHP.c    = highpass1 (1.6, fs);       // C1 0.1u into R2 1M
        cleanHP.c = highpass1 (60.0, fs);      // clean path coupling
        c3HP.c    = highpass1 (106.0, fs);     // C3 0.1u into ~15k
        c9HP.c    = highpass1 (3.3, fs);       // C9 1u into ~48k
        clipLP.c  = lowpass1 (1500.0, fs);     // R16 47k with C11 2n2
        outHP.c   = highpass1 (3.4, fs);       // C15 4u7 into the level pot
        clip.prepare (fs, 2000.0, std::abs (clipperTable().f (parts::railVolts)));
        reset();
        current = target;
        bypassMix = target.active ? 1.0 : 0.0;
        refresh();
    }

    void reset()
    {
        inHP.reset(); cleanHP.reset(); c3HP.reset(); c9HP.reset();
        clipLP.reset(); outHP.reset(); stage.reset(); treble.reset(); clipper.reset();
        clip.reset(); rail2.reset(); cleanMatch[0].reset(); cleanMatch[1].reset();
    }

    void setTarget (const ChannelParams& p) { target = p; }

    // call every ~16 samples
    void updateCoefficients()
    {
        const double s = 0.2;
        current.gain    += (target.gain    - current.gain)    * s;
        current.treble  += (target.treble  - current.treble)  * s;
        current.volume  += (target.volume  - current.volume)  * s;
        current.inGain  += (target.inGain  - current.inGain)  * s;
        current.outGain += (target.outGain - current.outGain) * s;
        current.cleanFade += (target.cleanFade - current.cleanFade) * s;
        current.clipFreq  += (target.clipFreq  - current.clipFreq)  * s;
        bypassMix       += ((target.active ? 1.0 : 0.0) - bypassMix) * s;
        refresh();
    }

    // x: audio in full-scale units. Returns audio in full-scale units.
    double process (double x)
    {
        using namespace parts;

        const double buf = inHP.process (x * 0.5 * current.inGain);   // input buffer

        // clean path
        const double clean = cleanHP.process (buf) * cleanGain;

        // gain path
        double g = stage.process (c3HP.process (buf));
        // railVolts tanh (g / railVolts), C9's 3 Hz coupling (run first), then the diode clipper: alias-suppressed as a pair
        // with the band split (ADAA on the band below 2 kHz, their describing-function gain above)
        g = clip.process (c9HP.process (g));
        g = clipLP.process (g) * clippedGain;

        // summing amp -> treble -> level. The clean side goes through the same linear response as the two ADAA
        // stages on the gain side, so the blend stays in phase.
        const double cleanAligned = cleanMatch[1].process (cleanMatch[0].process (clean));
        double sum = rail2.process (g + cleanAligned);   // railVolts tanh (sum / railVolts), alias-suppressed
        sum = treble.process (sum);
        double w = outHP.process (sum) * current.volume * current.volume * 0.3 * current.outGain;

        return bypassMix * w + (1.0 - bypassMix) * x;
    }

private:
    void refresh()
    {
        stage.c  = gainStageCoeffs (current.gain, fs);
        treble.c = trebleCoeffs (current.treble, fs);
        clipLP.c = lowpass1 (current.clipFreq, fs);
        cleanGain = 8.0 * (1.0 - current.cleanFade * current.gain);   // clean path fades as gain rises
    }

    double fs = 48000.0;
    ChannelParams target, current;
    double bypassMix = 1.0, cleanGain = 5.0;
    Biquad inHP, cleanHP, c3HP, c9HP, clipLP, outHP, stage, treble;
    DiodeClipper clipper;                            // the plain clipper (kept for the tests and the editor)
    ufx::adaa::SplitShaper<ufx::adaa::SoftLimit, ufx::adaa::TableRef> clip { { parts::railVolts }, { &clipperTable() } };
    ufx::adaa::Shaper<ufx::adaa::SoftLimit> rail2 { { parts::railVolts } };
    ufx::adaa::LinearMatch cleanMatch[2];
};

} // namespace gold
