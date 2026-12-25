#pragma once
// The power tubes: two or four 6L6 pushing and pulling through one transformer into a 4 ohm pair of guitar speakers. JUCE-free.
//   Hive: grids fed through 0.1 uF from the inverter's plates, so a grid pushed past 0 V charges that capacitor and the amp gives a little.
//         The 100 W / 50 W switch lets go of two of the four tubes. Feedback: 4.7k from the speaker into 390 ohms, with Presence (2k and 1 uF) across it.
//   Meadow: a cathode follower holds each pair of grids, so they can be pushed past 0 V without giving way. Feedback: 2.7k into 270 ohms, no Presence.
// From the drawings: all of the above. Estimates: -47 V on the grids (about 45 mA in each tube at rest), the transformer, how far the supply sags, and the speakers, each marked below.
// What comes out is the voltage at the speaker jack. No cabinet is added.
#include "AmpCore.h"
#include <utility>

namespace bumblebee
{
class PowerPair
{
public:
    void prepare (double step, bool cathodeDriven, int pairsOfTubes, double presence)
    {
        dt = step; stiff = cathodeDriven; pairs = pairsOfTubes; bias = -47.0; y.fill (0.0); was = blockA = blockB = fbCap = 0.0; top = 440.0; buildSpeaker(); setPresence (presence);
        for (int i = 0; i < 3000; ++i) { double t; volts (0.0, 0.0); const double pull = finish (0.0, &t); y.fill (0.0); y[Core] = pull; was = 0.0; top += 0.05 * (source - feed * (t + rest) - top); }
        fbCap = 0.0;
    }
    void setPresence (double p) { presG = stiff ? 0.0 : 1.0 / (2000.0 * (1.0 - p) + 20.0 + half()); }
    // the speaker's volts for these two grid drives; nothing is remembered until finish(), which takes the currents found here
    double volts (double driveA, double driveB)
    {
        const double low = openCurrent(), h = 0.5 * turns, full = top - 2.0, ga = grid (driveA - blockA + bias, a.grid), gb = grid (driveB - blockB + bias, b.grid), sa = full - 470.0 * screen (ga, full - 9.0), sb = full - 470.0 * screen (gb, full - 9.0);
        double lo = -2.2 * top / turns, hi = -lo, v = std::clamp (was, lo, hi);
        for (int n = 0; n < 40; ++n)
        {
            const auto fa = tube (top - h * v, ga, sa), fb = tube (top + h * v, gb, sb); const double e = h * pairs * (fa.i - fb.i) - low - load * v; (e > 0.0 ? lo : hi) = v; a.i = pairs * fa.i; b.i = pairs * fb.i;
            double next = v + e / (h * h * pairs * (fa.dp + fb.dp) + load); if (next < lo || next > hi) next = 0.5 * (lo + hi);
            const double moved = std::abs (next - v); v = next; if (moved < 1.0e-5) break;                               // each round squares the error
        }
        return v;
    }
    // settle on these volts; returns the current the transformer's core holds at rest (only prepare() asks)
    double finish (double v, double* drawn = nullptr)
    {
        const double pull = a.i - b.i;
        if (! stiff) { blockA += dt * (pairs * a.grid - blockA / 220.0e3) / 0.1e-6; blockB += dt * (pairs * b.grid - blockB / 220.0e3) / 0.1e-6; }       // grid current charges the couplers
        if (drawn) *drawn = a.i + b.i;
        top += dt / 150.0e-6 * (std::max (0.0, source - top) / feed - a.i - b.i - rest);
        Row z {}; for (size_t i = 0; i < N; ++i) { z[i] = in[i] * (v + was); for (size_t j = 0; j < N; ++j) z[i] += move[i][j] * y[j]; } y = z; was = v;
        fbCap += 2.0 * half() * (feedback (v) - fbCap) * presG;
        return pull * 0.5 * turns;
    }
    double feedback (double v) const { return stiff ? v * 270.0 / 2970.0 : (v / 4700.0 + fbCap * presG) / (1.0 / 4700.0 + 1.0 / 390.0 + presG); }
    double last() const { return was; }
    double rail() const { return top; }
    double idlePerTube() const { return a.i / pairs; }
private:
    static constexpr double turns = 22.4, source = 462.0, feed = 38.0, rest = 0.020;             // estimates: 2000 ohms on the tubes' side for 4 ohms on the other, and the supply behind it
    static constexpr double coil = 6.5, choke = 0.6e-3, eddy = 16.0, motor = 13.0, mass = 0.030, spring = 0.030 * 596.9 * 596.9, drag = 2.8;    // estimate: an 8 ohm 12 inch guitar speaker, resting at 95 Hz in its box; two of them side by side
    enum { Coil, Cone, Place, Core, N };
    using Row = std::array<double, N>;
    struct Tube { double i = 0, grid = 0; };
    double half() const { return 0.5 * dt / 1.0e-6; }
    static thebumblebeeamp::Flow tube (double vp, double vg, double vs) { thebumblebeeamp::Device d; d.pentode = true; d.mu = 8.0; d.kg = 1465.24; d.kp = 49.2357; d.screen = vs; return d.plate (vp, vg); }
    static double screen (double vg, double vs) { const double u = std::max (0.0, vs / 8.0 + vg); return u * std::sqrt (u) / 14328.9; }
    double grid (double w, double& current) const                       // past 0 volts the grid conducts and leans on whatever drives it
    {
        if (w < -8.0) { current = 0.0; return w; } const double s = thebumblebeeamp::softplus (4.0 * w) / 4.0, behind = stiff ? 1500.0 + pairs * 700.0 : 5100.0 + pairs * 45.0e3; current = s / (behind + 1000.0); return w - s * behind / (behind + 1000.0);
    }
    double openCurrent() const                                           // what the speakers and transformer would draw at 0 volts
    {
        const std::array<std::pair<size_t, double>, 3> parts { { { Coil, 2.0 * leakI }, { Cone, -2.0 * leakU }, { Core, 1.0 } } }; double c = 0.0;
        for (auto [k, much] : parts) { double z = in[k] * was; for (size_t j = 0; j < N; ++j) z += move[k][j] * y[j]; c += much * z; } return c;
    }
    void buildSpeaker()                                                  // coil, cone and transformer core as four states, stepped by the trapezoid rule
    {
        std::array<Row, N> A {}; Row push {}; const double part = 1.0 / (1.0 + coil / eddy); leakV = part / eddy; leakI = 1.0 - part * coil / eddy; leakU = part * motor / eddy;
        A[Coil] = { -coil * part / choke, -motor * part / choke, 0, 0 }; push[Coil] = part / choke;
        A[Cone] = { motor * leakI / mass, (-drag - motor * leakU) / mass, -spring / mass, 0 }; push[Cone] = motor * leakV / mass; A[Place][Cone] = 1.0; push[Core] = 1.0 / 0.028;     // estimate: 28 mH seen from the speakers
        const double h = 0.5 * dt; std::array<std::array<double, 2 * N + 1>, N> m {};
        for (size_t i = 0; i < N; ++i) { for (size_t j = 0; j < N; ++j) { m[i][j] = (i == j) - h * A[i][j]; m[i][N + j] = (i == j) + h * A[i][j]; } m[i][2 * N] = h * push[i]; }
        for (size_t i = 0; i < N; ++i)
        {
            size_t p = i; for (size_t r = i; r < N; ++r) if (std::abs (m[r][i]) > std::abs (m[p][i])) p = r; std::swap (m[i], m[p]); const double q = 1.0 / m[i][i]; for (auto& x : m[i]) x *= q;
            for (size_t r = 0; r < N; ++r) if (r != i) { const double f = m[r][i]; for (size_t j = 0; j <= 2 * N; ++j) m[r][j] -= f * m[i][j]; }
        }
        for (size_t i = 0; i < N; ++i) { for (size_t j = 0; j < N; ++j) move[i][j] = m[i][N + j]; in[i] = m[i][2 * N]; }
        load = 2.0 * (leakV + leakI * in[Coil] - leakU * in[Cone]) + in[Core];
    }
    bool stiff = false; int pairs = 2; double dt = 1.0 / 192000, bias = -47, was = 0, blockA = 0, blockB = 0, top = 440, load = 0.4, leakV = 0, leakI = 1, leakU = 0, presG = 0, fbCap = 0;
    Tube a, b; Row y {}, in {}; std::array<Row, N> move {};
};
}
