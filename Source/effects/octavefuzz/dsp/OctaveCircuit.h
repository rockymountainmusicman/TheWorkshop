#pragma once
// ---------------------------------------------------------------------------
//  OctaveCircuit.h  -  model of a classic 4-transistor octave-up fuzz
//
//  JUCE-free so it can be unit-tested with a plain compiler.
//  Signal path (see docs/circuit-notes.md):
//
//    input HPF/LPF -> Q1/Q2 gain stage (DRIVE) -> asymmetric transistor clip
//      -> C6 coupling HPF -> Q3 phase splitter (clip)
//      -> two diodes into R17 = full-wave rectifier (the octave)
//      -> C10 / C11 / C12 coupling, VOLUME, Q4 buffer
//
//  Everything is double precision in "volts" (1.0 = 1 V). The gain stage, its clip and the rectifier run at
//  four times the host rate inside (Oversampled4x): the rectifier generates a lot of high harmonics.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <array>
#include <cmath>
#include "Adaa.h"

namespace octave
{
constexpr double pi = 3.14159265358979323846;

// ------------------------------- parts list --------------------------------
namespace parts
{
    // input network
    constexpr double R1 = 2.2e6, R3 = 820.0e3, R4 = 680.0e3;
    constexpr double C2 = 10.0e-9, C3 = 470.0e-12;
    constexpr double sourceZ = 20.0e3;            // assumed pickup/cable impedance against C3

    // coupling into the phase splitter
    constexpr double R9 = 39.0e3, R11 = 470.0e3, R12 = 330.0e3, C6 = 10.0e-9;

    // phase splitter bias + rectifier
    constexpr double R15 = 2.2e6, R16 = 820.0e3, R17 = 100.0e3;
    constexpr double C10 = 10.0e-9;
    constexpr double Vc0 = 6.65;                  // Q3 collector DC (estimated)
    constexpr double Ve0 = 2.35;                  // Q3 emitter DC   (estimated)

    // output
    constexpr double P2 = 1.0e6;
    constexpr double C11 = 10.0e-9, R18 = 2.2e6, R19 = 2.2e6;
    constexpr double C12 = 100.0e-9, R21 = 150.0e3;

    // 1N4148 (SPICE defaults)
    constexpr double diodeIs = 2.52e-9;
    constexpr double diodeN  = 1.752;
    constexpr double thermalV = 0.02585;
}

// --------------------------------- filters ---------------------------------
struct OnePole
{
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;

    void setHighpass (double fc, double fs)
    {
        const double k = std::tan (pi * fc / fs);
        b0 = 1.0 / (1.0 + k); b1 = -b0; a1 = (k - 1.0) / (1.0 + k);
    }
    void setLowpass (double fc, double fs)
    {
        const double k = std::tan (pi * fc / fs);
        b0 = k / (1.0 + k); b1 = b0; a1 = (k - 1.0) / (1.0 + k);
    }
    void reset() { x1 = y1 = 0.0; }
    double process (double x)
    {
        const double y = b0 * x + b1 * x1 - a1 * y1;
        x1 = x; y1 = y;
        return y;
    }
};

inline double rcCorner (double r, double c) { return 1.0 / (2.0 * pi * r * c); }

// Asymmetric soft clip: different headroom for positive and negative swings.
inline double asymClip (double x, double posLimit, double negLimit)
{
    return x >= 0.0 ? posLimit * std::tanh (x / posLimit)
                    : negLimit * std::tanh (x / negLimit);
}

// ------------------------------ rectifier ----------------------------------
// D1 and D2 both feed node N, which has R17 to ground. The phase splitter
// gives A = A0 - s (collector, inverted) and B = B0 + s (emitter). R15/R16
// pre-bias both diodes to just below conduction, which is what lets small
// signals through. Bias values come from solving the DC network.
struct RectifierBias { double A0 = 0.8, B0 = 0.8, N0 = 0.45; };

inline double solveAnodeBias (double vSupply, double rBias, double n0)
{
    using namespace parts;
    const double nVt = diodeN * thermalV;
    double lo = n0, hi = vSupply;
    for (int i = 0; i < 80; ++i)
    {
        const double mid = 0.5 * (lo + hi);
        const double iR = (vSupply - mid) / rBias;
        const double iD = diodeIs * (std::exp (std::min ((mid - n0) / nVt, 40.0)) - 1.0);
        if (iD > iR) hi = mid; else lo = mid;
    }
    return 0.5 * (lo + hi);
}

inline RectifierBias solveRectifierBias()
{
    using namespace parts;
    RectifierBias b;
    double n0 = 0.4;
    for (int it = 0; it < 80; ++it)
    {
        b.A0 = solveAnodeBias (Vc0, R15, n0);
        b.B0 = solveAnodeBias (Ve0, R16, n0);
        const double i1 = (Vc0 - b.A0) / R15, i2 = (Ve0 - b.B0) / R16;
        n0 += 0.5 * ((i1 + i2) * R17 - n0);
    }
    b.N0 = n0;
    return b;
}

class Rectifier
{
public:
    void prepare (const RectifierBias& b) { bias = b; v = b.N0; }
    void reset() { v = bias.N0; }
    const RectifierBias& getBias() const { return bias; }

