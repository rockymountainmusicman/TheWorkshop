#pragma once
// Classic Dartford: the preamp of a 1964 British 30 watt amp, solved from its circuit. JUCE-free.
//   Normal      one tube, a Volume, and straight to the phase inverter
//   Top Boost   one tube, Volume, a second tube, a cathode follower, then Treble and Bass
// Both meet at the phase inverter, and the Cut control works across its two outputs. The output is what the power tubes would get.
// Part values: the factory drawings, as transcribed by the Circuit Codex project (circuitcodex.com).
#include "AmpCore.h"

namespace dartford
{
using classicdartfordamp::KickOff; using classicdartfordamp::KickBoost; using classicdartfordamp::KickPush;
enum Plug { PlugTopBoost, PlugNormal, PlugBoth };
struct Knobs { double normal = 0.5, boost = 0.5, treble = 0.5, bass = 0.5, cut = 0.3; };
struct Params { Knobs knobs; int plug = PlugTopBoost; int kick = KickOff; double kickDb = 10.0, input = 1.0; bool lowJack = false; };

// Top Boost tone circuit. Not the usual American ladder: the Bass pot's wiper goes to the 10k foot and its far end to ground.
inline int topBoost (classicdartfordamp::Net& n, int from, double treble, double bass)
{
    const int hot = n.node(), out = n.node(), slope = n.node(), low = n.node(), foot = n.node();
    n.C (from, hot, 50.0e-12); n.R (from, slope, 100.0e3); n.C (slope, low, 0.022e-6); n.C (slope, foot, 0.022e-6);
    n.pot (hot, out, low, 1.0e6, classicdartfordamp::audioTaper (treble)); n.pot (low, foot, 0, 1.0e6, 1.0 - classicdartfordamp::audioTaper (bass)); n.R (foot, 0, 10.0e3);
    return out;
}

class Channel
{
public:
    static constexpr double front = 290.0, supply = 280.0, inverter = 285.0, level = 0.0075;
    double heat = 0.0;
    bool fits (const Params&) const { return true; }                        // one amp only
    void prepare (double osRate, const Params& p) { dt = 1.0 / osRate; now = p.knobs; low = p.lowJack; aim (p); toBoost = boostTo; toNormal = normalTo; rebuild(); settle(); }
    void glide (const Params& p, double k)
    {
        low = p.lowJack; aim (p); bool one = false, two = false;
        auto go = [k] (double& at, double to, bool& moved) { const double d = to - at; if (std::abs (d) <= 0.0) return; at = std::abs (d) < 1.0e-4 ? to : at + d * k; moved = true; };
        go (now.boost, p.knobs.boost, one); go (now.normal, p.knobs.normal, two); go (now.treble, p.knobs.treble, two); go (now.bass, p.knobs.bass, two);
        bool three = false; go (now.cut, p.knobs.cut, three); bool none; go (toBoost, boostTo, none); go (toNormal, normalTo, none);
        if (one) { buildFirst(); a.solve (dt); } if (two) { buildMix(); m.solve (dt); } if (three) { buildLast(); z.solve (dt); }
    }

