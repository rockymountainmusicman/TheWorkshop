#pragma once
// Burnt Umber: a mid-forward overdrive, after the green pedal of the late 1970s. The diodes sit in the amplifier's feedback, so the clean
// signal always rides along underneath, and only what is above about 720 Hz gets the full gain. See docs/circuits.md.
#include "common/Circuit.h"

namespace umber
{
using namespace burntumberpedal;

class Circuit
{
public:
    void prepare (double r) { rate = r; T = 1.0 / r; input.set (18.0, r); couple.set (16.0, r); block.set (6.0, r); }
    void set (const Settings& s)                                                  // drive, tone, level, more bass
    {
        const double Rf = 51.0e3 + 500.0e3 * audioTaper (s[0]); Cg = s[3] > 0.5 ? 0.22e-6 : 0.047e-6;
        gf = 1.0 / Rf; leg.set (1.0 / (2 * pi * 4.7e3 * Cg), rate);
        // passive 1k / 0.22u, then the treble control: a 20k pot across the amplifier's inputs, its wiper through 220 ohms and 0.22u to ground
        const double t = std::clamp (s[1], 0.0, 1.0), Ra = 20.0e3 * t, Rb = 20.0e3 - Ra, R = 1.0e3, C = 0.22e-6;
        const double d0 = 20.0e3, d1 = C * (Ra * Rb + 220.0 * 20.0e3);
        tone.set ({ d0, d1 + C * R * Ra, 0.0 }, { d0, d1 + d0 * R * C + C * R * Rb, d1 * R * C }, rate);
        level = audioTaper (s[2]);
    }
    void reset() { input.reset(); couple.reset(); block.reset(); leg.reset(); tone.reset(); rail.reset(); v1 = v2 = 0.0; }
    double process (double x)
    {
        const double in = couple.process (input.process (x)), i = leg.process (in) / 4.7e3;      // the current the 4.7k leg asks for
        const double g = 1.5 * Cf / T;                                            // 51p by the BDF2 rule: steady however hard the diodes conduct
        const double v = diodes.solve (i + g * (4.0 * v1 - v2) / 3.0, g + gf); v2 = v1; v1 = v;
        return level * block.process (tone.process (rail.process (in + v)));
    }
private:
    static constexpr double Cf = 51.0e-12; static constexpr Diodes diodes { 2.52e-9, 1.752 * 0.02585 };
    double rate = 192000.0, T = 1.0 / 192000.0, Cg = 0.047e-6, gf = 1.0e-5, v1 = 0.0, v2 = 0.0, level = 0.1; HighPass input, couple, leg, block; Biquad tone; Rails rail { 4.2, 4.2, 0.3, 0.3 };
};
}