    double process (double s)
    {
        using namespace parts;
        const double nVt = diodeN * thermalV;
        const double A = bias.A0 - s, B = bias.B0 + s;

        for (int it = 0; it < 24; ++it)
        {
            const double e1 = std::exp (std::clamp ((A - v) / nVt, -40.0, 40.0));
            const double e2 = std::exp (std::clamp ((B - v) / nVt, -40.0, 40.0));
            const double f  = diodeIs * (e1 - 1.0) + diodeIs * (e2 - 1.0) - v / R17;
            const double df = -diodeIs / nVt * (e1 + e2) - 1.0 / R17;
            const double dv = std::clamp (-f / df, -0.5, 0.5);
            v += dv;
            if (std::abs (dv) < 1.0e-9) break;
        }
        return v;
    }

private:
    RectifierBias bias;
    double v = 0.45;
};

// The rectifier's curve (output above its resting point, for every input swing), solved from the same circuit
// equation; the ADAA table below (shared by all channels) holds it together with Q3's clip.
inline double rectifierCurve (double s, const RectifierBias& b)
{
    using namespace parts;
    const double nVt = diodeN * thermalV;
    const double A = b.A0 - s, B = b.B0 + s;
    double v = b.N0;
    for (int it = 0; it < 200; ++it)
    {
        const double e1 = std::exp (std::clamp ((A - v) / nVt, -60.0, 60.0));
        const double e2 = std::exp (std::clamp ((B - v) / nVt, -60.0, 60.0));
        const double f  = diodeIs * (e1 - 1.0) + diodeIs * (e2 - 1.0) - v / R17;
        const double df = -diodeIs / nVt * (e1 + e2) - 1.0 / R17;
        const double dv = std::clamp (-f / df, -0.5, 0.5);
        v += dv;
        if (std::abs (dv) < 1.0e-13) break;
    }
    return v - b.N0;
}

inline const ufx::adaa::TableCurve& splitterAndRectifierTable()
{
    static const ufx::adaa::TableCurve t = []
    {
        const RectifierBias b = solveRectifierBias();
        // Q3's clip and the rectifier together, as one curve: ADAA on the pair avoids the aliasing the clip would
        // otherwise hand to the rectifier
        ufx::adaa::TableCurve c; c.build ([&] (double v) { return rectifierCurve (asymClip (v, 1.75, 2.3), b); }, 64.0, 0.05, 4096); return c;
    }();
    return t;
}

// ------------------------------- 4x oversampling ---------------------------
// The octave stage alone runs at four times the host rate. A full-wave rectifier doubles every frequency it is fed,
// and the tones feeding it are already squared off by Q1/Q2, so what it makes reaches far past Nyquist; ADAA cannot
// keep that from folding back the way it can for a plain clipper. Two 2x stages of polyphase IIR half-band filters
// (pairs of all-pass chains): no reported latency, a few samples of delay at the very top only, flat to 20 kHz
// within 1e-9 dB and about -99 dB in the stop band.
struct HalfBand
{
    static constexpr int kMax = 8;
    std::array<double, kMax> a {};
    int n = 0;
    struct Chain { std::array<double, kMax / 2> x1 {}, y1 {}; };
    Chain c0, c1;
    double prevOdd = 0.0;

