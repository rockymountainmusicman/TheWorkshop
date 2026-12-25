#pragma once
// ---------------------------------------------------------------------------
//  GoldCircuit.h  -  model of a clean-blend overdrive
//
//  JUCE-free so it can be unit-tested with a plain compiler.
//  Signal path (see docs/circuit-notes.md):
//
//    input buffer -+-> low clean path  (R7, C16, R19) ------------------------+
//                  +-> mid/high clean path (R5/C4, R8, C6/R9, gain pot B) ---+
//                  |                                                         v
//                  +-> C3, R6/C5, gain pot A -> gain stage -> diodes -> R16  sum (R20/C13) -> treble shelf -> level
//
//  The gain pot is a dual pot: it turns the drive path's input up, raises the gain stage's gain and fades the mid/high
//  clean path, all at once. At zero the drive path is silent and only the clean paths are left.
//
//  Everything is double precision in "volts" (1.0 = 1 V). Runs at the host rate: the rails and the diode clipper
//  are alias-suppressed with second-order ADAA (Adaa.h) instead of oversampling.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <array>
#include <cmath>
#include "Adaa.h"

namespace gold
{
constexpr double pi = 3.14159265358979323846;

// ------------------------------- parts list --------------------------------
namespace parts
{
    // input coupling and the low clean path
    constexpr double C3 = 100.0e-9, R6 = 10.0e3, C5 = 68.0e-9;
    constexpr double R7 = 1.5e3, C16 = 1.0e-6, R19 = 15.0e3;

    // gain stage (non-inverting)
    constexpr double gainPot = 100.0e3;   // both halves of the dual pot, linear
    constexpr double R10 = 2.0e3, R11 = 15.0e3, C7 = 82.0e-9;
    constexpr double R12 = 422.0e3, C8 = 390.0e-12;
    constexpr double gainRailVolts = 4.5; // this op-amp runs on 9 V

    // clipper
    constexpr double R13 = 1.0e3;
    constexpr double diodeIs = 2.0e-7;    // germanium 1N34A-ish (knee ~0.3 V at 1 mA)
    constexpr double diodeN  = 1.3;
    constexpr double thermalV = 0.02585;

    // mid/high clean path, and the network it shares with the clipped path
    constexpr double R5 = 5.1e3, C4 = 68.0e-9, R8 = 1.5e3, R9 = 1.0e3, C6 = 390.0e-9;
    constexpr double R15 = 22.0e3, C11 = 2.2e-9, R16 = 47.0e3, R17 = 27.0e3, R18 = 12.0e3, C12 = 27.0e-9;

    // summing amp (runs on the charge pump's +-9 V to 18 V, so it has far more headroom)
    constexpr double R20 = 392.0e3, C13 = 820.0e-12;
    constexpr double railVolts = 12.0;

    // A full-scale sample is this many volts at the pedal's input. Set by matching how hard a hardware pedal of this type
    // clips on the same guitar recording at the same knob positions.
    constexpr double inputVolts = 1.5;

