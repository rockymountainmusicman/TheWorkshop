#pragma once
// TheWyde DSP: a mid/side stereo widener that never touches the mid (L+R) signal's phase or timing.
// Everything happens on the side (L-R) signal, so the mono sum of the output equals the mono sum of the input (times the mid gain),
// which means no comb filtering or phasing when the mix is folded to mono. No Haas delays are used.
#include <cmath>
#include <algorithm>

namespace wyde
{
constexpr double pi = 3.14159265358979323846;

struct Params
{
    double width = 140.0;     // 0..200 % of the original side level
    double midDb = 0.0;       // -12..+12
    double sideDb = 0.0;      // -12..+12 (on top of width)
    double bassMonoHz = 20.0; // 20 = off, up to 500: side is high-passed here so the low end stays centred
    double airDb = 0.0;       // 0..+9, side-only high shelf at 6 kHz
    double spread = 0.0;      // 0..100 %, blends in an all-pass decorrelated copy of the side (wider feel, still mono safe)
    double outDb = 0.0;
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void setHighPass (double fs, double f, double q = 0.70710678)
    {
        const double w = 2 * pi * std::min (f, 0.45 * fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    void setHighShelf (double fs, double f, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * pi * f / fs, c = std::cos (w), s = std::sin (w);
        const double al = s / 2.0 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
        const double a0 = (A + 1) - (A - 1) * c + sq;
        b0 = A * ((A + 1) + (A - 1) * c + sq) / a0;
        b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
        b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
        a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
        a2 = ((A + 1) - (A - 1) * c - sq) / a0;
    }
};

struct AllPass1
{
    double a = 0.5, x1 = 0, y1 = 0;
    void reset() { x1 = y1 = 0; }
    double process (double x) { const double y = -a * x + x1 + a * y1; x1 = x; y1 = y; return y; }
};

class Widener
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const double coef[4] = { 0.62, 0.30, -0.28, -0.62 };      // staggered corners: a smooth, frequency-dependent phase turn
        for (int i = 0; i < 4; ++i) ap[i].a = coef[i];
        reset();
    }
    void reset() { hp1.reset(); hp2.reset(); air.reset(); for (auto& a : ap) a.reset(); }

    void update (const Params& p)
    {
        cur = p;
        bassOn = p.bassMonoHz > 21.0;
        if (bassOn) { hp1.setHighPass (fs, p.bassMonoHz, 0.5412); hp2.setHighPass (fs, p.bassMonoHz, 1.3066); }   // 4th-order Butterworth
        airOn = p.airDb > 0.05;
        if (airOn) air.setHighShelf (fs, 6000.0, p.airDb);
    }

    void processSample (float& l, float& r)
    {
        double m = 0.5 * ((double) l + (double) r), s = 0.5 * ((double) l - (double) r);
        double side = s;
        if (cur.spread > 0.0)
        {
            double d = s;
            for (auto& a : ap) d = a.process (d);
            const double k = cur.spread * 0.01;
            side = s * (1.0 - 0.5 * k) + d * (0.5 * k + 0.0);          // blend; level stays about the same (partly correlated)
        }
        if (bassOn) side = hp2.process (hp1.process (side));
        if (airOn) side = air.process (side);
        side *= cur.width * 0.01 * std::pow (10.0, cur.sideDb / 20.0);
        m *= std::pow (10.0, cur.midDb / 20.0);
        const double g = std::pow (10.0, cur.outDb / 20.0);
        l = (float) ((m + side) * g);
        r = (float) ((m - side) * g);
    }

private:
    double fs = 48000.0;
    Params cur;
    bool bassOn = false, airOn = false;
    Biquad hp1, hp2, air;
    AllPass1 ap[4];
};

// Running stereo correlation (-1 .. +1) for the meter.
struct Correlation
{
    double lr = 0, ll = 0, rr = 0, k = 0.9995;
    void reset() { lr = ll = rr = 0; }
    void push (float l, float r) { lr = k * lr + (1 - k) * l * r; ll = k * ll + (1 - k) * l * l; rr = k * rr + (1 - k) * r * r; }
    double value() const { const double d = std::sqrt (ll * rr); return d < 1e-9 ? 1.0 : std::max (-1.0, std::min (1.0, lr / d)); }
};
}