    template <size_t N> void set (const std::array<double, N>& coefs) { n = (int) N; for (size_t i = 0; i < N; ++i) a[i] = coefs[i]; }
    void reset() { c0 = {}; c1 = {}; prevOdd = 0.0; }

    // the all-pass chain made of every second coefficient, from 'first'
    double run (Chain& c, int first, double x)
    {
        for (int i = first, k = 0; i < n; i += 2, ++k)
        {
            const double y = a[(size_t) i] * (x - c.y1[(size_t) k]) + c.x1[(size_t) k];
            c.x1[(size_t) k] = x; c.y1[(size_t) k] = y; x = y;
        }
        return x;
    }
    // one sample in, two out (at twice the rate)
    void up (double x, double& even, double& odd) { even = run (c0, 0, x); odd = run (c1, 1, x); }
    // two samples in (at twice the rate), one out
    double down (double even, double odd)
    {
        const double y = 0.5 * (run (c0, 0, even) + run (c1, 1, prevOdd));
        prevOdd = odd;
        return y;
    }
};

class Oversampled4x
{
public:
    Oversampled4x()
    {
        static constexpr std::array<double, 8> k1 { 0.040633460924, 0.150505129023, 0.300757055992, 0.460774504961,
                                                    0.609524314896, 0.738503841119, 0.849223810392, 0.949742783705 };
        static constexpr std::array<double, 4> k2 { 0.068833225195, 0.252219560295, 0.505996957989, 0.813394666607 };
        up1.set (k1); dn1.set (k1); up2.set (k2); dn2.set (k2);
    }
    void reset() { up1.reset(); dn1.reset(); up2.reset(); dn2.reset(); }

    template <class Fn> double process (double x, Fn&& f)
    {
        double e, o, u[4];
        up1.up (x, e, o);
        up2.up (e, u[0], u[1]);              // the second stage runs on the 2x stream, in time order
        up2.up (o, u[2], u[3]);
        for (double& v : u) v = f (v);
        const double d0 = dn2.down (u[0], u[1]);
        const double d1 = dn2.down (u[2], u[3]);
        return dn1.down (d0, d1);
    }

private:
    HalfBand up1, dn1, up2, dn2;
};

// ------------------------------- the effect --------------------------------
struct ChannelParams
{
    double drive = 0.3, volume = 0.7, blend = 0.0;   // 0..1
    double inGain = 1.0, outGain = 1.0;              // linear, applied to FS audio
    bool   active = true;
};

class OctaveChannel
{
public:
    void prepare (double sampleRate)
    {
        using namespace parts;
        fs = sampleRate;

        const double rBase = 1.0 / (1.0 / R3 + 1.0 / R4);               // C1 grounds the supply side
        const double rIn   = 1.0 / (1.0 / R1 + 1.0 / rBase);
        inHP.setHighpass (rcCorner (rIn, C2), fs);                       // ~50 Hz
        inLP.setLowpass  (rcCorner (sourceZ, C3), fs);                   // ~17 kHz
        stageLP.setLowpass (9000.0, 4.0 * fs);                           // gain-stage bandwidth (at the 4x rate)
        c6HP.setHighpass (rcCorner (R9 + 1.0 / (1.0 / R11 + 1.0 / R12), C6), 4.0 * fs);   // ~68 Hz (at the 4x rate)

        c10HP.setHighpass (rcCorner (P2, C10), fs);                      // ~16 Hz
        c11HP.setHighpass (rcCorner (1.0 / (1.0 / R18 + 1.0 / R19), C11), fs);      // ~14 Hz
        c12HP.setHighpass (rcCorner (R21, C12), fs);                     // ~11 Hz

        rectifier.prepare (solveRectifierBias());
        // The gain stage's clip keeps ADAA's gentle top-end roll-off (no compensator): it is followed by the stage's own
        // 9 kHz bandwidth limit anyway, and leaving it out measured 4 dB less aliasing. The last curve is compensated,
        // so the pedal's top end stays as it was.
        clipQ12.compensate = false;
        reset();
        current = target;
        bypassMix = target.active ? 1.0 : 0.0;
        refresh();
    }

