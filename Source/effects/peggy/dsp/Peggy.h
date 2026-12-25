#pragma once
// Peggy: the preamps of three amps from the New York side of the Hudson and New Jersey, 1961 to 1968, solved from their circuits. JUCE-free.
//   Woodside '61  a small guitar combo on octal tubes: one Tone knob, two tubes joined at their cathodes, and a self-balancing phase inverter
//   Linden '68    the big space-age guitar combo: two stages, Bass and Treble on a printed tone board, a pentode driver and a split-load inverter
//   Flip Top '62  the bass amp that folds into its own box: octal tubes, the same tone board, and an inverter like the Woodside's
// The output is what the power tubes would get, without the feedback from the speaker. Reverb, tremolo and the twin second channel are left out.
// With the Designer's Cut on, the Flip Top goes on through its power tubes, feedback, speaker and cabinet (DesignersCut.h).
// Part values: the factory drawings of 1961, 1962 and 1968, as transcribed by the Circuit Codex project (circuitcodex.com).
#include "DesignersCut.h"

namespace peggy
{
using peggyamp::KickOff; using peggyamp::KickBoost; using peggyamp::KickPush;
enum Model { Woodside61, Linden68, FlipTop62, Models };
struct Knobs { double volume = 0.5, treble = 0.5, bass = 0.5; bool high = false, low = false; };
struct Params { int model = Linden68; Knobs knobs; bool cut = false; int kick = KickOff; double kickDb = 10.0, input = 1.0; };

// The printed tone board both later amps share: bass and treble side by side, no middle, the two wipers joined by 120k.
inline int toneBoard (peggyamp::Net& n, int from, double treble, double bass)
{
    const int top = n.node(), wiper = n.node(), foot = n.node(), hot = n.node(), out = n.node(), cold = n.node();
    n.R (from, top, 220.0e3); n.pot (top, wiper, foot, 1.0e6, peggyamp::audioTaper (bass)); n.C (top, wiper, 0.001e-6); n.C (wiper, foot, 0.01e-6); n.R (foot, 0, 22.0e3);
    n.C (from, hot, 470.0e-12); n.pot (hot, out, cold, 1.0e6, peggyamp::audioTaper (treble)); n.C (cold, 0, 0.0047e-6); n.R (wiper, out, 120.0e3);
    return out;
}

class Channel
{
public:
    double heat = 0.0;
    static constexpr double level[Models] = { 0.0076, 0.0014, 0.0208 }, rail[Models] = { 280, 280, 388 }, cutLevel = 0.0279;
    bool fits (const Params& p) const { return p.model == model && (p.cut && p.model == FlipTop62) == cut; }
    void prepare (double osRate, const Params& p) { dt = 1.0 / osRate; model = p.model; cut = p.cut && model == FlipTop62; now = p.knobs; rebuild(); settle(); if (cut) power.prepare (dt); }
    void glide (const Params& p, double k)
    {
        bool one = now.high != p.knobs.high || now.low != p.knobs.low, two = false; now.high = p.knobs.high; now.low = p.knobs.low;
        auto go = [k] (double& at, double to, bool& moved) { const double d = to - at; if (std::abs (d) <= 0.0) return; at = std::abs (d) < 1.0e-4 ? to : at + d * k; moved = true; };
        go (now.volume, p.knobs.volume, one); go (now.treble, p.knobs.treble, model == Woodside61 ? one : two); go (now.bass, p.knobs.bass, two);
        if (one) { buildFirst(); a.solve (dt); } if (two && model != Woodside61) { buildSecond(); b.solve (dt); }
    }

