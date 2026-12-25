#pragma once
// The Designer's Cut: a power stage, a speaker and a double baffle cabinet for the Flip Top, after the changes its designer went on to
// recommend: silicon in place of the rectifier tube, and a better, 4 ohm speaker. JUCE-free.
//   From the factory drawing: two 6L6GC tubes at 450 V with -50 V on their grids, 1k grid stoppers, a 1k screen dropper, 30 and 40 uF filters,
//   the 250 ohm resistor across the output, and the feedback from the speaker to the driver's grid (its 10k is in Peggy.h).
//   Published: a double baffle set 3/8 inch apart with eight oblong ports. Nobody seems to have published its volume or tuning.
//   Estimates: everything marked "estimate" below. No real cabinet was measured.
#include "AmpCore.h"
#include <utility>

namespace peggy
{
class DesignersCut
{
public:
    void prepare (double step)
    {
        dt = step; y.fill (0.0); was = 0.0; blockA = blockB = 0.0; top = 470.0; screen = 460.0;
        for (int i = 0; i < 400; ++i) { const auto a = tube (top, bias), b = tube (top, bias); const double s = 2 * second (bias); top += 0.2 * (source - feed * (a.i + b.i + s + preamp) - top); screen += 0.2 * (top - 1000.0 * (s + preamp) - screen); }
        buildSpeaker(); low1.lowpass (3200, 0.9, 1 / dt); bump.peak (1600, 1.2, 3.0, 1 / dt);
    }
    // the speaker's volts for these two grid drives; nothing is remembered until finish()
    double volts (double driveA, double driveB)
    {
        double none; const double ga = grid (driveA - blockA, none), gb = grid (driveB - blockB, none), half = 0.5 * turns; const double rest = openCurrent();
        double lo = -2.0 * top / turns, hi = -lo, v = std::clamp (was, lo, hi);
        const peggyamp::Beam upper (ga, screen), lower (gb, screen);
        for (int n = 0; n < 40; ++n)
        {
            const auto a = upper.plate (top - v * half), b = lower.plate (top + v * half); const double e = half * (a.i - b.i) - rest - load * v; (e > 0.0 ? lo : hi) = v;
            double next = v + e / (half * half * (a.dp + b.dp) + load); if (next < lo || next > hi) next = 0.5 * (lo + hi);
            const double moved = std::abs (next - v); v = next; if (moved < 1.0e-6) break;
        }
        return v;
    }
    // settle on these volts and return the sound pressure
    double finish (double driveA, double driveB, double v)
    {
        double ia, ib; const double ga = grid (driveA - blockA, ia), gb = grid (driveB - blockB, ib), half = 0.5 * turns;
        blockA += dt * (ia - blockA / 270.0e3) / 0.022e-6; blockB += dt * (ib - blockB / 270.0e3) / 0.022e-6;        // grid current charges the couplers
        const double plates = tube (top - v * half, ga).i + tube (top + v * half, gb).i, s = second (ga) + second (gb), down = (top - screen) / 1000.0;
        top += dt / 30.0e-6 * (std::max (0.0, source - top) / feed - plates - down); screen += dt / 40.0e-6 * (down - s - preamp);
        std::array<double, N> z {}; for (size_t i = 0; i < N; ++i) { z[i] = in[i] * (v + was); for (size_t j = 0; j < N; ++j) z[i] += move[i][j] * y[j]; }
        const double air = (area * (z[Cone] - y[Cone]) - (z[Port] - y[Port])) / dt; y = z; was = v;                  // what the cone and the ports push together
        return bump.run (low1.run (air));
    }
    double last() const { return was; }
    double rail() const { return top; }
    static constexpr double share = 0.05, calm = 2.2e-9;      // estimates: how much of the output the feedback winding returns (the drawing does not say), and what calms the loop above the audible range
    static constexpr double bias = -50.0;
private:
    static constexpr double turns = 28.7, source = 472.0, feed = 120.0, preamp = 0.003;      // estimates: a 6600 ohm transformer, and the supply behind silicon
    static constexpr double area = 0.0855, coil = 3.2, choke = 0.5e-3, eddy = 12.0, motor = 12.0, mass = 0.060, spring = 1.0 / 2.08e-4, drag = 3.4;    // estimate: a good 4 ohm 15 inch speaker, resting at 45 Hz
    static constexpr double box = 0.065 / 142.0e3, tuned = 60.0;                              // estimate: 65 litres, ported to 60 Hz
    enum { Coil, Cone, Place, Box, Port, Core, N };
    using Row = std::array<double, N>;
    static peggyamp::Flow tube (double vp, double vg, double vs) { peggyamp::Device d; d.pentode = true; d.mu = 8.0; d.kg = 1465.24; d.kp = 49.2357; d.screen = vs; return d.plate (vp, vg); }
    peggyamp::Flow tube (double vp, double vg) const { return tube (vp, vg, screen); }
    double second (double vg) const { const double u = std::max (0.0, screen / 8.0 + vg); return u * std::sqrt (u) / 14328.9; }
    static double grid (double drive, double& current)                                        // past 0 volts the grid conducts and leans on the driver
    {
        const double w = drive + bias; if (w < -8.0) { current = 0.0; return w; } const double s = peggyamp::softplus (4.0 * w) / 4.0; current = s / 42.0e3; return w - s * 41.0 / 42.0;
    }
    double openCurrent() const                                                                // what the speaker and transformer would draw at 0 volts
    {
        const std::array<std::pair<size_t, double>, 3> parts { { { Coil, leakI }, { Cone, -leakU }, { Core, 1.0 } } }; double c = 0.0;
        for (auto [k, much] : parts) { double z = in[k] * was; for (size_t j = 0; j < N; ++j) z += move[k][j] * y[j]; c += much * z; } return c;
    }
    void buildSpeaker()                                                                       // speaker, box and ports as six states, stepped by the trapezoid rule
    {
        const double w = 2 * peggyamp::pi * tuned, port = 1.0 / (w * w * box), leak = 7.0 / (w * box); std::array<Row, N> A {}; Row b {};
        const double part = 1.0 / (1.0 + coil / eddy);      // the pole piece's eddy currents bypass part of the coil's inductance
        leakV = part / eddy; leakI = 1.0 - part * coil / eddy; leakU = part * motor / eddy;
        A[Coil] = { -coil * part / choke, -motor * part / choke, 0, 0, 0, 0 }; b[Coil] = part / choke;
        A[Cone] = { motor * leakI / mass, (-drag - motor * leakU) / mass, -spring / mass, -area / mass, 0, 0 }; b[Cone] = motor * leakV / mass; A[Place][Cone] = 1.0;
        A[Box] = { 0, area / box, 0, -1.0 / (leak * box), -1.0 / box, 0 }; A[Port][Box] = 1.0 / port; A[Port][Port] = -w / 60.0; b[Core] = 1.0 / 0.030; A[Core][Core] = -1.0;
        const double h = 0.5 * dt; std::array<std::array<double, 2 * N + 1>, N> m {};
        for (size_t i = 0; i < N; ++i) { for (size_t j = 0; j < N; ++j) { m[i][j] = (i == j) - h * A[i][j]; m[i][N + j] = (i == j) + h * A[i][j]; } m[i][2 * N] = h * b[i]; }
        for (size_t i = 0; i < N; ++i)
        {
            size_t p = i; for (size_t r = i; r < N; ++r) if (std::abs (m[r][i]) > std::abs (m[p][i])) p = r; std::swap (m[i], m[p]); const double q = 1.0 / m[i][i]; for (auto& x : m[i]) x *= q;
            for (size_t r = 0; r < N; ++r) if (r != i) { const double f = m[r][i]; for (size_t j = 0; j <= 2 * N; ++j) m[r][j] -= f * m[i][j]; }
        }
        for (size_t i = 0; i < N; ++i) { for (size_t j = 0; j < N; ++j) move[i][j] = m[i][N + j]; in[i] = m[i][2 * N]; }
        load = 1.0 / 250.0 + leakV + leakI * in[Coil] - leakU * in[Cone] + in[Core];
    }
    struct Bell                                                                               // the cone stops moving as one piece up here (estimate)
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
        void set (double A0, double A1, double A2, double B0, double B1, double B2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; s1 = s2 = 0; }
        void lowpass (double f, double q, double sr) { const double w = 2 * peggyamp::pi * f / sr, c = std::cos (w), a = std::sin (w) / (2 * q); set (1 + a, -2 * c, 1 - a, (1 - c) / 2, 1 - c, (1 - c) / 2); }
        void peak (double f, double q, double dB, double sr) { const double w = 2 * peggyamp::pi * f / sr, c = std::cos (w), a = std::sin (w) / (2 * q), g = std::pow (10.0, dB / 40); set (1 + a / g, -2 * c, 1 - a / g, 1 + a * g, -2 * c, 1 - a * g); }
        double run (double x) { const double o = b0 * x + s1; s1 = b1 * x - a1 * o + s2; s2 = b2 * x - a2 * o; return o; }
    } low1, bump;
    double dt = 1.0 / 192000, was = 0, blockA = 0, blockB = 0, top = 450, screen = 445, load = 0.3, leakV = 0, leakI = 1, leakU = 0; Row y {}, in {}; std::array<Row, N> move {};
};
}
