#pragma once
// Golden Beast: the preamps of three British stage amps, 1964 to 1982, solved from their circuits. JUCE-free.
//   Hanwell '64        two channels, a tube each, mixed into a second tube, a cathode follower and the tone circuit
//   Bletchley '68      the same path with the two channels voiced far apart, and brighter tone parts
//   Milton Keynes '82  the two input tubes in a row, with Gain between them, and a Master after the tone circuit
// The output is taken after the phase inverter: what the power tubes would get, without the power amp's feedback and Presence.
// Part values: the factory drawings, as transcribed by the Circuit Codex project (circuitcodex.com). On the '68 its two channels
// carry each other's names; here the bright one has the 2.7k cathode, 2.2 nF coupler and 5 nF bright capacitor, as in every amp history.
#include "AmpCore.h"

namespace goldenbeast
{
using goldenbeastamp::KickOff; using goldenbeastamp::KickBoost; using goldenbeastamp::KickPush;
enum Model { Lead64, Lead68, Master82, Models };
enum Plug { PlugBright, PlugNormal, PlugBoth };
struct Knobs { double bright = 0.5, normal = 0.5, gain = 0.5, master = 0.5, treble = 0.5, middle = 0.5, bass = 0.5; };
struct Params { int model = Lead68, plug = PlugBright; Knobs knobs; int kick = KickOff; double kickDb = 10.0, input = 1.0; bool lowJack = false; };

struct Tone { double slope, trebleCap, otherCaps, treblePot, middlePot; };
// The big tweed's tone circuit as the British drew it: the Bass pot is a plain resistor, and the middle capacitor goes to the Middle pot's wiper.
inline int stack (goldenbeastamp::Net& n, int from, const Knobs& k, const Tone& t)
{
    const int hot = n.node(), out = n.node(), slope = n.node(), low = n.node(), top = n.node(), mid = n.node();
    n.C (from, hot, t.trebleCap); n.R (from, slope, t.slope); n.C (slope, low, t.otherCaps); n.C (slope, mid, t.otherCaps);
    n.pot (hot, out, low, t.treblePot, k.treble); n.R (low, top, 1.0e6 * goldenbeastamp::audioTaper (k.bass) + 20.0); n.pot (top, mid, 0, t.middlePot, k.middle);
    return out;
}

struct Spec
{
    double rail1, rail2, rail3;                                             // plate supplies: input tubes, second pair, phase inverter
    double kBright, cBright, kNormal, cNormal, kDrive, cDrive;              // cathode resistors and capacitors
    double feedBright, feedNormal, capVolume, mixer, capMixer;              // couplers, bright capacitor, mixing resistors
    Tone tone; double feedPower, tailFoot, level;
};
inline const Spec& spec (int model)
{
    static const Spec s[Models] = {
        { 310, 310, 380, 1640, 125.0e-6, 1640, 125.0e-6, 820, 0.0, 0.02e-6, 0.02e-6, 100.0e-12, 270.0e3, 56.0e-12, { 56.0e3, 270.0e-12, 0.02e-6, 250.0e3, 25.0e3 }, 0.1e-6, 14200, 0.0005 },
        { 260, 285, 330, 2700, 0.68e-6, 820, 320.0e-6, 820, 0.68e-6, 0.0022e-6, 0.022e-6, 5.0e-9, 470.0e3, 500.0e-12, { 33.0e3, 500.0e-12, 0.022e-6, 250.0e3, 25.0e3 }, 0.022e-6, 14500, 0.0004 },
        { 300, 330, 330, 2700, 0.68e-6, 10000, 0.0, 820, 0.0, 0.022e-6, 0.022e-6, 1.0e-9, 470.0e3, 470.0e-12, { 33.0e3, 470.0e-12, 0.022e-6, 220.0e3, 22.0e3 }, 0.022e-6, 14500, 0.00089 } };
    return s[model];
}

class Channel
{
public:
    double heat = 0.0;
    bool fits (const Params& p) const { return p.model == model && (model != Master82 || p.lowJack == low); }
    void prepare (double osRate, const Params& p) { dt = 1.0 / osRate; model = p.model; low = p.lowJack; now = p.knobs; aim (p); toBright = brightTo; toNormal = normalTo; rebuild(); settle(); }
    void glide (const Params& p, double k)
    {
        low = p.lowJack; aim (p); bool one = false, two = false, none = false;
        auto go = [k] (double& at, double to, bool& moved) { const double d = to - at; if (std::abs (d) <= 0.0) return; at = std::abs (d) < 1.0e-4 ? to : at + d * k; moved = true; };
        go (now.bright, p.knobs.bright, one); go (now.normal, p.knobs.normal, one); go (now.gain, p.knobs.gain, one); go (now.master, p.knobs.master, two);
        go (now.treble, p.knobs.treble, two); go (now.middle, p.knobs.middle, two); go (now.bass, p.knobs.bass, two); go (toBright, brightTo, none); go (toNormal, normalTo, none);
        if (one) { buildFirst(); a.solve (dt); } if (two) { buildTone(); b.solve (dt); }
    }