    void reset()
    {
        inHP.reset(); inLP.reset(); stageLP.reset(); c6HP.reset();
        c10HP.reset(); c11HP.reset(); c12HP.reset(); rectifier.reset();
        os4.reset();
        clipQ12.reset(); octave.reset();
    }

    void setTarget (const ChannelParams& p) { target = p; }

    // call every ~16 samples
    void updateCoefficients()
    {
        const double s = 0.2;
        current.drive   += (target.drive   - current.drive)   * s;
        current.volume  += (target.volume  - current.volume)  * s;
        current.blend   += (target.blend   - current.blend)   * s;
        current.inGain  += (target.inGain  - current.inGain)  * s;
        current.outGain += (target.outGain - current.outGain) * s;
        bypassMix       += ((target.active ? 1.0 : 0.0) - bypassMix) * s;
        refresh();
    }

    // x: audio in full-scale units. Returns audio in full-scale units.
    // The two transistor clips and the rectifier are alias-suppressed with second-order ADAA (Adaa.h), so the circuit
    // runs at the host rate.
    double process (double x)
    {
        // map FS to volts (roughly guitar level), then through the circuit
        double v = inLP.process (inHP.process (x * 0.5 * current.inGain));

        // Q1/Q2 gain stage and its asymmetric clip (asymClip (v, 2.0, 3.0)), the stage's bandwidth, C6, then Q3 and
        // the rectifier: run at four times the host rate (see Oversampled4x), each curve still with ADAA there
        const double g = gainLin;
        const double n = os4.process (v, [this, g] (double s)
        {
            s = clipQ12.process (s * g);
            s = stageLP.process (s);
            s = c6HP.process (s);
            // Q3 phase splitter (limited headroom, asymmetric: asymClip (v, 1.75, 2.3)), then the diodes + R17, a
            // full-wave rectifier (rectifier.process (s) - N0): one alias-suppressed curve for the two
            return octave.process (s);
        });

        // C10 -> VOLUME -> C11 -> Q4 buffer -> C12
        double w = c12HP.process (c11HP.process (c10HP.process (n)));
        w *= current.volume * current.volume;

        const double wet = (w * 0.4) * current.outGain + current.blend * x;
        return bypassMix * wet + (1.0 - bypassMix) * x;
    }

private:
    void refresh()
    {
        gainLin = std::pow (10.0, (12.0 + 44.0 * current.drive) / 20.0);   // +12..+56 dB
    }

    double fs = 48000.0;
    ChannelParams target, current;
    double bypassMix = 1.0, gainLin = 10.0;
    OnePole inHP, inLP, stageLP, c6HP, c10HP, c11HP, c12HP;
    Rectifier rectifier;                             // the plain rectifier (kept for the tests)
    ufx::adaa::Shaper<ufx::adaa::AsymSoftLimit> clipQ12 { { 2.0, 3.0 } };
    ufx::adaa::Shaper<ufx::adaa::TableRef> octave { { &splitterAndRectifierTable() } };
    Oversampled4x os4;


};

} // namespace octave
