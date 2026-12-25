#pragma once
// The Bumblebee: three rare hand-built California amps, solved from tracings of their circuits. JUCE-free.
//   Hive '84     the classic layout: tone controls and Volume between the first two stages, then either straight to the Master or through two more stages (Trim, Drive, Ratio)
//   Hive '97     the later layout: larger plate resistors, and a second set of tone controls after the drive stages
//   Meadow '76   the big clean one: two softer 5751 stages, stepped Low and High filters, and cathode followers in front of the power tubes
// The output is what the power tubes would get, without the feedback from the speaker. With the power on, it goes on through them (PowerPair.h).
// The FET input, the effects loop and the reverb are left out. Part values: hobbyists' tracings of single amps (see README.md); no factory drawing exists.
#include "PowerPair.h"

namespace bumblebee
{
using thebumblebeeamp::KickOff; using thebumblebeeamp::KickBoost; using thebumblebeeamp::KickPush; using thebumblebeeamp::audioTaper;
enum Voice { Clean84, Drive84, Clean97, Drive97, Meadow, Voices };
enum Power { PreampOnly, Watts50, Watts100 };
inline bool is84 (int v) { return v <= Drive84; }
inline bool isDrive (int v) { return v == Drive84 || v == Drive97; }
struct Knobs
{
    double volume = 0.5, treble = 0.5, mid = 0.5, bass = 0.5, trim = 0.3, drive = 0.5, ratio = 0.5, master = 0.5, presence = 0.5, treble2 = 0.5, mid2 = 0.5, bass2 = 0.5;
    int low = 6, high = 2; bool bright = false, deep = false, jazz = false, lift = false;
};
struct Params { int model = Drive84; Knobs knobs; int power = PreampOnly; int kick = KickOff; double kickDb = 10.0, input = 1.0; };
inline thebumblebeeamp::Device tube5751() { return thebumblebeeamp::triode (85.0, 516.85, 300.0, 10000.0, 1.4e-12, 1.4e-12); }      // fitted to the data sheet's currents, slope and plate resistance

// The Hive '84's tone controls, from the first plate to the top of the Volume. In the Rock setting treble and bass share one capacitor; in Jazz the bass has its own way out through 100k.
// Deep takes the small treble capacitor out, Lift lets go of the lower ends so nearly everything passes.
inline int hiveTone (thebumblebeeamp::Net& n, int from, const Knobs& k)
{
    const int x = n.node(), top = n.node(), w = n.node(), foot = n.node(), s = n.node(), j = n.node(), bw = n.node(), low = n.node(), m = n.node(); const double tie = k.lift ? 22.0e6 : 20.0;
    n.C (from, x, 0.002e-6); n.R (x, 0, 4.7e6); n.C (x, top, 300.0e-12); n.R (x, top, k.deep ? 100.0 : 1.0e12); n.pot (top, w, foot, 250.0e3, k.treble);
    n.R (from, s, 150.0e3); n.C (s, j, 0.1e-6); n.C (s, m, 0.01e-6); n.R (m, 0, 250.0e3 * audioTaper (k.mid) + 20.0); n.pot (j, bw, low, 500.0e3, audioTaper (k.bass)); n.C (j, low, 0.001e-6); n.R (low, 0, 10.0e3);
    n.C (foot, 0, k.jazz ? 0.005e-6 : 1.0e-15); if (k.jazz) n.R (bw, w, 100.0e3 + (k.lift ? 22.0e6 : 0.0)); else { n.R (foot, j, tie); n.R (bw, j, tie); }
    return w;
}
// The Meadow's: the same idea with smaller parts. The bass wiper is handed back for the Deep switch.
inline int meadowTone (thebumblebeeamp::Net& n, int from, const Knobs& k, int& bassWiper)
{
    const int top = n.node(), w = n.node(), foot = n.node(), s = n.node(), j = n.node(), bw = n.node(), m = n.node(); bassWiper = bw;
    n.C (from, top, 360.0e-12); n.pot (top, w, foot, 250.0e3, audioTaper (k.treble)); n.R (from, s, 100.0e3); n.C (s, j, 0.1e-6); n.C (s, m, 0.047e-6); n.R (m, 0, 100.0e3 * k.mid + 20.0);
    n.R (j, bw, 250.0e3 * (1.0 - audioTaper (k.bass)) + 20.0); n.R (bw, 0, 250.0e3 * audioTaper (k.bass) + 1820.0); n.C (foot, 0, k.jazz ? 0.0047e-6 : 1.0e-15); if (k.jazz) n.R (bw, w, 100.0e3); else n.R (foot, bw, 20.0);
    return w;
}
// The Hive '97's first set, and the plain set it has after the drive.
inline int laterTone (thebumblebeeamp::Net& n, int from, const Knobs& k)
{
    const int top = n.node(), w = n.node(), s = n.node(), j = n.node(), low = n.node(), m = n.node();
    n.C (from, top, 330.0e-12); n.pot (top, w, j, 250.0e3, k.treble); n.R (from, s, 150.0e3); n.C (s, j, 0.1e-6); n.C (s, m, 0.01e-6); n.R (m, 0, 250.0e3 * audioTaper (k.mid) + 20.0); n.R (j, low, 500.0e3 * audioTaper (k.bass) + 20.0); n.C (j, low, 0.001e-6); n.R (low, 0, 9800.0); return w;
}
inline int secondTone (thebumblebeeamp::Net& n, int from, const Knobs& k)
{
    const int top = n.node(), w = n.node(), s = n.node(), j = n.node(), m = n.node();
    n.C (from, top, 330.0e-12); n.pot (top, w, j, 250.0e3, k.treble2); n.R (from, s, 33.0e3); n.C (s, j, 0.022e-6); n.C (s, m, 0.022e-6); n.R (j, m, 1.0e6 * k.bass2 + 20.0); n.R (m, 0, 20.0e3 * k.mid2 + 20.0); return w;
}

class Channel
{
public:
    double heat = 0.0;
    static constexpr double level[Voices] = { 0.00624, 0.00136, 0.00384, 0.000993, 0.00383 };
    static constexpr double powerLevel[3][Voices] = { { 0, 0, 0, 0, 0 }, { 0.0425, 0.0100, 0.0261, 0.00669, 0.0295 }, { 0.0326, 0.00743, 0.0199, 0.00507, 0.0295 } };
    static int powerOf (const Params& p) { return p.power != PreampOnly && p.model == Meadow ? (int) Watts100 : p.power; }        // the Meadow always plays all four tubes
    bool fits (const Params& p) const { return p.model == model && powerOf (p) == power; }
    void prepare (double osRate, const Params& p)
    {
        dt = 1.0 / osRate; model = p.model; power = powerOf (p); now = p.knobs; rebuild(); settle(); older = 0.0; slope = -2.0;
        if (power != PreampOnly) house.prepare (dt, model == Meadow, power == Watts100 ? 2 : 1, now.presence);
    }
    void glide (const Params& p, double k)
    {
        const auto& to = p.knobs; bool tone = now.bright != to.bright || now.deep != to.deep || now.jazz != to.jazz || now.lift != to.lift, filter = now.low != to.low || now.high != to.high, drive = false, master = now.bright != to.bright, presence = false;
        now.bright = to.bright; now.deep = to.deep; now.jazz = to.jazz; now.lift = to.lift; now.low = to.low; now.high = to.high;
        auto go = [k] (double& at, double want, bool& moved) { const double d = want - at; if (std::abs (d) <= 0.0) return; at = std::abs (d) < 1.0e-4 ? want : at + d * k; moved = true; };
        go (now.volume, to.volume, tone); go (now.treble, to.treble, tone); go (now.mid, to.mid, tone); go (now.bass, to.bass, tone); go (now.trim, to.trim, filter); go (now.drive, to.drive, drive);
        go (now.ratio, to.ratio, master); go (now.master, to.master, master); go (now.treble2, to.treble2, master); go (now.mid2, to.mid2, master); go (now.bass2, to.bass2, master); go (now.presence, to.presence, presence);
        if (tone) redo (0);
        if (filter && last > 1) redo (1);
        if (drive && isDrive (model)) redo (2);
        if (master) redo (last - 1);
        if (presence && power != PreampOnly) house.setPresence (now.presence);
    }

