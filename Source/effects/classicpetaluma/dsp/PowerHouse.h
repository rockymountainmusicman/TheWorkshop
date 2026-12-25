#pragma once
// The Depot's power tubes and their switch, into a guitar speaker's impedance (no cabinet: what comes out is the voltage at the jack). JUCE-free.
//   50 W: two 6L6 tubes push and pull, with -44 V on their grids.
//   5 W: one of the two plays alone in Class A. Its own 360 ohm cathode resistor sets its bias, 1.6k sits in series with its plate, a 0.02 uF capacitor
//        runs from plate to cathode, 120 V is taken off its screen, and the other tube only idles to balance the transformer.
//   Feedback: from the 8 ohm tap through 56k, side by side with 0.005 uF and 33k (22k more on Clean and Blues), into 1.5k at the inverter's second grid.
//   All of that is from the factory drawing. Estimates: the transformer, how far the supply sags, and the speaker, each marked below.
#include "AmpCore.h"
#include <utility>

namespace petaluma
{
class PowerHouse
{
public:
    void prepare (double step, bool classA, double feedbackSeries)
    {
        dt = step; single = classA; y.fill (0.0); was = 0.0; blockA = blockB = 0.0; top = 433.0; fbSeries = feedbackSeries; fbCap = 0.0; buildSpeaker(); snub = 0.0; snubV = 280.0; gs = 0.0;
        for (int i = 0; i < 3000; ++i) { double t; volts (0.0, 0.0); const double pull = finish (0.0, &t); y.fill (0.0); y[Core] = pull; was = 0.0; snub = 0.0; top += 0.05 * (source - feed * (t + rest) - top); }
        gs = 2.0 * 0.02e-6 / dt; snub = gs * snubV; fbCap = 0.0;
    }
    // the speaker's volts for these two grid drives; nothing is remembered until finish(), which takes the currents found here. Tube A is the one that plays alone.
    double volts (double driveA, double driveB)
    {
        const double low = openCurrent(), half = 0.5 * turns; if (single) return alone (driveA, low);
        const double full = screenVolts(), ga = grid (driveA - blockA + bias, a.grid), gb = grid (driveB - blockB + bias, b.grid), sa = full - 470.0 * screen (ga, 424.0), sb = full - 470.0 * screen (gb, 424.0);
        double lo = -2.2 * top / turns, hi = -lo, v = std::clamp (was, lo, hi);
        const classicpetalumaamp::Beam upper (ga, sa), lower (gb, sb);
        for (int n = 0; n < 40; ++n)
        {
            const auto fa = upper.plate (top - half * v), fb = lower.plate (top + half * v); const double e = half * (fa.i - fb.i) - low - load * v; (e > 0.0 ? lo : hi) = v; a.i = fa.i; b.i = fb.i;
            double next = v + e / (half * half * (fa.dp + fb.dp) + load); if (next < lo || next > hi) next = 0.5 * (lo + hi);
            const double moved = std::abs (next - v); v = next; if (moved < 1.0e-5) break;                               // each round squares the error
        }
        return v;
    }
    // settle on these volts; returns the current the transformer's core holds at rest (only prepare() asks)
    double finish (double v, double* drawn = nullptr)
    {
        const double pull = a.i - b.i;
        blockA += dt * (a.grid - blockA / 330.0e3) / 0.047e-6; blockB += dt * (b.grid - blockB / 330.0e3) / 0.047e-6;       // grid current charges the couplers
        if (single) { snubV = a.across; snub = 2.0 * gs * a.across - snub; }
        if (drawn) *drawn = a.i + b.i;
        top += dt / 110.0e-6 * (std::max (0.0, source - top) / feed - a.i - b.i - rest);
        Row z {}; for (size_t i = 0; i < N; ++i) { z[i] = in[i] * (v + was); for (size_t j = 0; j < N; ++j) z[i] += move[i][j] * y[j]; } y = z; was = v;
        const double f = feedback (v), r = 0.5 * dt / 0.005e-6, ic = (v - f - fbCap) / (fbSeries + r); fbCap += 2.0 * r * ic;
        return pull * 0.5 * turns;
    }
    double feedback (double v) const { const double g1 = 1.0 / 56.0e3, g2 = 1.0 / (fbSeries + 0.5 * dt / 0.005e-6); return (v * (g1 + g2) - fbCap * g2) / (1.0 / 1500.0 + g1 + g2); }
    double last() const { return was; }
    double rail() const { return top; }
    struct Idle { double plate, screen, cathode; }; Idle idle() const { const double k = single ? 360.0 * kept : 0.0; return { top - (single ? 1600.0 * a.i : 0.0), screenVolts(), k }; }
    static constexpr double bias = -44.0;
private:
    static constexpr double turns = 26.5, source = 447.0, feed = 90.0, rest = 0.012;             // estimates: a 5600 ohm transformer, and the supply behind it
    static constexpr double coil = 6.5, choke = 0.6e-3, eddy = 16.0, motor = 13.0, mass = 0.030, stiff = 0.030 * 596.9 * 596.9, drag = 2.8;    // estimate: an 8 ohm 12 inch guitar speaker, resting at 95 Hz in its box
    enum { Coil, Cone, Place, Core, N };
    using Row = std::array<double, N>;
    struct Tube { double i = 0, grid = 0, across = 0; };
    double screenVolts() const { return top - 2.0 - (single ? 120.0 : 0.0); }
    static classicpetalumaamp::Flow tube (double vp, double vg, double vs) { classicpetalumaamp::Device d; d.pentode = true; d.mu = 8.0; d.kg = 1465.24; d.kp = 49.2357; d.screen = vs; return d.plate (vp, vg); }
    static double screen (double vg, double vs) { const double u = std::max (0.0, vs / 8.0 + vg); return u * std::sqrt (u) / 14328.9; }
    static double grid (double w, double& current)                       // past 0 volts the grid conducts and leans on the driver
    {
        if (w < -8.0) { current = 0.0; return w; } const double s = classicpetalumaamp::softplus (4.0 * w) / 4.0; current = s / 42.0e3; return w - s * 41.0 / 42.0;
    }
    // One tube: its current also lifts its own cathode and drops its own plate. x is everything that flows through the 360 ohms.
    double alone (double drive, double low)
    {
        const double half = 0.5 * turns, g0 = drive - blockA, full = screenVolts(); double x = kept, lo = 0.0, hi = 0.6, v = was;
        for (int n = 0; n < 50; ++n)
        {
            const auto idler = tube (top + half * v, bias, top - 2.0); const double held = half * idler.dp, all = load + half * held, k = 360.0 * x, g = grid (g0 - k, a.grid), is = screen (g, full - k), ia = x - is; { const double w = (half * (ia - idler.i + held * v) - low) / all; b.i = idler.i + held * (w - v); v = w; }
            const double across = top - half * v - 1600.0 * ia - k, e = across > 0.0 ? 0.0 : 1.0; const auto f = tube (across, g, full - k); a.i = ia; a.across = across;
            const double miss = f.i + is + gs * across - snub - x, falls = half * half / all + 1960.0; (miss > 0.0 ? lo : hi) = x;
            double next = x + miss / ((f.dp + gs) * falls + 1.0 + 360.0 * f.dg + e * 1.0e-3); if (next < lo || next > hi) next = 0.5 * (lo + hi);
            const double moved = next - x; x = next; if (std::abs (moved) < 1.0e-6) { const double dv = half * moved / all; v += dv; a.i += moved; b.i += held * dv; a.across -= falls * moved; break; }
        }
        kept = x; return v;
    }
    double openCurrent() const                                           // what the speaker and transformer would draw at 0 volts
    {
        const std::array<std::pair<size_t, double>, 3> parts { { { Coil, leakI }, { Cone, -leakU }, { Core, 1.0 } } }; double c = 0.0;
        for (auto [k, much] : parts) { double z = in[k] * was; for (size_t j = 0; j < N; ++j) z += move[k][j] * y[j]; c += much * z; } return c;
    }
    void buildSpeaker()                                                  // coil, cone and transformer core as four states, stepped by the trapezoid rule
    {
        std::array<Row, N> A {}; Row push {}; const double part = 1.0 / (1.0 + coil / eddy); leakV = part / eddy; leakI = 1.0 - part * coil / eddy; leakU = part * motor / eddy;
        A[Coil] = { -coil * part / choke, -motor * part / choke, 0, 0 }; push[Coil] = part / choke;
        A[Cone] = { motor * leakI / mass, (-drag - motor * leakU) / mass, -stiff / mass, 0 }; push[Cone] = motor * leakV / mass; A[Place][Cone] = 1.0; push[Core] = 1.0 / 0.040;     // estimate: 40 mH seen from the speaker
        const double h = 0.5 * dt; std::array<std::array<double, 2 * N + 1>, N> m {};
        for (size_t i = 0; i < N; ++i) { for (size_t j = 0; j < N; ++j) { m[i][j] = (i == j) - h * A[i][j]; m[i][N + j] = (i == j) + h * A[i][j]; } m[i][2 * N] = h * push[i]; }
        for (size_t i = 0; i < N; ++i)
        {
            size_t p = i; for (size_t r = i; r < N; ++r) if (std::abs (m[r][i]) > std::abs (m[p][i])) p = r; std::swap (m[i], m[p]); const double q = 1.0 / m[i][i]; for (auto& x : m[i]) x *= q;
            for (size_t r = 0; r < N; ++r) if (r != i) { const double f = m[r][i]; for (size_t j = 0; j <= 2 * N; ++j) m[r][j] -= f * m[i][j]; }
        }
        for (size_t i = 0; i < N; ++i) { for (size_t j = 0; j < N; ++j) move[i][j] = m[i][N + j]; in[i] = m[i][2 * N]; }
        load = leakV + leakI * in[Coil] - leakU * in[Cone] + in[Core];
    }
    bool single = false; double dt = 1.0 / 192000, was = 0, blockA = 0, blockB = 0, top = 433, load = 0.2, leakV = 0, leakI = 1, leakU = 0, fbSeries = 33.0e3, fbCap = 0, snub = 0, snubV = 0, gs = 0;
    double kept = 0.06; Tube a, b; Row y {}, in {}; std::array<Row, N> move {};
};
}
