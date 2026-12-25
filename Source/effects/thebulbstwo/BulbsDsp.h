#pragma once
// JUCE-free DSP for The Bulbs Two: a tube saturator. Six tube voicings, each with a triode / pentode character, a bias control, drive,
// a power-supply "sag" compression, and a small tone voicing. These are original approximations of how each tube type tends to
// behave (headroom, symmetry, even/odd harmonic balance, compression); they are not circuit models of any specific make.
#include <algorithm>
#include <array>
#include <cmath>
#include "Adaa.h"

namespace bulbs2
{
constexpr double pi = 3.14159265358979323846;
constexpr int kNumTubes = 6;

// order matches the tube selector
enum Tube { T12AY7 = 0, V6SL7, EF86, EL84, V6L6, V6550 };

struct TubeModel
{
    const char* name;
    double inScale;                    // how hard the drive control pushes this tube (low = more headroom)
    double bias0;                      // natural operating-point offset (more offset = more 2nd harmonic)
    double pPosTri, pNegTri;           // knee sharpness, triode wiring (positive / negative half; larger = harder)
    double pPosPen, pNegPen;           // knee sharpness, pentode wiring
    double negTri, negPen;             // how far the negative half swings compared with the positive half (1 = symmetric)
    double quadTri, quadPen;           // square-law term: the 2nd harmonic of a triode (much smaller when wired as a pentode)
    double sag;                        // supply sag: how much loud passages squash the gain
    double lowDb, midDb, midHz, hiDb;  // small tone voicing after the tube
};

inline const TubeModel& model (int i)
{
    static const TubeModel t[kNumTubes] = {
        //  name         inScale bias0  triP  triN  penP  penN  negTri negPen  quadT quadP  sag   low   mid   midHz  hi
        { "12AY7",        1.35,  0.06,  2.4,  1.7,  3.7,  3.1,  0.70, 0.90, 0.36, 0.06,  0.08,  0.5,  0.8,   900, -0.3 },   // first tube of the tweed amps: under half the gain of a 12AX7, slow to break up, sweet
        { "6SL7",         1.90,  0.07,  2.1,  1.5,  3.4,  2.8,  0.66, 0.88, 0.44, 0.07,  0.12,  1.4,  0.6,   350, -1.6 },   // big octal twin triode of the 1940s: thick, round, soft top
        { "EF86",         2.90,  0.07,  2.9,  1.7,  4.8,  3.4,  0.64, 0.86, 0.34, 0.08,  0.06,  0.3,  1.8,  1200,  0.8 },   // small pentode of the early British amps: the most gain here, forward and lively
        { "EL84",         1.75,  0.07,  2.6,  1.7,  4.4,  3.4,  0.66, 0.89, 0.42, 0.07,  0.42, -1.0,  1.4,  2600,  1.8 },   // small British power tube: chimes, breaks up early, squashes
        { "6L6",          0.95,  0.05,  2.7,  1.9,  4.2,  3.6,  0.76, 0.93, 0.30, 0.05,  0.22,  1.8, -1.5,   550,  1.4 },   // big American amps: fat low end, scooped middle, glassy top, breaks up late
        { "6550",         0.60,  0.035, 3.2,  2.1,  4.8,  4.4,  0.83, 0.96, 0.22, 0.035, 0.10,  1.2, -0.6,   350,  0.6 },   // big bass amps: the most headroom, tight and firm
    };
    return t[std::max (0, std::min (kNumTubes - 1, i))];
}

//==============================================================================
struct Params
{
    int    tube = EL84;
    bool   pentode = false;      // false = triode, true = pentode
    double drive = 3.0;          // 0 .. 10  (0 .. +30 dB into the tube)
    double bias = 0.0;           // -5 .. +5 (cold .. hot), moves the operating point
};

// knee(v, p): a smooth clipper, slope 1 at the origin, saturating at +-1; larger p = harder corner
inline double knee (double v, double p)
{
    const double a = std::abs (v);
    return v / std::pow (1.0 + std::pow (a, p), 1.0 / p);
}

// the tube's static curve (before normalising)
inline double rawCurve (double v, const TubeModel& m, bool pentode, double neg)
{
    const double q = pentode ? m.quadPen : m.quadTri;
    v += q * v * v / (1.0 + std::abs (v));                              // square-law bend (bounded, so it never folds back)
    if (v >= 0.0) return knee (v, pentode ? m.pPosPen : m.pPosTri);
    return neg * knee (v / neg, pentode ? m.pNegPen : m.pNegTri);      // swings less far: even harmonics at any drive
}

// everything that is constant for a given setting
struct Operating
{
    double k = 1.0, b = 0.0, fb = 0.0, norm = 1.0, sag = 0.0, neg = 1.0;
    const TubeModel* m = nullptr;
    bool pentode = false;
};

inline Operating makeOperating (const Params& p)
{
    Operating o;
    o.m = &model (p.tube);
    o.pentode = p.pentode;
    o.k = o.m->inScale * std::pow (10.0, std::min (std::max (p.drive, 0.0), 10.0) * 3.0 / 20.0);
    const double bias = std::min (std::max (p.bias, -5.0), 5.0);
    o.b = o.m->bias0 + bias * 0.12;                                          // operating-point offset (hot = more even harmonics)
    o.neg = std::min (std::max ((o.pentode ? o.m->negPen : o.m->negTri) - bias * 0.02, 0.5), 1.0);
    o.fb = rawCurve (o.b, *o.m, o.pentode, o.neg);
    // normalise so that a half-scale signal comes out at about half scale at any drive...
    const double ref = rawCurve (o.k * 0.5 + o.b, *o.m, o.pentode, o.neg) - o.fb;
    o.norm = 0.5 / std::max (ref, 0.02);
    // ...but near zero drive keep small signals at unity gain, so the tube can sit in a chain without changing the level
    const double e = 1.0e-4;
    const double slope = (rawCurve (o.b + e, *o.m, o.pentode, o.neg) - rawCurve (o.b - e, *o.m, o.pentode, o.neg)) / (2 * e) * o.k;
    const double g0 = slope * o.norm;
    if (g0 > 1.0) o.norm *= 1.0 + (1.0 / g0 - 1.0) * (1.0 - std::min (1.0, p.drive / 3.0));
    o.sag = o.m->sag;
    return o;
}

// static transfer function (no sag), used by the editor's curve and the tests
inline double transfer (double x, const Operating& o)
{
    return (rawCurve (o.k * x + o.b, *o.m, o.pentode, o.neg) - o.fb) * o.norm;
}

// The tube's static curve as an ADAA table (Adaa.h), so the stage needs no oversampling. One table serves both channels;
// it is rebuilt (about 0.25 ms) only when the tube, the wiring or the bias-dependent negative swing changes.
// It also holds the curve's "describing function": the gain a sine of amplitude A gets through the curve at the current
// operating point, used for the stage's high band (see Stage).
class CurveTable
{
public:
    static constexpr int kDfPoints = 240;
    static constexpr double kDfMin = 1.0e-3, kDfDecades = 6.0;

