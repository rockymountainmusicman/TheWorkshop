#pragma once
// Classic Inglewood: three California preamps from 1957 to 1959 with true pitch vibrato, solved from their circuits. JUCE-free.
//   Inglewood '57  a small combo: Volume and Tone, one vibrato stage
//   Torrance '59   a big combo: Treble and Bass, two vibrato stages in a row
//   Lubbock '58    the two-speaker stereo combo: Treble and Bass, two vibrato stages on each side, which can swing opposite ways
// The vibrato is not tremolo and not a delay line. A tube splits the signal into two mirror images; a capacitor and a pair of varistors (resistors
// that change with voltage) join them again. A slow oscillator swings the varistors, so the notes keep sliding earlier and later: that is pitch.
// The output is what the power tubes would get, without the feedback from the speaker. Channel 1 is modelled, with channel 2 turned down.
// Part values: the factory drawings. Varistor curve: four points published by T. Robbins for the original part.
#include "AmpCore.h"
#include <vector>

namespace inglewood
{
using classicinglewoodamp::KickOff; using classicinglewoodamp::KickBoost; using classicinglewoodamp::KickPush;
enum Model { Inglewood57, Torrance59, Lubbock58, Models };
struct Knobs { double volume = 0.5, treble = 0.5, bass = 0.5, speed = 0.5, depth = 0.7; bool mellow = false, vibrato = true, stereo = true; };
struct Params { int model = Lubbock58; Knobs knobs; int kick = KickOff; double kickDb = 10.0, input = 1.0; };

// silicon carbide varistor: 0.01 mA at 32 V, 0.05 at 55, 0.1 at 65, 1 at 105; this curve is within 12 % of all four
struct Varistor
{
    static constexpr double b = 15.9, a = 2.97e-6;
    static double amps (double v, double& slope) { const double e = std::exp (std::clamp (v / b, -14.0, 14.0)), f = 1.0 / e; slope = 0.5 * a / b * (e + f); return 0.5 * a * (e - f); }
};

//==============================================================================
// The slow half of the amp: the oscillator, its filter, and the tubes that swing the varistors. Two thousand steps a second are plenty.
class Sway
{
public:
    double e1 = 0.0, e2 = 0.0, r1 = 47.0e3, r2 = 47.0e3;                      // what the two varistor ends hang from: volts, and ohms behind them
    void prepare (double step, int m, const Knobs& k, double rail, bool otherSide)
    {
        dt = step; model = m; B = rail; other = otherSide; v.fill (0.0); held.fill (0.0); knobs = k; build(); v[plate] = 0.6 * B; v[kath] = 0.6; idle = true; for (int i = 0; i < 120; ++i) newton();
        for (size_t c = 0; c < caps.size(); ++c) held[c] = volt (caps[c]);
        idle = false; v[grid] += 0.1; held[0] += 1.0;                          // give it a nudge and let it get going
        for (int i = 0, n = (int) (4.0 / dt); i < n; ++i) run();
    }
    void set (const Knobs& k) { knobs = k; build(); }
    void takeSide (bool otherSide) { other = otherSide; }
    void run() { newton(); for (size_t c = 0; c < caps.size(); ++c) { const double x = volt (caps[c]); held[c] = x + 0.5 * dt / caps[c].x * flow[c]; } ends(); }
    double at (int n) const { return v[(size_t) n]; }
    enum Node { ground, plate, grid, kath, na, nb, top, wiper, foot, f1, f2, mg, mp, mn, mk, sg, sp, sk, Nodes };
private:
    struct Part { int a, b; double x; };
    double volt (const Part& p) const { return v[(size_t) p.a] - v[(size_t) p.b]; }
    void res (int a, int b, double r) { const double y = 1.0 / r; if (a) G[(size_t) a][(size_t) a] += y; if (b) G[(size_t) b][(size_t) b] += y; if (a && b) { G[(size_t) a][(size_t) b] -= y; G[(size_t) b][(size_t) a] -= y; } }
    void sup (int a, double r) { res (a, 0, r); I[(size_t) a] += B / r; }
    void cap (int a, int b, double f) { caps.push_back ({ a, b, f }); }
    void build()
    {
        for (auto& r : G) r.fill (0.0);
        I.fill (0.0); caps.clear();
        const bool small = model == Inglewood57, stereo = model == Lubbock58; const double slow = 1.0 - knobs.speed;
        sup (plate, 270.0e3); cap (plate, na, 0.022e-6); if (small) res (na, 0, 270.0e3 + 1.0 / (1.0 / 1.0e6 + 1.0 / (1.0e6 * slow * slow + 1.0))); else res (na, 0, 220.0e3 + 500.0e3 * slow * slow);
        cap (na, nb, 0.01e-6); res (nb, 0, 820.0e3); cap (nb, grid, 0.01e-6); res (grid, 0, 3.3e6); res (kath, 0, 1.0e3); if (model == Torrance59) cap (kath, 0, 0.01e-6);
        const double d = std::clamp (knobs.depth, 0.0, 1.0); cap (plate, top, stereo ? 0.068e-6 : 0.1e-6); res (top, wiper, 1.0e6 * (1.0 - d) + 20.0); res (wiper, 0, 1.0e6 * d + 20.0); if (model == Torrance59) cap (wiper, 0, 0.01e-6);
        res (wiper, foot, 47.0e3); if (! knobs.vibrato) res (foot, 0, 100.0); res (foot, f1, 330.0e3); cap (f1, 0, 0.0047e-6); res (f1, f2, 330.0e3); cap (f2, 0, 0.0047e-6);
        if (stereo)
        {
            cap (f2, mg, 0.047e-6); sup (mg, 10.0e6); res (mg, 0, 3.3e6); res (mp, mn, 2.7e3); sup (mn, 22.0e3); cap (mn, 0, 0.25e-6); res (mk, 0, 22.0e3); cap (mk, 0, 0.25e-6);
            cap (knobs.stereo ? mp : mk, sg, 0.047e-6); sup (sg, 10.0e6); res (sg, 0, 3.3e6); sup (sp, 22.0e3); cap (sp, 0, 0.25e-6); res (sk, 0, 22.0e3); cap (sk, 0, 0.25e-6); r1 = r2 = 47.0e3;
        }
        else                                                                   // here mn is the join between the grid's coupling capacitor and resistor, and sg the foot of the bias resistor
        {
            const double bias = small ? 3.9e3 : 2.7e3; cap (f2, mn, 0.047e-6); res (mn, mg, 2.2e6); res (mg, sg, 2.2e6); cap (mg, mp, 0.0022e-6); sup (mp, 47.0e3); res (mk, sg, bias); res (sg, 0, 43.0e3); res (sp, 0, 1.0); res (sk, 0, 1.0); r1 = 47.0e3; r2 = 43.0e3 + bias;
        }
        flow.assign (caps.size(), 0.0);
    }
    void tube (const classicinglewoodamp::Device& d, int p, int g, int k, double times)
    {
        const auto P = (size_t) p, Q = (size_t) g, K = (size_t) k; const auto f = d.plate (v[P] - v[K], v[Q] - v[K]); const auto c = d.grid (v[Q] - v[K]);
        const double i = times * (f.i - f.dp * (v[P] - v[K]) - f.dg * (v[Q] - v[K])), j = c.i - c.dg * (v[Q] - v[K]), dp = times * f.dp, dg = times * f.dg;
        A[P][P] += dp; A[P][Q] += dg; A[P][K] -= dp + dg; A[K][P] -= dp; A[K][Q] -= dg; A[K][K] += dp + dg; y[P] -= i; y[K] += i; A[Q][Q] += c.dg; A[Q][K] -= c.dg; A[K][Q] -= c.dg; A[K][K] += c.dg; y[Q] -= j; y[K] += j;
    }
    void loop (int a, int b, double r, double loops, double& i)                // the two varistors in series, and the resistors that feed them
    {
        const double V = v[(size_t) a] - v[(size_t) b]; double u = 0.5 * V, s = 1.0;      // u is what one varistor gets; coming from above, this always lands
        for (int n = 0; n < 20; ++n) { i = Varistor::amps (u, s); const double step = (r * i + 2.0 * u - V) / (r * s + 2.0); u -= step; if (std::abs (step) < 1.0e-6) break; } i = Varistor::amps (u, s); s = 1.0 / s;
        const double g = loops / (r + 2.0 * s), j = loops * i - g * V; const auto P = (size_t) a, K = (size_t) b; A[P][P] += g; A[K][K] += g; A[P][K] -= g; A[K][P] -= g; y[P] -= j; y[K] += j;
    }
    void newton()
    {
        const auto osc = classicinglewoodamp::tube12AX7(); auto mod = model == Lubbock58 ? classicinglewoodamp::triode (16.5, 700.0, 80.0, 300.0, 2.6e-12, 3.2e-12) : model == Inglewood57 ? classicinglewoodamp::tube12AU7() : classicinglewoodamp::tube6CG7();
        for (int round = 0; round < (idle ? 3 : 14); ++round)
        {
            A = G; y = I; for (size_t n = 1; n < Nodes; ++n) A[n][n] += 1.0e-11;
            if (! idle) for (size_t c = 0; c < caps.size(); ++c) { const double g = caps[c].x / (0.5 * dt); const auto a = (size_t) caps[c].a, b = (size_t) caps[c].b; if (a) { A[a][a] += g; y[a] += g * held[c]; } if (b) { A[b][b] += g; y[b] -= g * held[c]; } if (a && b) { A[a][b] -= g; A[b][a] -= g; } }
            tube (osc, plate, grid, kath, model == Inglewood57 ? 2.0 : 1.0); tube (mod, mp, mg, mk, 1.0);
            if (model == Lubbock58) { tube (mod, sp, sg, sk, 1.0); loop (mn, mk, 94.0e3, 2.0, i1); loop (sp, sk, 94.0e3, 2.0, i2); } else loop (mp, mk, 0.0, 1.0, i1);
            for (size_t p = 1; p < Nodes; ++p) { const double d = 1.0 / A[p][p]; for (size_t r = p + 1; r < Nodes; ++r) { const double f = A[r][p] * d; if (std::abs (f) > 0.0) { for (size_t c = p; c < Nodes; ++c) A[r][c] -= f * A[p][c]; y[r] -= f * y[p]; } } }
            std::array<double, Nodes> x {}; for (size_t p = Nodes - 1; p > 0; --p) { double s = y[p]; for (size_t c = p + 1; c < Nodes; ++c) s -= A[p][c] * x[c]; x[p] = s / A[p][p]; }
            double most = 0.0; for (size_t n = 1; n < Nodes; ++n) { const double d = std::clamp (x[n] - v[n], -15.0, 15.0); v[n] += d; most = std::max (most, std::abs (d)); } if (most < 1.0e-3) break;
        }
        if (! idle) for (size_t c = 0; c < caps.size(); ++c) flow[c] = (volt (caps[c]) - held[c]) * caps[c].x / (0.5 * dt);
    }
    void ends()
    {
        if (model == Lubbock58) { e1 = other ? v[sp] : v[mn]; e2 = other ? v[sk] : v[mk]; return; }
        const double i = (B - v[mp]) / r1 - i1; e1 = B - r1 * i; e2 = r2 * i;       // the tube alone, before the varistors pull on it
    }
    using Mat = std::array<std::array<double, Nodes>, Nodes>; Mat G {}, A {}; std::array<double, Nodes> I {}, y {}, v {}; std::array<double, 24> held {}; std::vector<Part> caps; std::vector<double> flow;
    int model = 0; double dt = 1.0e-4, B = 290.0, i1 = 5.0e-5, i2 = 5.0e-5; bool other = false, idle = false; Knobs knobs;
};

//==============================================================================
// One vibrato stage: a tube with a resistor above and below, a capacitor from the top, two varistors from the bottom, and the point where they meet.
struct Bridge
{
    classicinglewoodamp::Device dev = classicinglewoodamp::tube6CG7(); double B = 290, Rp = 18.0e3, Rk = 82.0e3, C1 = 0.1e-6, C = 820.0e-12, R1 = 47.0e3, R2 = 47.0e3, copies = 1.0;
    double K = 100, P = 250, Q1 = 200, Q2 = 80, X = 140, g = 0.0, ig = 0.0;
    void step (double dt) { d1 = dt > 0 ? 2.0 * C1 / dt : 0.0; dx = dt > 0 ? 2.0 * C / dt : 0.0; }
    void startRunning() { h1 = d1 * (K - Q1); h2 = d1 * (K - Q2); hx = dx * (P - X); moved.fill (0.0); }
    double run (double open, double ohms, double E1, double E2)
    {
        const std::array<double, 5> was { K, P, Q1, Q2, X }; if (d1 > 0.0) { K += moved[0]; P += moved[1]; Q1 += moved[2]; Q2 += moved[3]; X += moved[4]; }    // start from where it was heading
        const double y1 = 1.0 / R1, y2 = 1.0 / R2, yk = 1.0 / Rk, yp = 1.0 / Rp;
        for (int n = 0; n < 40; ++n)
        {
            g = classicinglewoodamp::gridVolts (dev, open, ohms, K, ig); const auto t = dev.plate (P - K, g - K); double s1, s2; const double i1 = Varistor::amps (Q1 - X, s1), i2 = Varistor::amps (Q2 - X, s2);
            const double c1 = d1 * (K - Q1) - h1, c2 = d1 * (K - Q2) - h2, cx = dx * (P - X) - hx;
            const double FK = K * yk + copies * (c1 + c2) - t.i - ig, FP = (P - B) * yp + copies * cx + t.i, F1 = (Q1 - E1) * y1 - c1 + i1, F2 = (Q2 - E2) * y2 - c2 + i2, FX = -i1 - i2 - cx + X * 1.0e-10;
            const double a1 = 1.0 / (y1 + d1 + s1), a2 = 1.0 / (y2 + d1 + s2);           // the two varistor ends worked out first, then three unknowns are left
            const double kk = yk + copies * (2.0 * d1 - d1 * d1 * (a1 + a2)) + t.dp + t.dg, kp = -t.dp, kx = -copies * d1 * (a1 * s1 + a2 * s2), rk = -FK - copies * d1 * (a1 * F1 + a2 * F2);
            const double pk = -(t.dp + t.dg), pp = yp + copies * dx + t.dp, px = -copies * dx, rp = -FP;
            const double xk = -d1 * (a1 * s1 + a2 * s2), xp = -dx, xx = s1 * (1.0 - s1 * a1) + s2 * (1.0 - s2 * a2) + dx + 1.0e-10, rx = -FX - s1 * a1 * F1 - s2 * a2 * F2;
            const double m1 = pp * xx - px * xp, m2 = pk * xx - px * xk, m3 = pk * xp - pp * xk, det = 1.0 / (kk * m1 - kp * m2 + kx * m3);
            const double uk = (rk * m1 - kp * (rp * xx - px * rx) + kx * (rp * xp - pp * rx)) * det, up = (kk * (rp * xx - px * rx) - rk * m2 + kx * (pk * rx - rp * xk)) * det, ux = (kk * (pp * rx - rp * xp) - kp * (pk * rx - rp * xk) + rk * m3) * det;
            const double u1 = a1 * (-F1 + d1 * uk + s1 * ux), u2 = a2 * (-F2 + d1 * uk + s2 * ux); double most = 0.0; auto go = [&most] (double& at, double by) { by = std::clamp (by, -25.0, 25.0); at += by; most = std::max (most, std::abs (by)); };
            go (K, uk); go (P, up); go (Q1, u1); go (Q2, u2); go (X, ux); if (most < 3.0e-3) break;
        }
        h1 = 2.0 * d1 * (K - Q1) - h1; h2 = 2.0 * d1 * (K - Q2) - h2; hx = 2.0 * dx * (P - X) - hx; moved = { K - was[0], P - was[1], Q1 - was[2], Q2 - was[3], X - was[4] }; return X;
    }
private:
    double d1 = 0, dx = 0, h1 = 0, h2 = 0, hx = 0; std::array<double, 5> moved {};
};

//==============================================================================
class Channel
{
public:
    double heat = 0.0, sway = 0.0; int side = 0;
    static constexpr double level[Models] = { 0.0152, 0.0195, 0.00615 }, rail[Models] = { 300, 340, 290 };
    static bool splits (const Params& p) { return p.model == Lubbock58 && p.knobs.vibrato && p.knobs.stereo; }
    bool fits (const Params& p) const { return p.model == model; }
    void prepare (double osRate, const Params& p) { dt = 1.0 / osRate; slowEvery = std::max (1, (int) std::lround (osRate / 2000.0)); model = p.model; now = p.knobs; rebuild(); settle(); }
    void glide (const Params& p, double k)
    {
        bool tone = now.mellow != p.knobs.mellow, slow = now.vibrato != p.knobs.vibrato || now.stereo != p.knobs.stereo; now.mellow = p.knobs.mellow; now.vibrato = p.knobs.vibrato; now.stereo = p.knobs.stereo;
        auto go = [k] (double& at, double to, bool& moved) { const double d = to - at; if (std::abs (d) <= 0.0) return; at = std::abs (d) < 1.0e-4 ? to : at + d * k; moved = true; };
        go (now.volume, p.knobs.volume, tone); go (now.treble, p.knobs.treble, tone); go (now.bass, p.knobs.bass, tone); go (now.speed, p.knobs.speed, slow); go (now.depth, p.knobs.depth, slow);
        if (tone) { buildTone(); a.solve (dt); second.step (dt); } if (slow) lfo.set (now);
    }
    double process (double x)
    {
        if (! idle0) { if (--slowCount <= 0) turn(); s1 += d1; s2 += d2; }
        double none = 0.0, ig = 0.0; const bool small = model == Inglewood57;
        const double g1 = classicinglewoodamp::gridVolts (first.dev, x, 23.5e3, first.k.volts + lift1, none); a.listen(); const double i1 = first.run (g1 - lift1, a.openDrive (0.0, into) - lift1, a.driveOhms());
        const double g2 = classicinglewoodamp::gridVolts (second.dev, a.tapVolts (-i1, 0.0), a.tapOhms(), second.k.volts + lift2, ig); into = -ig; a.finish (-i1, 0.0, into);
        const double i2 = second.run (g2 - lift2, second2 - lift2, load2); heat = std::max ({ heat, std::abs (g1) / b1, std::abs (g2) / b2 });
        double w = one.run (second2 - load2 * i2, 90.0e3, s1, s2); if (! small) w = two.run (w, 60.0e3, s1, s2);
        double out;
        if (small)                                                            // the inverter's grid hangs from its own cathode through 10 megohms
        {
            const double open = w - charge, k = split.i * 100.0e3, v = classicinglewoodamp::gridVolts (split.dev, open, 10.0e3, k, ig); if (idle0) charge = w - k - lean; else charge += dt / 470.0e-12 * ((v - k) / 10.0e6 + ig);
            split.run (v, 300.0, 100.0e3); heat = std::max (heat, (std::abs (v - k - seat) / 1.5)); out = 200.0e3 * (split.i - still);
        }
        else
        {
            c.listen(); const double g3 = c.openOut (w * c1), v3 = classicinglewoodamp::gridVolts (third.dev, g3, c.outOhms(), third.k.volts + lift3, ig); c.finish (w * c1, -ig);
            const double i3 = third.run (v3 - lift3, rail[model] - lift3, 470.0e3), p3 = rail[model] - 470.0e3 * i3; heat = std::max (heat, std::abs (v3) / b3);
            if (model == Lubbock58) { const double k = split.i * 100.0e3; split.run (classicinglewoodamp::gridVolts (split.dev, p3, 100.0e3, k, none), rail[model], 100.0e3); }
            else { const double open = p3 - charge, k = split.i * 100.0e3, v = classicinglewoodamp::gridVolts (split.dev, open, 80.0e3, k, ig); if (idle0) charge = p3 - k - lean; else charge += dt / 0.01e-6 * ((v - k) / 10.0e6 + ig); split.run (v, rail[model], 100.0e3); }
            out = 200.0e3 * (split.i - still);
        }
        slide += (out - slide) * drift; return (out - slide) * level[model];      // the power tubes' coupling capacitors
    }
    struct Idle { double plate1, cathode1, plate2, cathode2, plate3, cathode3, plate4, cathode4, plate5, cathode5, plate6, cathode6, modPlate, modCathode, modGrid, oscPlate; };
    Idle idle() const { return { supply1 - 270.0e3 * first.i, first.k.volts + lift1, second2 - load2 * second.i, second.k.volts + lift2, one.P, one.K, two.P, two.K, rail[model] - 470.0e3 * third.i, third.k.volts + lift3, rail[model] - 100.0e3 * split.i, 100.0e3 * split.i, lfo.at (Sway::mp), lfo.at (Sway::mk), lfo.at (Sway::mg), lfo.at (Sway::plate) }; }
    void rest (int n) { while (n > 0) { const int go = std::min (n, std::max (1, slowCount - 1)); s1 += go * d1; s2 += go * d2; slowCount -= go; n -= go; if (slowCount <= 1) { turn(); ++slowCount; } } }       // the vibrato keeps swaying while no one plays
    Sway lfo;
private:
    void turn() { slowCount = slowEvery; lfo.run(); d1 = (lfo.e1 - s1) / slowEvery; d2 = (lfo.e2 - s2) / slowEvery; sway = (s1 - s2) / (0.42 * rail[model]) - 1.0; }
    static double weigh (const classicinglewoodamp::Device& d, double gain) { return d.stray + d.miller * (gain + 1.0); }
    void rebuild()
    {
        first = {}; second = {}; third = {}; split = {}; one = {}; two = {}; into = charge = slide = still = 0.0; b1 = b2 = b3 = 1.0; const double B = rail[model];
        if (model == Inglewood57) { supply1 = 150.0; first.k.set (4.7e3, 0.0); lift1 = lift2 = lift3 = 0.0; second2 = B; load2 = 270.0e3; one.dev = classicinglewoodamp::tube12AU7(); one.C1 = 0.047e-6; one.R2 = 46.9e3; split.dev = classicinglewoodamp::tube12AX7(); }
        else
        {
            const double A = model == Lubbock58 ? 256.0 : 300.0; supply1 = A; first.k.set (469.0, 0.0); lift1 = A * 470.0 / 220470.0;
            if (model == Lubbock58) { second.k.set (469.0, 0.0); lift2 = lift1; second2 = A; load2 = 470.0e3; one.Rp = one.Rk = 8.2e3; one.copies = 2.0; third.dev = split.dev = classicinglewoodamp::tube6CG7(); third.k.set (7.2e3, 0.0); lift3 = 0.0; }
            else { second.k.set (2.7e3, 0.0); lift2 = 0.0; second2 = B; load2 = 270.0e3; one.R2 = two.R2 = 45.7e3; third.k.set (463.5, 0.0); lift3 = B * 463.5 / 120.0e3; }
        }
        one.B = two.B = B; buildTone(); c.clear(); const int in = c.node(), m = c.node(), g = c.node(); c.R (in, 0, 100.0); c1 = 0.01;
        if (model == Lubbock58) { c.C (in, m, 0.0022e-6); c.R (m, g, 2.2e6); c.R (g, 0, 2.2e6); c.C (g, 0, weigh (third.dev, 14.0)); } else { c.C (in, m, 0.001e-6); c.R (m, g, 10.0e6); c.R (g, 0, 270.0e3); c.C (g, 0, weigh (third.dev, 60.0)); }
        c.drive = in; c.out = c.tap = c.tapB = c.tapC = g;
    }
    void buildTone()
    {
        a.clear(); const int p = a.node(); int g; a.supply (p, supply1, 270.0e3); using classicinglewoodamp::audioTaper;
        if (model == Inglewood57)                                             // the volume knob is wired backwards here: the first tube drives the wiper
        {
            const int w = a.node(); g = a.node(); const double t = audioTaper (now.volume); a.C (p, w, 0.047e-6); a.R (w, g, 1.0e6 * (1.0 - t) + 20.0); a.R (w, 0, 1.0e6 * t + 20.0); a.R (g, 0, 1.0e6); a.C (g, 0, weigh (second.dev, 60.0));
            const int e = a.node(); a.C (g, e, 0.01e-6); a.R (e, 0, 1.0e6 * audioTaper (now.treble) + 20.0); second.k.set (2.7e3, 0.1e-6, 1.0e6 * audioTaper (1.0 - now.treble) + 20.0);
        }
        else
        {
            const int m = a.node(), hot = a.node(), t = a.node(), cold = a.node(), w = a.node(), foot = a.node(); g = a.node(); const double tp = audioTaper (now.treble), bp = audioTaper (now.bass);
            a.C (p, m, model == Lubbock58 ? 0.047e-6 : 0.02e-6); a.C (m, 0, now.mellow ? 0.0047e-6 : 1.0e-15); a.C (m, hot, 470.0e-12); a.pot (hot, t, cold, 1.0e6, tp); a.C (cold, 0, 0.0047e-6);
            const int top = a.node(); a.R (m, top, 330.0e3); a.pot (top, w, foot, 1.0e6, bp); a.C (top, w, 470.0e-12); a.C (w, foot, 0.0047e-6); a.R (foot, 0, 47.0e3); a.R (w, t, 120.0e3); a.pot (t, g, 0, 1.0e6, audioTaper (now.volume)); a.C (g, 0, weigh (second.dev, 60.0));
        }
        a.drive = a.out = p; a.tap = a.tapB = a.tapC = g;
    }
    void solve (double step) { a.solve (step); c.solve (step); first.step (step); second.step (step); third.step (step); split.step (step); one.step (step); two.step (step); }
    void settle()
    {
        double lo = -2.0, hi = 0.0; for (int i = 0; i < 50; ++i) { const double u = 0.5 * (lo + hi); (u / 10.0e6 + split.dev.grid (u).i > 0.0 ? hi : lo) = u; } lean = lo - (model == Inglewood57 ? 10.0e3 : 80.0e3) * lo / 10.0e6;      // where a grid with nothing but 10 megohms comes to rest
        split.k.set (100.0e3, 0.0); if (model == Inglewood57) { second.k.set (2.7e3, 0.1e-6, 1.0e4); }
        lfo.prepare (dt * slowEvery, model, now, rail[model], side == 1); s1 = lfo.e1; s2 = lfo.e2; d1 = d2 = 0.0; slowCount = 0;
        a.startSettling(); c.startSettling(); for (auto* s : { &first, &second, &third, &split }) s->k.startSettling();
        idle0 = true; drift = 0.0; solve (0.0); for (int i = 0; i < 400; ++i) { process (0.0); if (model == Inglewood57 && i < 300) { supply1 += 0.2 * (rail[0] - 540.0e3 * first.i - supply1); buildTone(); a.solve (0.0); } }
        idle0 = false; buildTone(); solve (dt); a.startRunning(); c.startRunning(); for (auto* s : { &first, &second, &third, &split }) s->k.startRunning(); one.startRunning(); two.startRunning();
        still = split.i; b1 = first.k.volts + lift1; b2 = second.k.volts + lift2; b3 = third.k.volts + lift3; heat = 0.0; slide = 0.0; drift = dt * 2.0 * classicinglewoodamp::pi * (model == Lubbock58 ? 17.0 : 34.0);
        seat = lean;
    }
    int model = Lubbock58, slowEvery = 32, slowCount = 0; Knobs now; bool idle0 = false;
    double dt = 1.0 / 192000, into = 0, supply1 = 256, second2 = 256, load2 = 470.0e3, lift1 = 0, lift2 = 0, lift3 = 0, c1 = 0.01, charge = 0, seat = 0, lean = 0, still = 0, slide = 0, drift = 0, b1 = 1, b2 = 1, b3 = 1, s1 = 0, s2 = 0, d1 = 0, d2 = 0;
    classicinglewoodamp::Net a, c; classicinglewoodamp::Stage first, second, third, split; Bridge one, two;
};

// Like classicinglewoodamp::Engine, but the stereo amp's two speakers move apart even when one guitar feeds both: then each side is worked out by itself.
class Engine
{
public:
    void prepare (double rate, const Params& p) { sr = rate; for (int i = 0; i < 2; ++i) { voice[(size_t) i].core.side = i; voice[(size_t) i].prepare (rate, p); } same = true; alike = 0; last = p; }
    void reset() { prepare (sr, last); }
    template <class T> void process (T* const* x, int channels, int n, const Params& p)
    {
        last = p; voice[0].core.heat = voice[1].core.heat = 0.0;
        if (channels > 1)
        {
            bool equal = ! Channel::splits (p); for (int i = 0; i < n && equal; ++i) equal = ! (x[0][i] < x[1][i] || x[0][i] > x[1][i]);
            if (equal && ! same) { alike += n; if (alike > 3.0 * sr) same = true; }
            if (! equal) { if (same) { voice[1] = voice[0]; voice[1].core.side = 1; voice[1].core.lfo.takeSide (true); } same = false; alike = 0; }
        }
        voice[0].process (x[0], n, p); heat = voice[0].takeHeat();
        if (channels > 1) { if (same) std::copy (x[0], x[0] + n, x[1]); else { voice[1].process (x[1], n, p); heat = std::max (heat, voice[1].takeHeat()); } }
    }
    double lastHeat() const { return heat; }                // 1 = a grid has been pushed to its limit
    double swayAt (int side) const { return voice[(size_t) (same ? 0 : side)].core.sway; }          // where the vibrato is now: about -1 to 1
    classicinglewoodamp::Voice<Channel, Params>& first() { return voice[0]; }
private:
    std::array<classicinglewoodamp::Voice<Channel, Params>, 2> voice; bool same = true; double alike = 0, sr = 48000, heat = 0; Params last;
};
}
