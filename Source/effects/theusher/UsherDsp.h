#pragma once
// The Usher: a two-stage "blues" overdrive, after a well known 1995 pedal. No clipping diodes do the work here: two discrete amplifiers
// run out of their 9 volts, one after the other, with a fixed Fender-style tone stack between them. See docs/circuits.md.
#include "common/Circuit.h"

namespace usher
{
using namespace theusherpedal;

class Circuit
{
public:
    void prepare (double r)
    {
        rate = r; input.set (1.0 / (2 * pi * 198.0e3 * 100.0e-9), r); block.set (6.0, r);
        stack.clear();                                                            // treble at 0, middle at 6, bass at 10
        stack.capacitor (1, 2, 220.0e-12, r); stack.resistor (2, 3, 330.0e3);     // C9, R16
        stack.resistor (1, 4, 100.0e3); stack.capacitor (4, 3, 100.0e-9, r);      // R14, C12
        stack.capacitor (4, 5, 47.0e-9, r); stack.resistor (3, 5, 1.0e6);         // C11, R18
        stack.resistor (5, 0, 15.0e3);                                            // R17
        stack.capacitor (3, 6, 2.2e-9, r); stack.resistor (6, 0, 1.0e6);          // C2 and R3, into the second stage
        stack.finish();
        // a synthesised 32 H coil against 56 n: 6 dB up at 120 Hz
        const double w = 2 * pi * 120.0, q = 1.1, up = 2.0; bump.set ({ 1.0, up / (q * w), 1.0 / (w * w) }, { 1.0, 1.0 / (q * w), 1.0 / (w * w) }, r);
    }
    void set (const Settings& s)                                                  // drive, tone, level, fat
    {
        const double pot = 250.0e3 * audioTaper (s[0]);
        amp (one, 22.0e3 + pot, 47.0e-12, 1.5e3, 150.0e-9, 230.0);
        amp (two, 33.0e3 + pot, 100.0e-12, 2.2e3, 1.0e-6, 250.0);
        const bool fat = s[3] > 0.5; const double c1 = 5.6e-9, c2 = fat ? 10.3e-9 : 5.6e-9;
        cut.set ({ 1.0, 5.6e3 * c1, 0.0 }, { 1.0, 5.6e3 * (c1 + c2), 0.0 }, rate); // R15, C10, C13
        const double t = 10.0e3 * (fat ? 25.0e-9 : 18.0e-9), x = 0.2 + 0.6 * std::clamp (s[1], 0.0, 1.0);
        tone.set ({ 1.0, t * x, 0.0 }, { 1.0, t * (1.0 - x), 0.0 }, rate);        // flat at noon
        level = audioTaper (s[2]);
    }
    void reset() { for (auto* f : { &one, &two, &cut, &tone, &bump }) f->reset(); stack.reset(); input.reset(); block.reset(); railOne.reset(); railTwo.reset(); railOut.reset(); }
    double process (double x)
    {
        double v = railOne.process (one.process (input.process (x)));
        v = railTwo.process (two.process (stack.process (v, 6)));
        v = tone.process (cut.process (pad * block.process (v)));
        return level * railOut.process (bump.process (v));
    }
private:
    // a non-inverting amplifier with real, finite gain A:  ideal gain N/D, so N / (D + N / A)
    void amp (Biquad& f, double Rf, double Cf, double Rg, double Cg, double A)
    {
        const double p = Rf * Cf, q = Rg * Cg; const std::array<double, 3> N { 1.0, p + q + Rf * Cg, p * q }, D { 1.0, p + q, p * q };
        f.set (N, { D[0] + N[0] / A, D[1] + N[1] / A, D[2] + N[2] / A }, rate);
    }
    static constexpr double pad = 0.42;                                           // what the passive networks lose: brings the total to the bench figure
    Rails railOne { 4.2, 3.7, 0.5, 1.8 }, railTwo { 4.2, 3.7, 0.5, 1.8 }, railOut { 4.0, 4.0, 0.3, 0.3 };
    double rate = 192000.0, level = 0.1; HighPass input, block; Biquad one, two, cut, tone, bump; Network<7, 4> stack;
};
}