    // treble control
    constexpr double treblePot = 10.0e3, R22 = 100.0e3, R21 = 1.8e3, R23 = 4.7e3, R24 = 100.0e3, C14 = 3.9e-9;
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

// One-pole low-pass whose level is right at DC and at half the sample rate, where the bilinear transform would lose the
// top end.
inline BiquadCoeffs lowpassMatched (double fc, double fs)
{
    const double p = std::exp (-2.0 * pi * fc / fs);
    const double top = (1.0 + p) / std::sqrt (1.0 + 0.25 * fs * fs / (fc * fc));
    return { ((1.0 - p) + top) / 2.0, ((1.0 - p) - top) / 2.0, 0.0, -p, 0.0 };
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
//   Zg = R10 + Rp + (R11 || C7),  Rp = (1 - gain) * 100k
// So 4.6x (13 dB) at minimum and, in the upper mids, over 60x (36 dB) at maximum.
inline BiquadCoeffs gainStageCoeffs (double gainKnob, double fs)
{
    using namespace parts;
    const double Ra = R10 + (1.0 - gainKnob) * gainPot;
    const double t1 = C7 * R11, t2 = R12 * C8;
    const double d0 = Ra + R11, d1 = Ra * t1 + t2 * (Ra + R11), d2 = Ra * t1 * t2;
    return bilinear (d0 + R12, d1 + R12 * t1, d2, d0, d1, d2, fs);
}

// Treble control: shelf above about 400 Hz, from -8 dB to +17 dB. Halfway is +3 dB, not flat, as in the circuit: it
// gives back some of what the summing amp's 495 Hz low-pass takes away.
inline BiquadCoeffs trebleCoeffs (double trebleKnob, double fs)
{
    using namespace parts;
    const double g1 = 1.0 / R22, g4 = 1.0 / R24;
    const double g2 = 1.0 / (R21 + (1.0 - trebleKnob) * treblePot);
    const double g3 = 1.0 / (R23 + trebleKnob * treblePot);
    return bilinear (g1 * (g2 + g3), C14 * (g1 + g2), 0.0, g4 * (g2 + g3), C14 * (g3 + g4), 0.0, fs);
}

// The Clip Filter control: neutral at 1500 Hz (the circuit as built), brighter clipped sound above, darker below.
constexpr double clipFilterNeutral = 1500.0;
inline BiquadCoeffs clipFilterCoeffs (double hz, double fs)
{
    return bilinear (1.0, 1.0 / (2.0 * pi * clipFilterNeutral), 0.0, 1.0, 1.0 / (2.0 * pi * hz), 0.0, fs);
}

// The Clean Fade control: neutral at 0.7 (the dual pot as built). Lower keeps more clean at high gain, higher less.
constexpr double cleanFadeNeutral = 0.7;
inline double cleanFadeGain (double fade, double gainKnob)
{
    return (1.0 - fade * gainKnob) / (1.0 - cleanFadeNeutral * gainKnob);
}

// A capacitor for the trapezoidal rule: current = g v - h.
struct Cap
{
    double g = 0, h = 0;
    void set (double farads, double fs) { g = 2.0 * farads * fs; }
    void reset() { h = 0; }
    void update (double v) { h = 2.0 * g * v - h; }
};

// A resistor and a capacitor in series: current = gs (v - h / g).
struct SeriesRC
{
    Cap c;
    double gs = 0;
    void set (double ohms, double farads, double fs) { c.set (farads, fs); gs = 1.0 / (ohms + 1.0 / c.g); }
    void reset() { c.reset(); }
    double source() const { return gs * c.h / c.g; }
    double current (double v) const { return gs * v - source(); }
    void update (double i) { c.h += 2.0 * i; }
};

// C3 feeding gain pot A (through R6 || C5) and the low clean path.
class InputNetwork
{
public:
    void prepare (double fs) { c3.set (parts::C3, fs); c5.set (parts::C5, fs); c16.set (parts::C16, fs); }
    void reset() { c3.reset(); c5.reset(); c16.reset(); }
    void setGain (double gain) { gPot = 1.0 / std::max (gain * parts::gainPot, 1.0); }

    // toDrive: volts into the gain stage. lowClean: current into the summing amp.
    void process (double vi, double& toDrive, double& lowClean)
    {
        using namespace parts;
        constexpr double g7 = 1.0 / R7, g19 = 1.0 / R19;
        const double a5 = c5.g + 1.0 / R6, dP = 1.0 / (a5 + gPot), dE = 1.0 / (g7 + c16.g + g19);
        const double b = (c3.g * vi - c3.h + c5.h * (1.0 - a5 * dP) + g7 * c16.h * dE)
                           / (c3.g + a5 * (1.0 - a5 * dP) + g7 * (1.0 - g7 * dE));
        const double p = (a5 * b - c5.h) * dP;
        const double e = (g7 * b + c16.h) * dE;
        c3.update (vi - b); c5.update (b - p); c16.update (e);
        toDrive = p; lowClean = e * g19;
    }

private:
    Cap c3, c5, c16;
    double gPot = 1.0;
};

// Everything between the input buffer, the diodes and the summing amp: the mid/high clean path through gain pot B, and
// R16 with C11/R15 for the clipped path. Returns the current into the summing amp.
class BlendNetwork
{
public:
    void prepare (double fs)
    {
        using namespace parts;
        c4.set (C4, fs); s6.set (R9, C6, fs); s11.set (R15, C11, fs); s12.set (R18, C12, fs);
    }
    void reset() { c4.reset(); s6.reset(); s11.reset(); s12.reset(); }
    void setGain (double gain)
    {
        gTop = 1.0 / std::max (gain * parts::gainPot, 1.0);
        gBottom = 1.0 / std::max ((1.0 - gain) * parts::gainPot, 1.0);
    }

    double process (double clean, double clipped)
    {
        using namespace parts;
        const double a4 = c4.g + 1.0 / R5;
        const double yA = a4 + 1.0 / R8 + s6.gs + gTop, yN = gTop + gBottom + 1.0 / R17 + s11.gs + s12.gs;
        const double iA = a4 * clean - c4.h + s6.source();
        const double iN = s11.gs * clipped - s11.source() + s12.source();
        const double det = 1.0 / (yA * yN - gTop * gTop);
        const double a = (iA * yN + iN * gTop) * det, n = (iN * yA + iA * gTop) * det;
        const double i12 = s12.current (n);
        c4.update (clean - a); s6.update (s6.current (a)); s11.update (s11.current (clipped - n)); s12.update (i12);
        return n / R17 + i12 + clipped / R16;
    }

private:
    Cap c4;
    SeriesRC s6, s11, s12;
    double gTop = 1.0, gBottom = 1.0;
};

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

// ------------------------------- diode choices -----------------------------
// What can sit on each side of the clipper: side A conducts on the positive half of the wave, side B on the negative.
// Germanium on both sides is the circuit as built. With two different sides the wave clips unevenly, which adds even
// harmonics.
enum Diode { germanium, schottky, silicon, redLed, zener, numDiodes };

// I = Is (exp (v / slope) - 1), typical values. "clips at" is the level a driven-hard clipper settles near.
struct DiodeModel { double Is, slope; };
inline DiodeModel diodeModel (int d)
{
    switch (d)
    {
        case schottky: return { 1.6e-7, 1.10 * parts::thermalV };      // BAT41 type, clips at 0.3 V
        case silicon:  return { 2.52e-9, 1.752 * parts::thermalV };    // 1N4148, clips at 0.65 V
        case redLed:   return { 1.4e-20, 1.70 * parts::thermalV };     // clips at 1.75 V
        case zener:    return { 1.0e-6, 0.47 };                        // two 3.3 V Zeners back to back: 4 V at 5 mA, and
                                                                       // a soft knee, as low-voltage Zeners have
        default:       return { parts::diodeIs, parts::diodeN * parts::thermalV };
    }
}

constexpr int numPairs = numDiodes * numDiodes;
inline int pairIndex (int a, int b) { return std::clamp (a, 0, numDiodes - 1) * numDiodes + std::clamp (b, 0, numDiodes - 1); }

// R13 into diode A one way and diode B the other: solves (x - y) / R13 = Ia (y) - Ib (-y).
struct DiodeSidesSolver
{
    DiodeModel a, b;
    double operator() (double x) const
    {
        const double big = std::abs (x) / parts::R13;
        double y = x > 0.0 ? a.slope * std::log1p (big / a.Is) : -b.slope * std::log1p (big / b.Is);   // all of x across R13
        if (std::abs (y) > std::abs (x)) y = x;
        for (int it = 0; it < 80; ++it)
        {
            const double ea = std::exp (std::clamp ( y / a.slope, -60.0, 60.0));
            const double eb = std::exp (std::clamp (-y / b.slope, -60.0, 60.0));
            const double F  = (x - y) / parts::R13 - a.Is * (ea - 1.0) + b.Is * (eb - 1.0);
            const double dF = -1.0 / parts::R13 - a.Is / a.slope * ea - b.Is / b.slope * eb;
            const double dy = std::clamp (-F / dF, -0.25, 0.25);
            y += dy;
            if (std::abs (dy) < 1.0e-13) break;
        }
        return y;
    }
};

// The op-amp's rail, then the diodes: alias-suppressed as a pair with one band split.
using ClipStage = ufx::adaa::SplitShaper<ufx::adaa::SoftLimit, ufx::adaa::TableRef>;

// Every pair's curve as an ADAA table (the circuit equation, solved once for every input voltage) and a clip stage ready
// to copy. Built once, off the audio thread, and shared by all channels.
struct ClipperBank
{
    std::array<ufx::adaa::TableCurve, numPairs> table;
    std::array<ClipStage, numPairs> stage;
    std::array<double, numPairs> limit {};

    ClipperBank()
    {
        for (int a = 0; a < numDiodes; ++a)
            for (int b = 0; b < numDiodes; ++b)
            {
                const auto i = (size_t) pairIndex (a, b);
                if (a == germanium && b == germanium)
                {
                    ufx::adaa::DiodePairSolver d;
                    d.R = parts::R13; d.Is = parts::diodeIs; d.vf = d.vr = parts::diodeN * parts::thermalV;
                    table[i].build (d, 64.0, 0.05, 2048);
                }
                else
                    table[i].build (DiodeSidesSolver { diodeModel (a), diodeModel (b) }, 64.0, 0.05, 2048);
                limit[i] = std::max (std::abs (table[i].f (parts::gainRailVolts)), std::abs (table[i].f (-parts::gainRailVolts)));
                stage[i] = ClipStage { { parts::gainRailVolts }, { &table[i] } };
                stage[i].curveChanged();        // builds its gain table here, so prepare() has nothing slow left to do
            }
    }
    ClipperBank (const ClipperBank&) = delete;
};
inline const ClipperBank& clipperBank() { static const ClipperBank b; return b; }
inline const ufx::adaa::TableCurve& clipperTable() { return clipperBank().table[0]; }   // germanium on both sides

// The level match: how many dB louder each pair is than germanium at the same knobs, by gain setting. Measured (K-weighted)
// on three dry Telecaster recordings; harder or softer playing moves it by a dB or two.
constexpr int numLoudnessPoints = 8;
constexpr double loudnessGains[numLoudnessPoints] { 0.0, 0.1, 0.2, 0.35, 0.5, 0.7, 0.85, 1.0 };
inline double pairLoudness (int a, int b, double gainKnob)
{
    static constexpr double dB[15][numLoudnessPoints] {
        { 0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0 },     // germanium + germanium
        { 0, -0.1, -0.1, -0.2, -0.2, -0.3, -0.3, -0.5 },     // germanium + Schottky
        { 0,  0.2,  0.3,  0.5,  0.8,  1.3,  2.0,  3.1 },     // germanium + silicon
        { 0,  0.2,  0.4,  0.6,  0.9,  1.7,  3.3,  8.0 },     // germanium + LED
        { 0,  0.2,  0.3,  0.6,  0.9,  1.7,  3.3,  9.4 },     // germanium + Zener
        { 0, -0.2, -0.3, -0.4, -0.5, -0.6, -0.8, -1.1 },     // Schottky + Schottky
        { 0,  0.0,  0.2,  0.3,  0.5,  1.0,  1.7,  2.8 },     // Schottky + silicon
        { 0,  0.1,  0.2,  0.4,  0.7,  1.5,  3.1,  7.8 },     // Schottky + LED
        { 0,  0.1,  0.2,  0.4,  0.6,  1.5,  3.1,  9.2 },     // Schottky + Zener
        { 0,  0.8,  1.2,  1.6,  2.1,  3.0,  3.9,  5.3 },     // silicon + silicon
        { 0,  0.8,  1.2,  1.7,  2.2,  3.3,  4.9,  9.1 },     // silicon + LED
        { 0,  0.8,  1.2,  1.7,  2.2,  3.3,  4.9, 10.2 },     // silicon + Zener
        { 0,  1.0,  1.4,  2.0,  2.7,  4.3,  6.5, 11.6 },     // LED + LED
        { 0,  1.0,  1.4,  2.0,  2.7,  4.3,  6.5, 12.3 },     // LED + Zener
        { 0,  1.0,  1.4,  2.0,  2.7,  4.3,  6.6, 12.9 },     // Zener + Zener
    };
    a = std::clamp (a, 0, numDiodes - 1); b = std::clamp (b, 0, numDiodes - 1);
    const int lo = std::min (a, b), hi = std::max (a, b);
    const auto& row = dB[lo * numDiodes - lo * (lo - 1) / 2 + hi - lo];
    int i = 0;
    while (i < numLoudnessPoints - 2 && gainKnob > loudnessGains[i + 1]) ++i;
    const double t = std::clamp ((gainKnob - loudnessGains[i]) / (loudnessGains[i + 1] - loudnessGains[i]), 0.0, 1.0);
    return row[i] + (row[i + 1] - row[i]) * t;
}
inline double diodeMakeup (int a, int b, double gainKnob)
{
    return a == germanium && b == germanium ? 1.0 : std::pow (10.0, -pairLoudness (a, b, gainKnob) / 20.0);
}
// ------------------------------- the effect --------------------------------
struct ChannelParams
{
    double gain = 0.4, treble = 0.5, volume = 0.7;   // 0..1
    double cleanFade = cleanFadeNeutral;             // 0.7 = as the circuit is built
    double clipFreq = clipFilterNeutral;             // Hz, 1500 = as the circuit is built
    double inGain = 1.0, outGain = 1.0;              // linear, applied to FS audio
    int    diodeA = germanium, diodeB = germanium;   // the clipper's two sides (see Diode)
    bool   active = true;
};

class GoldChannel
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        inHP.c    = highpass1 (1.6, fs);       // C1 0.1u into R2 1M
        c9HP.c    = highpass1 (3.3, fs);       // C9 1u into ~48k
        sumLP.c   = lowpassMatched (1.0 / (2.0 * pi * parts::R20 * parts::C13), fs);   // 495 Hz
        input.prepare (fs); blend.prepare (fs);
        outHP.c   = highpass1 (3.4, fs);       // C15 4u7 into the level pot
        clip = clipperBank().stage;
        for (size_t i = 0; i < clip.size(); ++i) { clip[i].prepare (fs, 6000.0, clipperBank().limit[i]); c10HP[i].c = highpass1 (3.4, fs); }
        fadeStep = 1.0 / (0.010 * fs);
        reset();
        current = target;
        pair = nextPair = pairIndex (target.diodeA, target.diodeB); fade = 0.0;
        makeup = diodeMakeup (target.diodeA, target.diodeB, target.gain);
        bypassMix = target.active ? 1.0 : 0.0;
        refresh();
    }