    double process (double x)
    {
        double v = x, ohms = model == Clean97 || model == Drive97 ? 22.0e3 : 33.0e3; for (int i = 0; i < tubes; ++i) v = pass (i, v, ohms);
        if (is84 (model))                                                    // 40M and 0.05 uF from the second plate back to its own grid
        {
            const double at = plateNow (1) - gridTwo; if (idle0) loopCap = at; loop = (at - loopCap) / 40.0e6; loopCap += loop * dt / 0.05e-6;
        }
        else if (model == Meadow)
        {
            // 100k and 0.1 uF from the second plate to the foot of the first cathode: 100 ohms to ground
            { const double at = plateNow (1); if (idle0) loopCap = at; const double i = (at - loopCap) / 100.0e3; loopCap += i * dt / 0.1e-6; link[0].foot = 100.0 * (link[0].stage.i + i); }
            double ig = 0.0; auto& l = link[2]; const double g = thebumblebeeamp::gridVolts (pair.first.dev, v, ohms, pair.first.k.volts, ig); link[1].into = -ig; link[1].net.finish (-link[1].stage.i, 0.0, -ig); heat = std::max (heat, std::abs (g) / 2.5);
            l.net.listen(); pair.run (g, 348.8, 100.0e3, l.net.openDrive (0.0, l.into), l.net.driveOhms());
            // and 470k with 0.22 uF from the follower to the foot of the second
            { if (idle0) loopCap2 = pair.vk; const double i = (pair.vk - loopCap2) / 470.0e3; loopCap2 += i * dt / 0.22e-6; link[1].foot = 100.0 * (link[1].stage.i + i); }
            v = l.net.tapVolts (pair.i2, 0.0); ohms = l.net.tapOhms();
        }

        z.listen(); double ig = 0.0; const double A = z.openDrive(), B = z.openOut (0.0), ZA = z.driveOhms(), ZB = z.outOhms(), ZAB = z.betweenOhms();
        const double g = thebumblebeeamp::gridVolts (pi.dev, v + pi.rest, ohms, pi.tail * (pi.ia + pi.ib), ig) - pi.rest;
        { auto& l = link[(size_t) last - 1]; l.into = -ig; l.net.finish (model == Meadow ? pair.i2 : -l.stage.i, 0.0, -ig); }
        auto lower = [&] { return tapC() - restC; }; auto upper = [&] { return z.tapBVolts (-pi.ia, -pi.ib) - restB; }; double out;
        if (power == PreampOnly || idle0) { pi.run (g, A, B, ZA, ZB, ZAB); if (idle0) { restB = z.tapBVolts (-pi.ia, -pi.ib); restC = tapC(); pi.settle(); } out = (lower() - upper()) * level[model]; }
        else                                                                 // the feedback closes the loop within one sample: find the speaker volts that agree with themselves
        {
            const double wasA = pi.ia, wasB = pi.ib; bool again = false; auto miss = [&] (double u) { if (again) { pi.wasA = pi.ia; pi.wasB = pi.ib; } again = true; pi.run (g, A, B, ZA, ZB, ZAB, house.feedback (u)); return house.volts (lower(), upper()) - u; };
            double u = 2.0 * house.last() - older, e = miss (u); older = house.last();
            for (int n = 0; n < 12 && std::abs (e) > 1.0e-5; ++n) { const double next = u - e / slope, e2 = miss (next); if (std::abs (next - u) > 1.0e-7) slope = std::clamp ((e2 - e) / (next - u), -30.0, -0.9); u = next; e = e2; }
            pi.wasA = wasA; pi.wasB = wasB; const double push = lower(), pull = upper(); house.finish (u); out = u * powerLevel[power][model]; heat = std::max ({ heat, push / 47.0, pull / 47.0 });
        }
        z.finish (-pi.ia, -pi.ib); heat = std::max (heat, std::abs (g) / 2.0); return out;
    }
    int stages() const { return tubes; }
    struct Idle { double plate, cathode; };
    Idle idle (int stage) const { if (stage >= tubes) return { pair.vp, pair.first.k.volts }; const auto& l = link[(size_t) stage]; return { l.volts - l.stage.i * l.load, l.stage.k.volts + l.foot }; }
    Idle inverter (bool second) const { return { railZ - (second ? pi.ib * loadB : pi.ia * loadA), pi.tail * (pi.ia + pi.ib) }; }
    const PowerPair& powerStage() const { return house; }

private:
    static constexpr double grid = 100.0e-12;                                // what a stage's grid weighs with its plate swinging
    struct Link { thebumblebeeamp::Net net; thebumblebeeamp::Stage stage; double into = 0.0, bias = 1.0, volts = 300.0, load = 100.0e3, foot = 0.0; };
    double pass (int i, double v, double& ohms)
    {
        auto& l = link[(size_t) i]; double ig = 0.0; const bool back = i == 1 && is84 (model); if (back) v += ohms * loop;
        const double g = thebumblebeeamp::gridVolts (l.stage.dev, v, ohms, l.stage.k.volts + l.foot, ig); if (i == 1) gridTwo = g;
        if (i > 0) { auto& p = link[(size_t) i - 1]; p.into = -ig + (back ? loop : 0.0); p.net.finish (-p.stage.i, 0.0, p.into); }
        heat = std::max (heat, std::abs (g) / l.bias); l.net.listen(); l.stage.run (g - l.foot, l.net.openDrive (0.0, l.into) - l.foot, l.net.driveOhms());
        ohms = l.net.tapOhms(); return l.net.tapVolts (-l.stage.i, 0.0);
    }
    double plateNow (int i) const { const auto& l = link[(size_t) i]; return l.net.openDrive (0.0, l.into) - l.net.driveOhms() * l.stage.i; }
    double tapC() const { return z.port (4) - z.ohms (4, 0) * pi.ia - z.ohms (4, 1) * pi.ib; }
    void redo (int i) { build (i); link[(size_t) i].net.solve (dt); }