    double process (double x)
    {
        double none = 0.0, ig = 0.0, g1, g2, gm = 0.0;
        if (model != Master82)                                               // two channels meet at the drive tube's grid
        {
            if (low) x *= 0.5;
            g1 = goldenbeastamp::gridVolts (bright.dev, x * toBright, 34.0e3, bright.k.volts, none); const double gn = goldenbeastamp::gridVolts (normal.dev, x * toNormal, 34.0e3, normal.k.volts, none);
            a.listen(); const double i1 = bright.run (g1, a.openDrive (-normal.i, into2), a.driveOhms()), in = normal.run (gn, a.openOut (-i1, 0.0, into2), a.outOhms());
            g2 = goldenbeastamp::gridVolts (pair.first.dev, a.tapVolts (-i1, -in), a.tapOhms(), pair.first.k.volts, ig); into2 = -ig; a.finish (-i1, -in, into2);
            heat = std::max (heat, std::abs (gn) / bn);
        }
        else                                                                 // two tubes in a row; the low jack skips the first
        {
            double i1;
            a.listen(); if (low) { g1 = 0.0; i1 = -x / 10.0e3; } else { g1 = goldenbeastamp::gridVolts (bright.dev, x, 68.0e3, bright.k.volts, none); i1 = bright.run (g1, a.openDrive (0.0, intoMid), a.driveOhms()); }
            gm = goldenbeastamp::gridVolts (normal.dev, a.tapVolts (-i1, 0.0), a.tapOhms(), normal.k.volts, ig); intoMid = -ig; a.finish (-i1, 0.0, intoMid);
            c.listen(); const double i2 = normal.run (gm, c.openDrive (0.0, into2), c.driveOhms());
            g2 = goldenbeastamp::gridVolts (pair.first.dev, c.tapVolts (-i2, 0.0), c.tapOhms(), pair.first.k.volts, ig); into2 = -ig; c.finish (-i2, 0.0, into2);
            heat = std::max (heat, std::abs (gm) / bn);
        }
        b.listen(); pair.run (g2, spec (model).rail2, 100.0e3, b.openDrive(), b.driveOhms()); const double g3 = b.tapVolts (pair.i2, 0.0); b.finish (pair.i2, 0.0);
        z.listen(); inv.run (g3, z.openDrive(), z.openOut (0.0), z.driveOhms(), z.outOhms(), z.betweenOhms());
        const double out = z.tapBVolts (-inv.ia, -inv.ib) - z.tapVolts (-inv.ia, -inv.ib); z.finish (-inv.ia, -inv.ib);
        heat = std::max ({ heat, std::abs (g1) / b1, std::abs (g2) / b2, std::abs (g3) / 3.0 });
        return out * spec (model).level;
    }
    struct Idle { double brightPlate, brightCathode, normalPlate, normalCathode, drivePlate, driveCathode, follower, inverterA, inverterB, tail; };
    Idle idle() const
    {
        const auto& s = spec (model); const double r = s.rail1;
        return { r - bright.i * 100.0e3, bright.k.volts, r - normal.i * 100.0e3, normal.k.volts, pair.vp, pair.first.k.volts, pair.vk, s.rail3 - inv.ia * 82.0e3, s.rail3 - inv.ib * 100.0e3, inv.tail * (inv.ia + inv.ib) };
    }

private:
    void aim (const Params& p) { brightTo = p.plug != PlugNormal ? 1.0 : 0.0; normalTo = p.plug != PlugBright ? 1.0 : 0.0; }
    void rebuild()
    {
        const auto& s = spec (model); bright = {}; normal = {}; pair = {}; inv = {}; bright.k.set (s.kBright, s.cBright); normal.k.set (s.kNormal, s.cNormal); pair.first.k.set (s.kDrive, s.cDrive);
        pair.supply = s.rail2; pair.vp = pair.vk = pair.wasP = pair.wasK = 0.62 * s.rail2; inv.junction = s.tailFoot; inv.tail = s.tailFoot + 470.0; inv.rest = 30.0; inv.ia = inv.ib = inv.wasA = inv.wasB = 1.0e-3;
        into2 = intoMid = 0.0; buildFirst(); buildTone(); buildLast();
    }
    static double weigh (const goldenbeastamp::Device& d, double gain) { return d.stray + d.miller * (gain + 1.0); }     // a grid's capacitance, grown by its tube's gain
    void buildFirst()
    {
        const auto& s = spec (model); a.clear(); using goldenbeastamp::audioTaper;
        if (model != Master82)
        {
            const int p1 = a.node(), h1 = a.node(), w1 = a.node(), p2 = a.node(), h2 = a.node(), w2 = a.node(), g = a.node();
            a.supply (p1, s.rail1, 100.0e3); a.C (p1, h1, s.feedBright); a.pot (h1, w1, 0, 1.0e6, audioTaper (now.bright)); a.C (h1, w1, s.capVolume); a.R (w1, g, s.mixer); a.C (w1, g, s.capMixer);
            a.supply (p2, s.rail1, 100.0e3); a.C (p2, h2, s.feedNormal); a.pot (h2, w2, 0, 1.0e6, audioTaper (now.normal)); a.R (w2, g, s.mixer);
            a.C (g, 0, weigh (pair.first.dev, s.cDrive > 0 ? 60.0 : 38.0)); a.drive = p1; a.out = p2; a.tap = a.tapB = g; return;
        }
        const int p = a.node(), in = a.node(), hot = a.node(), g = a.node();
        if (low) { a.R (p, 0, 10.0e3); a.R (p, in, 100.0); } else { a.supply (p, s.rail1, 100.0e3); a.C (p, 0, 100.0e-12); a.C (p, in, s.feedBright); }
        a.R (in, hot, s.mixer); a.C (in, hot, s.capMixer); a.pot (hot, g, 0, 1.0e6, audioTaper (now.gain)); a.C (hot, g, s.capVolume); a.C (g, 0, weigh (normal.dev, 8.0));
        a.drive = a.out = p; a.tap = a.tapB = g;
        c.clear(); const int q = c.node(), i = c.node(), h = c.node(); c.supply (q, s.rail1, 100.0e3); c.C (q, i, s.feedNormal); c.R (i, h, s.mixer); c.C (i, h, s.capMixer); c.R (h, 0, 470.0e3);
        c.C (h, 0, weigh (pair.first.dev, 38.0)); c.drive = c.out = q; c.tap = c.tapB = h;
    }
    void buildTone()
    {
        const auto& s = spec (model); b.clear(); const int k = b.node(); b.R (k, 0, 100.0e3); int t = stack (b, k, now, s.tone); const int g = b.node();
        if (model == Master82) { const int w = b.node(); b.pot (t, w, 0, 1.0e6, goldenbeastamp::audioTaper (now.master)); t = w; }
        b.C (t, g, 0.022e-6); b.R (g, 0, 2.0e6); b.C (g, 0, 60.0e-12); b.drive = b.out = k; b.tap = b.tapB = g;       // the 1M grid leak hangs from the tail, which moves along, so it weighs about half
    }
    void buildLast()
    {
        const auto& s = spec (model); z.clear(); const int pa = z.node(), pb = z.node(), la = z.node(), lb = z.node(); z.supply (pa, s.rail3, 82.0e3); z.supply (pb, s.rail3, 100.0e3); z.C (pa, pb, 47.0e-12);
        z.C (pa, la, s.feedPower); z.C (pb, lb, s.feedPower); for (int l : { la, lb }) { z.R (l, 0, 220.0e3); z.C (l, 0, 65.0e-12); }          // and what two power tube grids weigh
        z.drive = pa; z.out = pb; z.tap = la; z.tapB = lb;
    }
    void solve (double step) { a.solve (step); if (model == Master82) c.solve (step); b.solve (step); z.solve (step); bright.step (step); normal.step (step); pair.first.step (step); }
    void settle()
    {
        for (auto* n : { &a, &b, &c, &z }) n->startSettling();
        for (auto* q : { &bright.k, &normal.k, &pair.first.k }) q->startSettling();
        solve (0.0); b1 = bn = b2 = 1; for (int i = 0; i < 80; ++i) { process (0.0); inv.settle(); }
        solve (dt); a.startRunning(); b.startRunning(); z.startRunning(); if (model == Master82) c.startRunning();
        for (auto* q : { &bright.k, &normal.k, &pair.first.k }) q->startRunning();
        b1 = std::max (0.1, bright.k.volts); bn = normal.k.volts; b2 = pair.first.k.volts; heat = 0.0;
    }
    int model = Lead68; Knobs now; bool low = false; double dt = 1.0 / 192000, into2 = 0, intoMid = 0, b1 = 1, bn = 1, b2 = 1, toBright = 1, toNormal = 0, brightTo = 1, normalTo = 0;
    goldenbeastamp::Net a, b, c, z; goldenbeastamp::Stage bright, normal; goldenbeastamp::Follower pair; goldenbeastamp::Inverter inv;
};
using Engine = goldenbeastamp::Engine<Channel, Params>;
}