    void reset()
    {
        inHP.reset(); c9HP.reset(); input.reset(); blend.reset(); sumLP.reset();
        clipTone.reset(); outHP.reset(); stage.reset(); treble.reset(); clipper.reset();
        for (auto& c : clip) c.reset();
        for (auto& h : c10HP) h.reset();
        rail2.reset(); for (int i = 0; i < 2; ++i) { matchClean[i].reset(); matchLow[i].reset(); }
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
        makeup          += (diodeMakeup (target.diodeA, target.diodeB, current.gain) - makeup) * s;
        if (nextPair == pair)                        // other diodes: start them from rest and cross over to them
            if (const int wanted = pairIndex (target.diodeA, target.diodeB); wanted != pair)
            {
                nextPair = wanted; fade = 0.0;
                clip[(size_t) wanted].reset(); c10HP[(size_t) wanted].reset();
            }
        bypassMix       += ((target.active ? 1.0 : 0.0) - bypassMix) * s;
        refresh();
    }

    // x: audio in full-scale units. Returns audio in full-scale units.
    double process (double x)
    {
        using namespace parts;

        const double buf = inHP.process (x * inputVolts * current.inGain);   // input buffer

        double drive = 0, lowClean = 0;
        input.process (buf, drive, lowClean);

        // gain path
        // gainRailVolts tanh (g / gainRailVolts), C9's 3 Hz coupling (run first), then the diode clipper: alias-suppressed
        // as a pair with the band split (ADAA on the band below 6 kHz, their describing-function gain above)
        const double intoClip = c9HP.process (stage.process (drive));
        double g = clipPair (pair, intoClip);
        if (nextPair != pair)
        {
            fade += fadeStep;
            g += (clipPair (nextPair, intoClip) - g) * std::min (fade, 1.0);
            if (fade >= 1.0) pair = nextPair;
        }
        g = clipTone.process (g);

        // The clean side goes through the same linear response as the two ADAA stages on the gain side, so the blend
        // stays in phase.
        const double clean = matchClean[1].process (matchClean[0].process (buf * cleanGain));
        const double low   = matchLow[1].process (matchLow[0].process (lowClean * cleanGain));

        // summing amp -> treble -> level
        double sum = sumLP.process ((low + blend.process (clean, g)) * R20);
        sum = rail2.process (sum);                       // clean up to about 10 V, then a soft knee, alias-suppressed
        sum = treble.process (sum);
        double w = outHP.process (sum) * current.volume * current.volume * 0.3 * current.outGain * makeup;

        return bypassMix * w + (1.0 - bypassMix) * x;
    }

private:
    // An uneven pair leaves a constant voltage behind; C10 after the diodes blocks it. (An even pair makes none, so it
    // skips the filter.)
    double clipPair (int i, double x)
    {
        const double y = clip[(size_t) i].process (x);
        return i / numDiodes == i % numDiodes ? y : c10HP[(size_t) i].process (y);
    }

    void refresh()
    {
        stage.c  = gainStageCoeffs (current.gain, fs);
        treble.c = trebleCoeffs (current.treble, fs);
        clipTone.c = clipFilterCoeffs (current.clipFreq, fs);
        cleanGain = cleanFadeGain (current.cleanFade, current.gain);
        input.setGain (current.gain); blend.setGain (current.gain);
    }

    double fs = 48000.0;
    ChannelParams target, current;
    double bypassMix = 1.0, cleanGain = 1.0;
    Biquad inHP, c9HP, clipTone, sumLP, outHP, stage, treble;
    InputNetwork input;
    BlendNetwork blend;
    DiodeClipper clipper;                            // the plain clipper (kept for the tests and the editor)
    std::array<ClipStage, numPairs> clip;            // one per pair of diodes; only the chosen one runs
    std::array<Biquad, numPairs> c10HP;
    int pair = 0, nextPair = 0;
    double fade = 0.0, fadeStep = 1.0, makeup = 1.0;
    ufx::adaa::Shaper<ufx::adaa::KneeLimit> rail2 { ufx::adaa::KneeLimit { parts::railVolts, 0.8 } };
    ufx::adaa::LinearMatch matchClean[2], matchLow[2];
};

} // namespace gold