    double process (double x)
    {
        if (low) x *= 0.5;
        double none = 0.0, ig = 0.0;
        const double g1 = classicdartfordamp::gridVolts (top.dev, x * toBoost, 34.0e3, top.k.volts, none), gn = classicdartfordamp::gridVolts (normal.dev, x * toNormal, 34.0e3, normal.k.volts, none);
        a.listen(); const double i1 = top.run (g1, a.openDrive (into2), a.driveOhms());
        const double g2 = classicdartfordamp::gridVolts (pair.first.dev, a.openOut (-i1), a.outOhms(), pair.first.k.volts, ig); into2 = -ig; a.finish (-i1, into2);

        m.listen(); const double inn = normal.run (gn, m.openOut (pair.i2), m.outOhms());                 // the two channels share one network
        pair.run (g2, supply, 100.0e3, m.openDrive (-inn), m.driveOhms());
        const double g3 = m.tapVolts (pair.i2, -inn); m.finish (pair.i2, -inn);

        z.listen(); inv.run (g3, z.openDrive(), z.openOut (0.0), z.driveOhms(), z.outOhms(), z.betweenOhms());
        const double out = z.tapBVolts (-inv.ia, -inv.ib) - z.tapVolts (-inv.ia, -inv.ib); z.finish (-inv.ia, -inv.ib);
        heat = std::max ({ heat, std::abs (g1) / b1, std::abs (gn) / b1, std::abs (g2) / b2, std::abs (g3) / 3.0 });
        return out * level;
    }
    struct Idle { double plate1, cathode1, plate2, cathode2, follower, inverterPlate, tail; };
    Idle idle() const { return { front - top.i * 220.0e3, top.k.volts, pair.vp, pair.first.k.volts, pair.vk, inverter - inv.ia * 100.0e3, inv.rest }; }

private:
    void aim (const Params& p) { boostTo = p.plug != PlugNormal ? 1.0 : 0.0; normalTo = p.plug != PlugTopBoost ? 1.0 : 0.0; }
    void rebuild()
    {
        top = {}; normal = {}; pair = {}; inv = {}; top.k.set (3000, 12.5e-6); normal.k.set (3000, 12.5e-6);       // half each of a shared 1.5k and 25 uF
        pair.first.k.set (1500, 25.0e-6); pair.supply = supply; pair.vp = pair.vk = 180; inv.rest = 55; inv.ia = inv.ib = inv.wasA = inv.wasB = 0.55e-3; pair.wasP = pair.wasK = 180; into2 = 0; buildFirst(); buildMix(); buildLast();
    }
    void buildFirst()
    {
        a.clear(); const int p = a.node(), hot = a.node(), g = a.node(); a.supply (p, front, 220.0e3); a.C (p, hot, 500.0e-12); a.pot (hot, g, 0, 500.0e3, classicdartfordamp::audioTaper (now.boost));
        a.C (hot, g, 100.0e-12); a.C (g, 0, 112.0e-12); a.drive = p; a.out = a.tap = a.tapB = g;
    }
    void buildMix()
    {
        m.clear(); const int k = m.node(), p = m.node(), hot = m.node(), w = m.node(), mix = m.node(), g = m.node(); m.R (k, 0, 56.0e3); const int t = topBoost (m, k, now.treble, now.bass);
        m.supply (p, front, 220.0e3); m.C (p, hot, 0.047e-6); m.pot (hot, w, 0, 500.0e3, classicdartfordamp::audioTaper (now.normal));
        m.R (t, mix, 220.0e3); m.R (w, mix, 220.0e3); m.C (mix, g, 0.047e-6); m.R (g, 0, 2.0e6); m.C (g, 0, 60.0e-12); m.drive = k; m.out = p; m.tap = m.tapB = g;
    }
    void buildLast()
    {
        z.clear(); const int pa = z.node(), pb = z.node(), la = z.node(), lb = z.node(), c = z.node(); z.supply (pa, inverter, 100.0e3); z.supply (pb, inverter, 100.0e3);
        z.C (pa, la, 0.15e-6); z.C (pb, lb, 0.15e-6); z.C (la, 0, 65.0e-12); z.C (lb, 0, 65.0e-12);       // and what two power tube grids weigh
        z.R (la, 0, 220.0e3); z.R (lb, 0, 220.0e3);
        z.R (la, c, 250.0e3 * classicdartfordamp::audioTaper (1.0 - now.cut) + 50.0); z.C (c, lb, 0.0047e-6); z.drive = pa; z.out = pb; z.tap = la; z.tapB = lb;
    }
    void solve (double step) { a.solve (step); m.solve (step); z.solve (step); top.step (step); normal.step (step); pair.first.step (step); }
    void settle()
    {
        for (auto* n : { &a, &m, &z }) n->startSettling();
        for (auto* c : { &top.k, &normal.k, &pair.first.k }) c->startSettling();
        solve (0.0); b1 = b2 = 1; for (int i = 0; i < 60; ++i) { process (0.0); inv.settle(); }
        solve (dt); for (auto* n : { &a, &m, &z }) n->startRunning();
        for (auto* c : { &top.k, &normal.k, &pair.first.k }) c->startRunning();
        b1 = top.k.volts; b2 = pair.first.k.volts; heat = 0.0;
    }
    Knobs now; bool low = false; double dt = 1.0 / 192000, into2 = 0, b1 = 1, b2 = 1, toBoost = 1, toNormal = 0, boostTo = 1, normalTo = 0;
    classicdartfordamp::Net a, m, z; classicdartfordamp::Stage top, normal; classicdartfordamp::Follower pair; classicdartfordamp::Inverter inv;
};
using Engine = classicdartfordamp::Engine<Channel, Params>;
}
