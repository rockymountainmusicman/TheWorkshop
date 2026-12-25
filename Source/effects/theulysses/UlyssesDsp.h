#pragma once
// The Ulysses: a hard distortion, after the small black box of 1978. Huge gain from a slow amplifier, then diodes straight to ground, then
// one low-pass filter that turns backwards. The amplifier can only move 0.3 volts in a microsecond, which rounds off the fizz: that is
// solved here as part of the circuit. See docs/circuits.md.
#include "common/Circuit.h"

namespace ulysses
{
using namespace theulyssespedal;

class Circuit
{
public:
    void prepare (double r)
    {
        T = 1.0 / r; rate = r; input.set (14.5, r); couple.set (1.0 / (2 * pi * 11.0e3 * 4.7e-6), r); block.set (7.0, r);
        G4 = 1.5 * 100.0e-12 / T; G5 = 1.5 * 2.2e-6 / T; G6 = 1.5 * 4.7e-6 / T; g5 = 1.0 / (47.0 + 1.0 / G5); g6 = 1.0 / (560.0 + 1.0 / G6);
    }
    void set (const Settings& s)                                                  // distortion, filter, level, diodes
    {
        Yf = 1.0 / (10.0 + 100.0e3 * audioTaper (s[0])) + G4; beta = Yf / (Yf + g5 + g6);
        filter.set (1.0 / (2 * pi * (1.5e3 + 100.0e3 * audioTaper (s[1])) * 3.3e-9), rate);
        level = audioTaper (s[2]);
        const int k = std::clamp ((int) std::lround (s[3]), 0, 2); if (k != kind) { kind = k; clip.reset(); }
    }
    void reset() { input.reset(); couple.reset(); block.reset(); filter.reset(); clip.reset(); o1 = o2 = u1 = u2 = a1 = a2 = b1 = b2 = 0.0; }
    double process (double x)
    {
        // the capacitors' pasts (BDF2), the feedback node as a share of the output, then the amplifier: dV/dt = slew * tanh (difference / 2Vt)
        const double in = input.process (x), hu = (4.0 * u1 - u2) / 3.0, ha = (4.0 * a1 - a2) / 3.0, hb = (4.0 * b1 - b2) / 3.0;
        const double Y = Yf + g5 + g6, h = (g5 * ha + g6 * hb - G4 * hu) / Y, past = (4.0 * o1 - o2) / 3.0, reach = slew * T / 1.5;
        const double c = (in - h - beta * past) / Vd, k = beta * reach / Vd, m = std::abs (c);
        double e = std::max (m - k, m / (1.0 + k));                              // starts below the answer; Newton climbs to it
        for (int n = 0; n < 12; ++n) { const double t = std::tanh (e), step = (m - e - k * t) / (1.0 + k * (1.0 - t * t)); e += step; if (step < 1.0e-4) break; }
        const double out = std::clamp (past + std::copysign (reach * std::tanh (e), c), -3.9, 3.9), minus = beta * out + h;
        const double a = ha + g5 / G5 * (minus - ha), b = hb + g6 / G6 * (minus - hb);
        o2 = o1; o1 = out; u2 = u1; u1 = out - minus; a2 = a1; a1 = a; b2 = b1; b1 = b;

        static const Diodes types[3] { { 2.52e-9, 1.752 * 0.02585 }, { 200.0e-9, 1.3 * 0.02585 }, { 93.2e-12, 3.73 * 0.02585 } };    // silicon, germanium, LED
        const double v = clip.process (types[kind], couple.process (out) / 1.0e3, 1.0 / 1.0e3 + 1.0 / 100.0e3);
        return level * block.process (filter.process (v));
    }
private:
    static constexpr double slew = 0.3e6, Vd = 0.0517;                            // LM308 with 30 pF; a bipolar pair gives up at about 2Vt
    double T = 1.0 / 192000.0, rate = 192000.0, G4 = 0, G5 = 0, G6 = 0, g5 = 0, g6 = 0, Yf = 1, beta = 1, level = 0.1; int kind = 0;
    double o1 = 0, o2 = 0, u1 = 0, u2 = 0, a1 = 0, a2 = 0, b1 = 0, b2 = 0; HighPass input, couple, block; LowPass filter; ClipToGround clip;
};
}