    // returns true when the curve table was rebuilt (the stages then call curveChanged)
    bool update (const Operating& o)
    {
        bool rebuilt = false;
        if (o.m != model_ || o.pentode != pentode_ || std::abs (o.neg - neg_) >= 1.0e-3)
        {
            model_ = o.m; pentode_ = o.pentode; neg_ = o.neg;
            const TubeModel& m = *o.m; const bool pen = o.pentode; const double neg = o.neg;
            table.build ([&] (double v) { return rawCurve (v, m, pen, neg); }, 512.0, 0.5, 1024);
            rebuilt = true;
        }
        if (rebuilt || std::abs (o.b - b_) >= 1.0e-4)
        {
            b_ = o.b;
            for (int i = 0; i <= kDfPoints; ++i)
            {
                const double A = kDfMin * std::pow (10.0, i * kDfDecades / kDfPoints);
                double acc = 0.0;
                constexpr int n = 64;
                for (int j = 0; j < n; ++j)
                {
                    const double s = std::sin (2.0 * pi * (j + 0.5) / n);
                    acc += table.f (b_ + A * s) * s;
                }
                df[(size_t) i] = acc * 2.0 / n / A;
            }
        }
        return rebuilt;
    }
    const ufx::adaa::TableCurve& curve() const { return table; }