    void rebuild()
    {
        link = {}; pi = {}; pair = {}; restB = restC = loop = loopCap = loopCap2 = gridTwo = 0.0; auto tube = [this] (int i, double volts, double load, double k, double c) { auto& l = link[(size_t) i]; l.volts = volts; l.load = load; l.stage.k.set (k, c); };
        if (is84 (model)) { tube (0, 300, 100.0e3, 1500, 10.0e-6); tube (1, 300, 100.0e3, 1500, 10.0e-6); tube (2, 312, 100.0e3, 1500, 4.7e-6); tube (3, 312, 100.0e3, 1500, 4.7e-6); railZ = 420; loadA = 112.5e3; loadB = 122.5e3; }
        else if (model != Meadow) { tube (0, 323, 220.0e3, 3300, 5.0e-6); tube (1, 323, 150.0e3, 3300, 5.0e-6); tube (2, 361, 180.0e3, 2700, 5.0e-6); tube (3, 361, 120.0e3, 1800, 1.0e-6); railZ = 433; loadA = 91.0e3; loadB = 110.0e3; }
        else
        {
            for (int i : { 0, 1 }) { tube (i, 344, 100.0e3, 1500, 5.0e-6); link[(size_t) i].stage.dev = tube5751(); } pair.first.k.set (1000, 1.0e-6); pair.supply = 348.8; pair.first.i = 1.4e-3; railZ = 415; loadA = 108.75e3; loadB = 116.25e3;
        }
        tubes = isDrive (model) ? 4 : 2; last = model == Meadow ? 3 : tubes; pi.tail = model == Meadow ? 19.1e3 : 25.2e3; pi.junction = pi.tail - 820.0;
        pi.ia = pi.ib = pi.wasA = pi.wasB = 0.6e-3; for (int i = 0; i < last; ++i) { build (i); link[(size_t) i].stage.i = link[(size_t) i].stage.before = 0.6e-3; } buildLast();
    }
    void build (int i)
    {
        auto& l = link[(size_t) i]; auto& n = l.net; n.clear(); const int p = n.node(); int g = 0; if (model != Meadow || i < 2) n.supply (p, l.volts, l.load);
        auto toInverter = [&n] (int from, double farads) { const int o = n.node(); n.C (from, o, farads); n.R (o, 0, 1.0e6); n.C (o, 0, 60.0e-12); return o; };
        if (i == 0)
        {
            if (model == Meadow)
            {
                int bw = 0; const int w = meadowTone (n, p, now, bw), v = n.node(), d = n.node(); g = n.node(); n.pot (w, v, 0, 1.0e6, audioTaper (now.volume)); n.C (w, v, now.bright ? 250.0e-12 : 1.0e-15);
                n.R (bw, d, now.deep ? 540.0e3 : 1.0e12); n.C (d, v, 0.01e-6); n.R (d, v, 1.0e6); n.R (v, g, 68.0e3); n.C (g, 0, 80.0e-12);
            }
            else
            {
                const bool old = is84 (model); const int w = old ? hiveTone (n, p, now) : laterTone (n, p, now), v = n.node(); g = n.node(); n.pot (w, v, 0, 1.0e6, audioTaper (now.volume)); n.C (w, v, now.bright ? 300.0e-12 : 1.0e-15);
                n.R (v, g, 220.0e3); n.C (v, g, old ? 500.0e-12 : 390.0e-12); n.C (g, 0, grid);
            }
        }
        else if (model == Meadow && i == 1)                                  // the two stepped filters
        {
            static constexpr double caps[7] = { 150.0e-12, 330.0e-12, 1000.0e-12, 2400.0e-12, 5100.0e-12, 0.01e-6, 0.01e-6 }, ladder[7] = { 39.0e3, 68.0e3, 100.0e3, 180.0e3, 270.0e3, 390.0e3, 0.0 };
            const int a = n.node(), h = n.node(), low = n.node(), pick = n.node(), foot = n.node(), back = n.node(), step = std::clamp (now.high, 0, 6); g = n.node(); double above = 0.0, all = 0.0; for (int k = 0; k < 6; ++k) { all += ladder[k]; if (k < 6 - now.low) above += ladder[k]; }
            n.C (p, a, 0.01e-6); n.R (a, low, 100.0e3); n.C (a, h, 0.001e-6); n.R (low, h, 470.0e3); n.C (h, 0, 0.003e-6); n.R (h, g, step == 6 ? 100.0 : 820.0e3); n.C (h, g, caps[(size_t) step]); n.R (g, 0, 100.0e3);
            n.C (low, foot, 0.01e-6); n.R (low, pick, above + 20.0); n.R (pick, foot, all - above + 20.0); n.R (foot, 0, 12.0e3); n.R (pick, g, 270.0e3); n.C (p, back, 0.1e-6); n.R (back, 0, 100.0e3); n.C (g, 0, grid);
        }
        else if (model == Meadow)                                            // the follower, the reverb's idle follower beside it, the Master and its Accent (Bright) capacitor
        {
            const int x = n.node(), top = n.node(), m = n.node(), back = n.node(); n.R (p, 0, 100.0e3); n.R (p, x, 220.0e3); n.R (x, 0, 220.6e3); n.C (x, top, 0.01e-6); n.pot (top, m, 0, 1.0e6, audioTaper (now.master)); n.R (p, back, 470.0e3); n.C (back, 0, 0.22e-6); g = toInverter (m, 0.02e-6);
        }
        else if (isDrive (model) && i == 1)
        {
            const int o = n.node(), a = n.node(), t = n.node(); g = n.node(); n.C (p, o, is84 (model) ? 0.05e-6 : 0.047e-6); n.R (o, a, is84 (model) ? 120.0e3 : 100.0e3); n.pot (a, t, 0, is84 (model) ? 350.0e3 : 100.0e3, now.trim); n.R (t, g, 68.0e3); n.C (g, 0, grid);
        }
        else if (isDrive (model) && i == 2)
        {
            const int o = n.node(), a = n.node(), d = n.node(); g = n.node(); if (is84 (model)) n.C (p, 0, 270.0e-12); n.C (p, o, is84 (model) ? 0.01e-6 : 0.0022e-6); n.R (o, a, 100.0e3); n.pot (a, d, 0, 250.0e3, audioTaper (now.drive)); n.R (d, g, 180.0e3); n.C (g, 0, grid);
        }
        else if (model == Drive97) { const int w = secondTone (n, p, now), m = n.node(); n.pot (w, m, 0, 1.0e6, audioTaper (now.master)); g = toInverter (m, 0.01e-6); }
        else                                                                 // the Master, with the Ratio in front of it on the '84's drive
        {
            const int o = n.node(), m = n.node(); int top = o; const bool ratio = model == Drive84; n.C (p, o, ratio ? 0.005e-6 : is84 (model) ? 0.05e-6 : 0.047e-6);
            if (ratio) { const int a = n.node(); top = n.node(); n.C (p, 0, 270.0e-12); n.R (o, a, 150.0e3); n.pot (a, top, 0, 100.0e3, now.ratio); }
            n.pot (top, m, 0, 1.0e6, audioTaper (now.master)); if (is84 (model)) n.C (top, m, 15.0e-12); g = toInverter (m, is84 (model) ? 0.02e-6 : 0.01e-6);
        }
        n.drive = n.out = p; n.tap = n.tapB = n.tapC = g;
    }
    void buildLast()
    {
        z.clear(); const int pa = z.node(), pb = z.node(), la = z.node(), lb = z.node(); z.supply (pa, railZ, loadA); z.supply (pb, railZ, loadB); const bool m = model == Meadow; z.C (pa, pb, m ? 68.0e-12 : 1.0e-15);
        for (auto [q, l] : { std::pair<int, int> { pa, la }, { pb, lb } }) { z.C (q, l, 0.1e-6); z.R (l, 0, m ? 1.0e6 : 220.0e3); z.C (l, 0, m ? 15.0e-12 : 100.0e-12); }
        z.drive = pa; z.out = pb; z.tap = z.tapB = la; z.tapC = lb;
    }
    void solve (double step) { for (int i = 0; i < last; ++i) { link[(size_t) i].net.solve (step); link[(size_t) i].stage.step (step); } pair.first.step (step); z.solve (step); }
    void settle()
    {
        for (auto& l : link) { l.net.startSettling(); l.stage.k.startSettling(); } pair.first.k.startSettling(); z.startSettling();
        idle0 = true; solve (0.0); for (int i = 0; i < 300; ++i) process (0.0); idle0 = false; solve (dt);
        for (int i = 0; i < last; ++i) { auto& l = link[(size_t) i]; l.net.startRunning(); l.stage.k.startRunning(); l.bias = std::max (0.5, l.stage.k.volts); } pair.first.k.startRunning(); z.startRunning(); restB = restC = 0.0; heat = 0.0;
    }
    int model = Drive84, power = PreampOnly, tubes = 4, last = 4; Knobs now; bool idle0 = false;
    double dt = 1.0 / 192000, restB = 0, restC = 0, older = 0, slope = -2, loop = 0, loopCap = 0, loopCap2 = 0, gridTwo = 0, railZ = 420, loadA = 112.5e3, loadB = 122.5e3;
    std::array<Link, 4> link; thebumblebeeamp::Follower pair; thebumblebeeamp::Net z; thebumblebeeamp::Inverter pi; PowerPair house;
};
using Engine = thebumblebeeamp::Engine<Channel, Params>;
}