    double process (double x)
    {
        double none = 0.0, ig = 0.0, out;
        const double g1 = peggyamp::gridVolts (first.dev, x, 47.0e3, first.k.volts, none); a.listen(); const double i1 = first.run (g1, a.openDrive (0.0, into2), a.driveOhms());
        heat = std::max (heat, std::abs (g1) / b1); b.listen();
        if (model == Woodside61)                                             // two tubes joined at their cathodes: the second one listens there
        {
            pair.run ({ 160.0, -100.0e3, 0.0 }, { a.tapVolts (-i1, 0.0), 0.0, 0.0 }, a.tapOhms(), { 0.0, ka, kab }, { b.openDrive (0.0, into3), 0.0, -b.driveOhms() }, {}, 7.5e3, { 0.0, kab, kb });
            into2 = -pair.igA; a.finish (-i1, 0.0, into2); i2 = pair.ib; heat = std::max (heat, std::abs (pair.gA) / b2);
        }
        else
        {
            const double g2 = peggyamp::gridVolts (second.dev, a.tapVolts (-i1, 0.0), a.tapOhms(), second.k.volts, ig); into2 = -ig; a.finish (-i1, 0.0, into2);
            i2 = second.run (g2, b.openDrive (0.0, into3), b.driveOhms()); heat = std::max (heat, std::abs (g2) / b2);
        }
        double g3 = b.tapVolts (-i2, 0.0);
        if (model == Linden68)                                               // pentode, then a triode with equal loads above and below
        {
            const double lift = 2182.0 * is; const double v3 = peggyamp::gridVolts (penta.dev, g3, b.tapOhms(), penta.k.volts + lift, ig); into3 = -ig; b.finish (-i2, 0.0, into3);
            c.listen(); const double i3 = penta.run (v3 - lift, c.openDrive (0.0, into4) - lift, c.driveOhms()); is = penta.dev.screenCurrent (v3 - lift - penta.k.volts);
            const double want = 67.74 - penta.k.volts - lift, full = 113.7e3; if (idle0) penta.dev.screen += 0.3 * (want - full * is - penta.dev.screen); else penta.dev.screen += dt / 0.1e-6 * ((want - penta.dev.screen) / full - is);
            z.listen(); split.run ({ z.port (0), z.ohms (0, 1) - z.ohms (0, 0), 0.0 }, { c.tapVolts (-i3, 0.0), 0.0, 0.0 }, c.tapOhms(), { z.port (1), z.ohms (1, 1) - z.ohms (1, 0), 0.0 }, { 100.0, 0.0, 0.0 }, { -100.0, 0.0, 0.0 }, 1.0, {});
            into4 = -split.igA; c.finish (-i3, 0.0, into4); out = z.tapBVolts (-split.ia, split.ia) - tapC (-split.ia, split.ia); z.finish (-split.ia, split.ia);
            heat = std::max ({ heat, std::abs (v3 - b3g) / b3, std::abs (split.gA - b4g) / 80.0 });
        }
        else                                                                 // the second tube hears only what is left between the two plates, and evens it out
        {
            z.listen(); const bool wood = model == Woodside61; const double k0 = tail.open(), zk = tail.impedance();
            const peggyamp::Wire kA = wood ? peggyamp::Wire { k0, zk + 220.0, zk } : peggyamp::Wire { 0.0, 220.0, 0.0 }, kB = wood ? peggyamp::Wire { k0, zk, zk } : peggyamp::Wire { k0, 0.0, zk };
            auto drive = [&] (double grid) { para.run ({ z.port (0) + z.ohms (0, 2) * into4, -z.ohms (0, 0), -z.ohms (0, 1) }, { grid, 0.0, 0.0 }, b.tapOhms(), kA, { z.port (1) + z.ohms (1, 2) * into4, -z.ohms (1, 0), -z.ohms (1, 1) }, { z.port (2), -z.ohms (2, 0), -z.ohms (2, 1) }, z.tapOhms(), kB); };
            auto upper = [&] { return z.tapBVolts (-para.ia, -para.ib) + z.ohms (3, 2) * into4; }; auto lower = [&] { return tapC (-para.ia, -para.ib, into4); };
            const bool played = cut && ! idle0; double fed = 0.0;
            if (played)                                                      // the feedback closes the loop within one sample: find the speaker volts that agree with themselves
            {
                const peggyamp::Duo before = para; auto miss = [&] (double v) { para = before; drive (g3 + b.tapOhms() * DesignersCut::share * v / 10.0e3); return power.volts (upper(), lower()) - v; };
                double v = 2.0 * power.last() - older, e = miss (v); older = power.last();
                for (int n = 0; n < 12 && std::abs (e) > 2.0e-5; ++n) { const double next = v - e / slope, e2 = miss (next); if (std::abs (next - v) > 1.0e-7) slope = std::clamp ((e2 - e) / (next - v), -60.0, -0.9); v = next; e = e2; }
                fed = v; g3 += b.tapOhms() * DesignersCut::share * v / 10.0e3;
            }
            else drive (g3);
            into3 = DesignersCut::share * fed / 10.0e3 - para.igA; b.finish (-i2, 0.0, into3); tail.finish (wood ? para.ia + para.ib : para.ib); into4 = -para.igB;
            const double up = upper(), down = lower(); out = down - up;
            if (played) { heat = std::max ({ heat, up / -power.bias, down / -power.bias }); out = power.finish (up, down, fed) * cutLevel / level[model]; }
            z.finish (-para.ia, -para.ib, into4);
            heat = std::max (heat, std::abs (para.gA) / b3);
        }
        return out * level[model];
    }
    const DesignersCut& powerStage() const { return power; }
    struct Idle { double plate1, cathode1, plate2, cathode2, plate3, cathode3, plate4, cathode4; };
    Idle idle() const
    {
        if (model == Woodside61) return { 280 - first.i * 120e3, first.k.volts, 220 - pair.ib * 100e3, kab * pair.ia + kb * pair.ib, 280 - para.ia * 120e3, tail.volts + 220 * para.ia, 280 - para.ib * 120e3, tail.volts };
        if (model == FlipTop62) return { 378 - first.i * 470e3, first.k.volts, 378 - second.i * 220e3, second.k.volts, 388 - para.ia * 120e3, 220 * para.ia, 388 - para.ib * 120e3, tail.volts };
        return { 260 - first.i * 270e3, first.k.volts, 260 - second.i * 150e3, second.k.volts, 280 - penta.i * 270e3, penta.k.volts + 2182 * is, 280 - split.ia * 47e3, split.ia * 47e3 };
    }

private:
    double tapC (double p, double q, double r = 0.0) const { return z.port (4) + z.ohms (4, 0) * p + z.ohms (4, 1) * q + z.ohms (4, 2) * r; }
    static double weigh (const peggyamp::Device& d, double gain) { return d.stray + d.miller * (gain + 1.0); }
    void rebuild()
    {
        first = {}; second = {}; penta = {}; pair = {}; para = {}; split = {}; tail = {}; into2 = into3 = into4 = is = i2 = 0.0; b1 = b2 = b3 = 1.0; b3g = b4g = 0.0; older = 0.0; slope = -10.0;
        if (model == Woodside61)
        {
            first.dev = para.A = para.B = peggyamp::tube6SL7(); pair.A = pair.B = peggyamp::tube6SN7(); first.k.set (2200, 100.0e-6); tail.set (1000, 100.0e-6);
            const double g = 1.0 / 22.0e3, p = 1.0 / 3300.0 + g, q = 1.0 / 2200.0 + g, det = p * q - g * g; ka = q / det; kb = p / det; kab = g / det; pair.ia = pair.wasA = 0.8e-3; pair.ib = pair.wasB = 1.3e-3;
        }
        else if (model == FlipTop62) { first.dev = second.dev = para.A = para.B = peggyamp::tube6SL7(); first.k.set (5600, 0.0); second.k.set (2200, 0.0); tail.set (1000, 25.0e-6); }
        else
        {
            first.k.set (5600, 0.0); second.k.set (3300, 0.1e-6); penta.dev = peggyamp::tube7199P(); penta.dev.screen = 45.0; penta.k.set (2182, 0.0); split.A = split.B = peggyamp::tube7199T(); split.ia = split.wasA = 1.8e-3;
        }
        if (model != Linden68) para.ia = para.ib = para.wasA = para.wasB = 1.0e-3;
        buildFirst(); buildSecond(); buildLast();
    }
    void buildFirst()
    {
        a.clear(); const int p = a.node();
        if (model == Woodside61)
        {
            const int top = a.node(), grid = a.node(), dark = a.node(), bright = a.node(); a.supply (p, 280, 120.0e3); a.C (p, top, 0.02e-6); a.pot (top, grid, 0, 1.0e6, peggyamp::audioTaper (now.volume));
            a.pot (bright, top, dark, 500.0e3, now.treble); a.C (bright, grid, 0.002e-6); a.C (dark, 0, 0.01e-6); a.C (grid, 0, weigh (pair.A, 10.0)); a.tap = grid;
        }
        else if (model == Linden68) { const int top = a.node(), grid = a.node(); a.supply (p, 260, 270.0e3); a.C (p, top, 0.1e-6); a.pot (top, grid, 0, 1.0e6, now.volume); a.C (top, grid, now.high ? 500.0e-12 : 1.0e-15); a.C (grid, 0, weigh (second.dev, 45.0)); a.tap = grid; }
        else
        {
            const int n = a.node(), m = a.node(), q = a.node(), top = a.node(), grid = a.node(); a.supply (p, 378, 470.0e3); a.C (p, n, 0.1e-6); a.C (n, m, 0.02e-6); a.R (m, q, 39.0e3); a.R (q, 0, now.low ? 10.0 : 1.0e6);
            a.C (n, top, 0.01e-6); a.pot (top, grid, 0, 1.0e6, now.volume); a.C (top, grid, now.high ? 500.0e-12 : 1.0e-15); a.C (grid, 0, weigh (second.dev, 35.0)); a.tap = grid;
        }
        a.drive = a.out = p; a.tapB = a.tapC = a.tap;
    }
    void buildSecond()
    {
        b.clear(); const int p = b.node(), g = b.node();
        if (model == Woodside61) { b.supply (p, 220, 100.0e3); b.C (p, 0, 0.001e-6); b.C (p, g, 0.01e-6); b.R (g, 0, 470.0e3); b.C (g, 0, weigh (para.A, 45.0)); }
        else
        {
            const bool flip = model == FlipTop62; const int in = b.node(); b.supply (p, flip ? 378 : 260, flip ? 220.0e3 : 150.0e3); b.C (p, in, 0.1e-6); const int t = toneBoard (b, in, now.treble, now.bass); b.R (t, g, 270.0e3);
            b.R (g, 0, 330.0e3); if (flip) b.R (g, 0, 10.0e3); else b.R (g, 0, 250.0e3);          // the other channel; then the feedback resistor, or the reverb's return
            b.C (g, 0, cut ? DesignersCut::calm : flip ? weigh (para.A, 45.0) : 20.0e-12);
        }
        b.drive = b.out = p; b.tap = b.tapB = b.tapC = g;
    }
    void buildLast()
    {
        c.clear(); z.clear(); const int pa = z.node(), pb = z.node(), la = z.node(), lb = z.node();
        if (model == Linden68)
        {
            const int p = c.node(), g = c.node(); c.supply (p, 280, 270.0e3); c.C (p, 0, 500.0e-12); c.C (p, g, 0.02e-6); c.supply (g, 280, 3.9e6); c.R (g, 0, 1.5e6); c.C (g, 0, 10.0e-12); c.drive = c.out = p; c.tap = c.tapB = c.tapC = g;
            z.supply (pa, 280, 47.0e3); z.R (pb, 0, 47.0e3); z.C (pa, la, 0.1e-6); z.C (pb, lb, 0.1e-6); for (int l : { la, lb }) { z.R (l, 0, 150.0e3); z.C (l, 0, 65.0e-12); } z.tap = pb;
        }
        else
        {
            const bool wood = model == Woodside61; const int mid = z.node(), g = z.node(); const double coupler = wood ? 0.02e-6 : 0.022e-6; for (int q : { pa, pb }) z.supply (q, rail[model], 120.0e3);
            z.R (pa, mid, 470.0e3); z.R (mid, pb, wood ? 470.0e3 : 510.0e3); z.C (mid, g, coupler); z.R (g, 0, 470.0e3); z.C (g, 0, wood ? 500.0e-12 : 30.0e-12); if (wood) z.C (pa, 0, 500.0e-12);
            z.C (pa, la, coupler); z.C (pb, lb, coupler); for (int l : { la, lb }) { z.R (l, 0, 270.0e3); z.C (l, 0, 65.0e-12); } z.tap = g;
        }
        z.drive = pa; z.out = pb; z.tapB = la; z.tapC = lb;
    }
    void solve (double step) { a.solve (step); b.solve (step); if (model == Linden68) c.solve (step); z.solve (step); first.step (step); second.step (step); penta.step (step); tail.step (step); }
    void settle()
    {
        for (auto* n : { &a, &b, &c, &z }) n->startSettling();
        for (auto* q : { &first.k, &second.k, &penta.k, &tail }) q->startSettling();
        idle0 = true; solve (0.0); for (int i = 0; i < 160; ++i) process (0.0);
        idle0 = false; solve (dt); a.startRunning(); b.startRunning(); z.startRunning(); if (model == Linden68) c.startRunning();
        for (auto* q : { &first.k, &second.k, &penta.k, &tail }) q->startRunning();
        b1 = first.k.volts; b2 = model == Woodside61 ? ka * pair.ia + kab * pair.ib : second.k.volts;
        b3 = model == Linden68 ? penta.k.volts + 2182 * is : model == Woodside61 ? tail.volts : 1.5; b4g = split.gA; heat = 0.0;
    }
    int model = Linden68; Knobs now; bool idle0 = false, cut = false; double older = 0, slope = -10, dt = 1.0 / 192000, into2 = 0, into3 = 0, into4 = 0, i2 = 0, is = 0, ka = 0, kb = 0, kab = 0, b1 = 1, b2 = 1, b3 = 1, b3g = 0, b4g = 0;
    peggyamp::Net a, b, c, z; peggyamp::Stage first, second, penta; peggyamp::Duo pair, para, split; peggyamp::Cathode tail; DesignersCut power;
};
using Engine = peggyamp::Engine<Channel, Params>;
}