    // gain (output per input, in the curve's units) of a sine of amplitude A riding on the operating point
    double sineGain (double A) const
    {
        if (A <= kDfMin) return df[0];
        const double t = std::log10 (A / kDfMin) * kDfPoints / kDfDecades;
        if (t >= kDfPoints) return df[kDfPoints] * (kDfMin * std::pow (10.0, kDfDecades)) / A;
        const int i = (int) t;
        return df[(size_t) i] + (df[(size_t) i + 1] - df[(size_t) i]) * (t - i);
    }

private:
    ufx::adaa::TableCurve table;
    std::array<double, kDfPoints + 1> df {};
    const TubeModel* model_ = nullptr;
    bool pentode_ = false;
    double neg_ = -1.0, b_ = 1.0e9;
};

//==============================================================================
struct BiquadCoeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

inline double clampFreq (double f, double fs) { return std::min (std::max (f, 10.0), 0.45 * fs); }

inline BiquadCoeffs norm5 (double b0, double b1, double b2, double a0, double a1, double a2)
{
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

inline BiquadCoeffs highPass (double fs, double f, double q = 0.70710678)
{
    const double w = 2.0 * pi * clampFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
    return norm5 ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}

inline BiquadCoeffs lowPass (double fs, double f, double q = 0.70710678)
{
    const double w = 2.0 * pi * clampFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
    return norm5 ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
}

inline BiquadCoeffs lowShelf (double fs, double f, double gainDb, double q = 0.7)
{
    if (std::abs (gainDb) < 1.0e-4) return {};
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * clampFreq (f, fs) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2.0 * q), sq = 2.0 * std::sqrt (A) * al;
    return norm5 (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                  (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
}

inline BiquadCoeffs highShelf (double fs, double f, double gainDb, double q = 0.7)
{
    if (std::abs (gainDb) < 1.0e-4) return {};
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * clampFreq (f, fs) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2.0 * q), sq = 2.0 * std::sqrt (A) * al;
    return norm5 (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                  (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
}

inline BiquadCoeffs peaking (double fs, double f, double gainDb, double q = 0.8)
{
    if (std::abs (gainDb) < 1.0e-4) return {};
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * clampFreq (f, fs) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
    return norm5 (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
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

// One channel of the tube stage, at the host rate. With a CurveTable the stage is alias-suppressed without oversampling:
//  - the band below about 6 kHz goes through the tube curve with second-order ADAA, so its harmonics are full and clean;
//  - the band above goes past the curve, scaled by the gain the curve gives a sine of the same level (so a loud 10 kHz
//    tone is squashed just like a loud 1 kHz tone). Most of its harmonics would lie above 20 kHz, where they could only
//    fold back down as aliasing, so leaving them out removes most of that aliasing at little cost to what can be heard.
// The two bands are an exact complementary pair (high = input - low), so at low levels the stage is flat.
// Without a CurveTable it is the plain curve (as the editor and older tests use it).
class Stage
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        atk = std::exp (-1.0 / (0.004 * fs));
        rel = std::exp (-1.0 / (0.150 * fs));
        env = 0.0;
        lp1.k = lowPass (fs, kSplitHz); lp2.k = lowPass (fs, kSplitHz);
        relCoef = std::exp (-1.0 / (0.030 * fs));
        smoothCoef = 1.0 - std::exp (-1.0 / (0.005 * fs));
        reset();
    }
    void reset() { env = 0.0; primed = false; lp1.reset(); lp2.reset(); hfMatch.reset(); loMatch.reset(); lvlAll = {}; lvlLo = {}; ceiling.reset(); }

    void setCurve (const CurveTable* t) { table = t; curve.table = t != nullptr ? &t->curve() : nullptr; if (primed) adaa.reprime (curve); }
    void curveChanged() { if (primed && curve.table != nullptr) adaa.reprime (curve); }

    double process (double x, const Operating& o)
    {
        // supply sag: the louder the output has been, the less the tube is pushed
        const double kEff = o.k / (1.0 + o.sag * 2.0 * env);
        const double u = kEff * x + o.b;
        double c;
        if (curve.table != nullptr && curve.table->ready())
        {
            const double lo = lp2.process (lp1.process (x)), hi = x - lo;
            const double uLo = kEff * lo + o.b;
            if (! primed) { adaa.reset (curve, uLo); comp.reset (curve.f (uLo)); primed = true; }
            c = comp.process (adaa.process (uLo, curve));

            // levels of the whole signal and of the low band at the tube's input, smoothed so the gains move without ripple
            const double gAll = table->sineGain (lvlAll.process (std::abs (kEff * x), relCoef, smoothCoef));
            const double gLo  = table->sineGain (lvlLo.process (std::abs (kEff * lo), relCoef, smoothCoef));
            // the high band gets the gain the whole signal would get; the low band's own gain is nudged to the same, so
            // a tone near the split frequency (in both bands at once) comes out at the right level
            c += kEff * (gAll * hfMatch.process (hi) + (gAll - gLo) * loMatch.process (lo));
            // the high band rides on top of the low band's output, so catch the rare peak that would go past the tube's
            // own ceiling (alias-suppressed too; untouched below about 1.3x the ceiling, where steady tones sit)
            c = ceiling.process (c);
        }
        else c = rawCurve (u, *o.m, o.pentode, o.neg);
        const double y = (c - o.fb) * o.norm;
        const double a = std::abs (y);
        env = a > env ? a + (env - a) * atk : a + (env - a) * rel;
        return y;
    }

private:
    static constexpr double kSplitHz = 6000.0;   // 3 kHz dulled the top end (Dec 25)
    double fs = 48000.0, atk = 0.99, rel = 0.999, env = 0.0;
    Biquad lp1, lp2;
    ufx::adaa::LinearMatch hfMatch, loMatch;

    // Level of a signal for the gains, read as the amplitude of a sine with the same power (5 ms window), but never
    // below half the recent peak (largest |sample| of the last 32, 30 ms release), so a sudden transient is not
    // given the big small-signal gain.
    struct Level
    {
        std::array<double, 32> win {};
        int pos = 0;
        double held = 0.0, ms = 0.0;
        double process (double a, double rel, double msCoef)
        {
            win[(size_t) pos] = a; pos = (pos + 1) & 31;
            double m = 0.0;
            for (double v : win) m = std::max (m, v);
            held = m > held ? m : m + (held - m) * rel;
            ms += (a * a - ms) * msCoef;
            return std::max (std::sqrt (2.0 * ms), 0.5 * held);
        }
    };
    Level lvlAll, lvlLo;
    ufx::adaa::Shaper<ufx::adaa::KneeLimit> ceiling { ufx::adaa::KneeLimit { 1.6, 0.8 } };
    double relCoef = 0.999, smoothCoef = 0.02;
    const CurveTable* table = nullptr;
    ufx::adaa::TableRef curve;
    ufx::adaa::Adaa2 adaa;
    ufx::adaa::Compensator comp;
    bool primed = false;
};

inline double magnitudeDb (const BiquadCoeffs& k, double fs, double f)
{
    const double w = 2.0 * pi * f / fs;
    const double c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
    const double nr = k.b0 + k.b1 * c1 + k.b2 * c2, ni = -(k.b1 * s1 + k.b2 * s2);
    const double dr = 1.0 + k.a1 * c1 + k.a2 * c2, di = -(k.a1 * s1 + k.a2 * s2);
    return 10.0 * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di));
}

// Everything after the tube at the normal sample rate: DC blocker, tube voicing and the low-pass. (The high-pass runs before the tube.)
struct PostFilter
{
    Biquad dc, low, mid, hi, lp;
    bool lpOn = false;

    void set (double fs, int tube, double lpHz)
    {
        const auto& m = model (tube);
        dc.k  = highPass (fs, 8.0);
        low.k = lowShelf (fs, 150.0, m.lowDb);
        mid.k = peaking (fs, m.midHz, m.midDb);
        hi.k  = highShelf (fs, 5000.0, m.hiDb);
        lpOn = lpHz < 19000.0;
        lp.k = lpOn ? lowPass (fs, lpHz) : BiquadCoeffs {};
    }
    void reset() { dc.reset(); low.reset(); mid.reset(); hi.reset(); lp.reset(); }
    double process (double x)
    {
        x = dc.process (x);
        x = hi.process (mid.process (low.process (x)));
        return lpOn ? lp.process (x) : x;
    }
};
}
