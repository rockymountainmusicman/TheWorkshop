#pragma once
// Classic Petaluma: two many-voiced amps from northern California, solved from their circuits. JUCE-free.
//   Depot '07       two channels with two voices each (Clean, Crunch, Blues, Burn), a one-knob Contour, and power tubes that switch from 50 W to one tube in Class A
//   River Town '90  Rhythm 1, Rhythm 2 and a Lead with two more tube stages, then the five-band graphic equalizer
// The output is what the power tubes would get, without the feedback from the speaker. With the Depot's power on, it goes on through them (PowerHouse.h).
// Reverb, the effects loops and the River Town's power stage are left out. Part values: the factory drawings of 1992 and 2007. Pot tapers are printed for the Depot only.
#include "GraphicEq.h"
#include "PowerHouse.h"

namespace petaluma
{
using classicpetalumaamp::KickOff; using classicpetalumaamp::KickBoost; using classicpetalumaamp::KickPush;
enum Voice { Clean, Crunch, Blues, Burn, Rhythm1, Rhythm2, Lead, Voices };
enum Power { PreampOnly, ClassA5, Watts50 };
inline bool isDepot (int voice) { return voice <= Burn; }
struct Knobs { double gain = 0.5, treble = 0.5, mid = 0.5, bass = 0.5, master = 0.5, drive = 0.5, contour = 0.5; std::array<double, 5> band { 0.5, 0.5, 0.5, 0.5, 0.5 }; bool eq = false, fat = false, bright = false; };
struct Params { int model = Crunch; Knobs knobs; int power = PreampOnly; int kick = KickOff; double kickDb = 10.0, input = 1.0; };

// The tone controls every voice shares: treble, bass and middle fed through one slope resistor. Returns the treble wiper.
inline int toneStack (classicpetalumaamp::Net& n, int from, double trebleCap, double slope, double bassCap, double midCap, double bassOhms, double midOhms, double treble, double bass, double mid, int* foot = nullptr, int* head = nullptr)
{
    const int top = n.node(), wiper = n.node(), s = n.node(), j = n.node(), m = n.node();
    n.C (from, top, trebleCap); n.R (from, s, slope); n.C (s, j, bassCap); n.C (s, m, midCap); n.pot (top, wiper, j, 250.0e3, treble); n.R (j, m, bassOhms * bass + 20.0); n.R (m, 0, midOhms * mid + 20.0);
    if (foot) { *foot = j; }
    if (head) { *head = top; }
    return wiper;
}

class Channel
{
public:
    double heat = 0.0;
    static constexpr double level[Voices] = { 0.00089, 0.00083, 0.00065, 0.00037, 0.00057, 0.00041, 0.00028 }, rail[2] = { 314, 388 };
    static constexpr double powerLevel[3][4] = { { 0, 0, 0, 0 }, { 0.00828, 0.00870, 0.00703, 0.00447 }, { 0.00286, 0.00287, 0.00228, 0.00136 } };
    static int powerOf (const Params& p) { return isDepot (p.model) ? p.power : (int) PreampOnly; }
    bool fits (const Params& p) const { return p.model == model && powerOf (p) == power; }
    void prepare (double osRate, const Params& p)
    {
        dt = 1.0 / osRate; model = p.model; power = powerOf (p); now = p.knobs; eqIn = now.eq ? 1.0 : 0.0; rebuild(); settle(); older = 0.0; slope = -2.0;
        if (power != PreampOnly) house.prepare (dt, power == ClassA5, model == Crunch || model == Burn ? 33.0e3 : 55.0e3);
    }
    void glide (const Params& p, double k)
    {
        const auto& to = p.knobs; bool tone = now.fat != to.fat || now.bright != to.bright, curve = false; now.fat = to.fat; now.bright = to.bright; now.eq = to.eq;
        auto go = [k] (double& at, double want, bool& moved) { const double d = want - at; if (std::abs (d) <= 0.0) return; at = std::abs (d) < 1.0e-4 ? want : at + d * k; moved = true; };
        bool gain = tone, master = false, drive = tone; go (now.gain, to.gain, gain); go (now.treble, to.treble, tone); go (now.mid, to.mid, tone); go (now.bass, to.bass, tone); go (now.master, to.master, master); go (now.drive, to.drive, drive);
        go (now.contour, to.contour, curve); for (size_t i = 0; i < 5; ++i) go (now.band[i], to.band[i], curve); go (eqIn, to.eq ? 1.0 : 0.0, curve);
        if (tone || gain) { redo (0); redo (1); }
        if (model == Lead && drive) { redo (1); link[3].stage.k = brighten (link[3].stage.k); }
        if (master) { redo (masterAt); }
        if (curve) { buildEq(); }
    }

    double process (double x)
    {
        double v = x, ohms = 10.0e3;
        if (model == Clean) { const double y = padB0 * x + padB1 * padX - padA1 * padY; padX = x; padY = y; v = y; ohms = 200.0e3; }      // the clean voice alone listens through 1.5M and 1M
        for (int i = 0; i < before; ++i) v = pass (i, v, ohms);
        v = clip (v); v = clip (eq.run (v)); { const double y = blockK * (blockY + v - blockX); blockX = v; blockY = y; v = y; }
        if (isDepot (model)) { ohms = 470.0; v = pass (before, v * 0.99, ohms); } else { v *= 100.0 / 122.0; ohms = 18.0e3; }

        z.listen(); double ig = 0.0; const double lift = isDepot (model) ? below : 0.0, A = z.openDrive() + lift, B = z.openOut (0.0) + lift, ZA = z.driveOhms(), ZB = z.outOhms(), ZAB = z.betweenOhms();
        const double g = classicpetalumaamp::gridVolts (pi.dev, v + pi.rest, ohms, pi.tail * (pi.ia + pi.ib), ig) - pi.rest; if (isDepot (model)) link[(size_t) before].into = -ig;
        auto lower = [&] { return tapC() - restC; }; auto upper = [&] { return z.tapBVolts (-pi.ia, -pi.ib) - restB; };
        double out;
        if (power == PreampOnly || idle0) { pi.run (g, A, B, ZA, ZB, ZAB); if (idle0) { restB = z.tapBVolts (-pi.ia, -pi.ib); restC = tapC(); if (! isDepot (model)) pi.settle(); } out = (lower() - upper()) * level[model]; }
        else                                                                 // the feedback closes the loop within one sample: find the speaker volts that agree with themselves
        {
            const double wasA = pi.ia, wasB = pi.ib; bool again = false; auto miss = [&] (double u) { if (again) { pi.wasA = pi.ia; pi.wasB = pi.ib; } again = true; pi.run (g, A, B, ZA, ZB, ZAB, house.feedback (u)); return house.volts (lower(), upper()) - u; };
            double u = 2.0 * house.last() - older, e = miss (u); older = house.last();
            for (int n = 0; n < 12 && std::abs (e) > 1.0e-5; ++n) { const double next = u - e / slope, e2 = miss (next); if (std::abs (next - u) > 1.0e-7) slope = std::clamp ((e2 - e) / (next - u), -30.0, -0.9); u = next; e = e2; }
            pi.wasA = wasA; pi.wasB = wasB; const double push = lower(), pull = upper(); house.finish (u); out = u * powerLevel[power][model]; heat = std::max ({ heat, push / 44.0, power == Watts50 ? pull / 44.0 : 0.0 });
        }
        z.finish (-pi.ia, -pi.ib); heat = std::max (heat, std::abs (g) / 2.0); return out;
    }
    int stages() const { return isDepot (model) ? before + 1 : before; }
    struct Idle { double plate, cathode; };
    Idle idle (int stage) const { const auto& l = link[(size_t) stage]; return { l.volts - l.stage.i * l.load, l.stage.k.volts }; }
    Idle inverter (bool second) const { const double v = isDepot (model) ? 314.0 : 388.0; return { v - (second ? pi.ib * (isDepot (model) ? 120.0e3 : 91.0e3) : pi.ia * 82.0e3), pi.tail * (pi.ia + pi.ib) - (isDepot (model) ? below : 0.0) }; }
    const PowerHouse& powerStage() const { return house; }

private:
    static constexpr double below = 17.4, grid = 94.0e-12;                   // the Depot's inverter hangs from a negative supply; grid: what a stage's grid weighs with its plate swinging
    struct Link { classicpetalumaamp::Net net; classicpetalumaamp::Stage stage; double into = 0.0, bias = 1.0, volts = 314.0, load = 100.0e3; };
    double pass (int i, double v, double& ohms)
    {
        auto& l = link[(size_t) i]; double ig = 0.0; const double g = classicpetalumaamp::gridVolts (l.stage.dev, v, ohms, l.stage.k.volts, ig);
        if (i > 0 && i != before) { auto& p = link[(size_t) i - 1]; p.into = -ig; p.net.finish (-p.stage.i, 0.0, p.into); }
        heat = std::max (heat, std::abs (g) / l.bias); l.net.listen(); l.stage.run (g, l.net.openDrive (0.0, l.into), l.net.driveOhms());
        if (i >= before - 1) l.net.finish (-l.stage.i, 0.0, i == before ? l.into : 0.0);                     // these two feed something that has its answer already
        ohms = l.net.tapOhms(); return tapNow (l);
    }
    double tapC() const { return z.port (4) - z.ohms (4, 0) * pi.ia - z.ohms (4, 1) * pi.ib; }
    static double tapNow (const Link& l) { return l.net.tapVolts (-l.stage.i, 0.0); }
    double clip (double v) const                                             // the equalizer's transistors run on 12 V in one amp and 30 V in the other
    {
        const double up = isDepot (model) ? 4.0 : 18.0, down = isDepot (model) ? 7.0 : 10.0, m = v >= 0.0 ? up : down, a = std::abs (v), knee = 0.8 * m; if (a <= knee) return v;
        const double y = knee + (m - knee) * std::tanh ((a - knee) / (m - knee)); return v >= 0.0 ? y : -y;
    }
    classicpetalumaamp::Cathode brighten (classicpetalumaamp::Cathode k) const { k.set (3300, 0.22e-6, now.bright ? 0.0 : 22.0e3); k.step (dt); return k; }
    void redo (int i) { build (i); link[(size_t) i].net.solve (dt); }

    void rebuild()
    {
        for (auto& l : link) { l = {}; l.volts = isDepot (model) ? 314.0 : 388.0; } auto k = [this] (int i, double r, double c, double series = 0.0) { link[(size_t) i].stage.k.set (r, c, series); };
        pi = {}; padX = padY = blockX = blockY = 0.0; restB = restC = 0.0; eq.reset();
        if (isDepot (model))
        {
            const double raised = 1.0 / (1.0 / 39.0e3 + 1.0 / 5600.0); int i = 0; if (model != Clean) k (i++, model == Blues ? 39.0e3 : raised, 0.0);
            k (i++, 1500, 3.3e-6); k (i++, 1500, model == Clean || model == Crunch ? 1.0e-6 : 0.47e-6); k (i++, 1500, model == Crunch || model == Burn ? 0.15e-6 : 0.0); before = i; masterAt = i - 1; k (i, 1500, 0.22e-6); link[(size_t) i].load = 220.0e3;
            pi.tail = 15.0e3; pi.rest = below; const double y1 = 1.0 / 1.5e6, y2 = 1.0e-6, c1 = 2 * 180.0e-12 / dt, c2 = 2 * (500.0e-12 + grid) / dt, a0 = y1 + y2 + c1 + c2; padB0 = (y1 + c1) / a0; padB1 = (y1 - c1) / a0; padA1 = (y1 + y2 - c1 - c2) / a0;
        }
        else
        {
            k (0, 1500, model == Rhythm2 ? 2.67e-6 : 0.47e-6); link[0].volts = 372.0; link[0].load = 150.0e3; k (1, 1500, 15.0e-6); link[1].volts = 372.0; int i = 2;
            if (model == Lead) { k (2, 1500, 2.2e-6); link[2].load = 82.0e3; k (3, 3300, 0.22e-6, now.bright ? 0.0 : 22.0e3); link[3].load = 270.0e3; i = 4; }
            if (model == Rhythm1) k (i, 1500, 15.0e-6, 22.0e3); else k (i, 1500, model == Rhythm2 ? 17.2e-6 : 2.2e-6);
            masterAt = i; k (i + 1, 1000, 15.0e-6); link[(size_t) i + 1].load = 120.0e3; before = i + 2; pi.tail = 27.27e3; pi.junction = 26.8e3;
        }
        pi.ia = pi.ib = pi.wasA = pi.wasB = 0.6e-3; for (int i = 0; i < stages(); ++i) { build (i); link[(size_t) i].stage.i = link[(size_t) i].stage.before = 0.6e-3; } buildLast(); buildEq();
        blockK = 1.0 / (1.0 + dt * (isDepot (model) ? 1.0 / (1.0e-6 * 15.0e3) : 1.0 / (0.05e-6 * 122.0e3)));
    }
    void build (int i)
    {
        auto& l = link[(size_t) i]; auto& n = l.net; n.clear(); const int p = n.node(); int g = 0; n.supply (p, l.volts, l.load); using classicpetalumaamp::audioTaper;
        const double gain = audioTaper (now.gain);
        if (isDepot (model))
        {
            const int from = model == Clean ? i + 1 : i; const bool second = model == Blues || model == Burn, hot = model == Crunch || model == Burn;
            if (from == 0)                                                    // the added gain stage and its Gain knob
            {
                const int top = n.node(); g = n.node(); n.C (p, top, second ? 0.001e-6 : 0.005e-6); n.pot (top, g, 0, 1.0e6, gain); if (! second) { const int idleKnob = n.node(); n.C (p, idleKnob, 0.001e-6); n.R (idleKnob, 0, 1.0e6); }
                n.R (g, 0, 600.0e3); n.C (g, 0, 680.0e-12 + grid);
            }
            else if (from == 1)                                               // the tone controls
            {
                const double cap = hot ? 500.0e-12 : 250.0e-12;
                if (second) { const int w = toneStack (n, p, cap, 47.0e3, 0.02e-6, 0.02e-6, 1.0e6, 25.0e3, now.treble, audioTaper (now.bass), now.mid); g = n.node(); n.R (w, g, 150.0e3); n.R (g, 0, 680.0e3); }
                else
                {
                    const int w = toneStack (n, p, cap, 100.0e3, 0.1e-6, 0.047e-6, 100.0e3, 25.0e3, audioTaper (now.treble), audioTaper (now.bass), now.mid); g = n.node(); const int soft = n.node();
                    if (model == Clean) { n.pot (w, g, 0, 1.0e6, gain); n.C (w, g, 120.0e-12); } else { n.C (w, g, 500.0e-12); n.R (w, g, 475.0e3); n.R (g, 0, 1.0e6); }
                    n.C (g, soft, 0.005e-6); n.R (soft, 0, 330.0e3);
                }
                n.C (g, 0, grid);
            }
            else if (from == 2) { const int o = n.node(); g = n.node(); if (! second) n.C (p, 0, 0.001e-6); n.C (p, o, second ? 0.02e-6 : 0.047e-6); n.R (o, 0, 470.0e3); n.R (o, g, 220.0e3); n.R (g, 0, 1.0e6); n.C (g, 0, 47.0e-12 + grid); }
            else if (from == 3)                                               // the channel's Master, with the other channel's beside it
            {
                const int o = n.node(), a = n.node(), m = n.node(), w = n.node(); g = n.node(); n.C (p, o, 0.02e-6); n.R (o, a, 220.0e3); if (model == Crunch) n.R (a, 0, 15.0e3); n.R (a, 0, 560.0e3); n.R (a, m, 475.0e3); n.R (m, 0, 250.0e3);
                n.pot (m, w, 0, 250.0e3, second ? audioTaper (now.master) : now.master); n.C (w, g, 0.01e-6); n.R (g, 0, 320.0e3);
            }
            else { const int o = n.node(), m = n.node(); g = n.node(); n.C (p, 0, 250.0e-12); n.C (p, o, 0.047e-6); n.R (o, 0, 625.0e3); n.R (o, m, 390.0e3); n.R (m, 0, 50.0e3); n.C (m, g, 0.02e-6); n.R (g, 0, 1.0e6); n.C (g, 0, 70.0e-12); }
        }
        else
        {
            const int late = i - masterAt;
            if (i == 0)
            {
                int j = 0, top = 0; const bool two = model == Rhythm2; int w = toneStack (n, p, now.fat ? 1000.0e-12 : 250.0e-12, 100.0e3, 0.1e-6, 0.047e-6, 250.0e3, 10.0e3, two ? 0.5 : audioTaper (now.treble), audioTaper (now.bass), now.mid, &j, &top);
                if (two) { const int w2 = n.node(), low = n.node(); n.pot (top, w2, low, 250.0e3, audioTaper (now.treble)); n.R (low, j, 68.0e3); n.R (w, 0, 1.0e6); w = w2; }
                g = n.node(); n.pot (w, g, 0, 1.0e6, gain); if (model == Rhythm1) { n.R (g, 0, 470.0e3); n.C (w, g, now.bright ? 120.0e-12 : 1.0e-15); }
                if (model != Lead) { const int other = n.node(); n.R (p, other, 110.0e3); n.C (other, 0, 0.1e-6); } n.C (g, 0, grid);          // the lead's tone controls stay on this plate too
            }
            else if (i == 1)
            {
                const int o = n.node(); g = n.node(); n.C (p, o, 0.047e-6); n.R (o, 0, 100.0e3);
                if (model == Rhythm1) { n.R (o, g, 3.3e6); n.C (o, g, 20.0e-12); n.R (g, 0, 680.0e3); n.C (g, 0, 47.0e-12 + grid); } else if (model == Rhythm2) { n.R (o, g, 100.0); n.C (g, 0, 47.0e-12 + grid); }
                else { const int top = n.node(); n.R (o, top, 680.0e3); n.pot (top, g, 0, 1.0e6, audioTaper (now.drive)); n.R (g, 0, 470.0e3); n.C (g, 0, 120.0e-12 + grid); }
            }
            else if (late < 0 && i == 2) { const int o = n.node(); g = n.node(); n.C (p, o, 0.02e-6); n.R (o, g, 270.0e3); n.R (g, 0, 68.0e3); n.C (g, 0, 0.001e-6 + grid); }
            else if (late < 0) { const int o = n.node(); g = n.node(); n.C (p, 0, 500.0e-12); n.C (p, o, 0.047e-6); n.R (o, g, 220.0e3); n.C (o, g, 250.0e-12); n.R (g, 0, 87.0e3); n.C (g, 0, 547.0e-12 + grid); }
            else if (late == 0)
            {
                const int o = n.node(), a = n.node(), b = n.node(); g = n.node(); const double master = 100.0e3 * audioTaper (now.master) + 20.0; n.C (p, o, 0.047e-6); n.R (o, a, 47.0e3); n.R (a, 0, 690.0e3); n.R (a, b, 150.0e3);
                if (model == Rhythm1) n.R (b, 0, master); else { n.R (a, 0, master); n.R (b, 0, 4700.0); } n.R (b, g, 3300.0); n.R (g, 0, 47.0e3); n.C (g, 0, grid);
            }
            else { const int o = n.node(), a = n.node(); g = n.node(); n.C (p, o, 0.047e-6); n.R (o, a, 22.0e3); n.R (a, 0, 250.0e3); n.C (a, g, 0.01e-6); n.R (g, 0, 320.0e3); }
        }
        n.drive = n.out = p; n.tap = n.tapB = n.tapC = g;
    }
    void buildEq()
    {
        if (isDepot (model))                                                  // Contour: one knob brings in a fixed curve
        {
            static const Band bands[4] = { { 1.0, 1.0, 3.3e-6, 41.0e3, 1000 }, { 1.0, 0.22, 0.22e-6, 1200, 56.0e3 }, { 1.0, 0.068, 0.15e-6, 38.73e3, 1000 }, { 1.0, 0.033, 0.033e-6, 32.43e3, 6800 } };
            const double pot = 10.0e3 * (1.0 - classicpetalumaamp::audioTaper (now.contour)) + 20.0, in = 1.0e-6 + eqIn; eq.set (bands, 4, 1.0 / (1.0e-4 + in / pot), dt);
        }
        else
        {
            static const double parts[5][3] = { { 470, 1.0, 3.3e-6 }, { 470, 0.39, 0.47e-6 }, { 470, 0.22, 0.22e-6 }, { 1000, 0.068, 0.15e-6 }, { 1000, 0.033, 0.033e-6 } }; Band b[5];
            for (size_t k = 0; k < 5; ++k) b[k] = { parts[k][0], parts[k][1], parts[k][2], 50.0e3 * now.band[k] + 20.0, 50.0e3 * (1.0 - now.band[k]) + 20.0 };
            eq.set (b, 5, 47.0e3 * std::pow (100.0 / 47.0e3, eqIn), dt);      // the switch is a lamp and a light-sensitive resistor, taken as 100 ohms when lit
        }
    }
    void buildLast()
    {
        const bool depot = isDepot (model); z.clear(); const int pa = z.node(), pb = z.node(), la = z.node(), lb = z.node(); z.supply (pa, depot ? 314 : 388, 82.0e3); z.supply (pb, depot ? 314 : 388, depot ? 120.0e3 : 91.0e3); z.C (pa, pb, depot ? 75.0e-12 : 250.0e-12);
        for (auto [q, l] : { std::pair<int, int> { pa, la }, { pb, lb } }) { z.C (q, l, depot ? 0.047e-6 : 0.1e-6); z.R (l, 0, depot ? 330.0e3 : 200.0e3); z.C (l, 0, 65.0e-12); }
        z.drive = pa; z.out = pb; z.tap = z.tapB = la; z.tapC = lb;
    }
    void solve (double step) { for (int i = 0; i < stages(); ++i) { link[(size_t) i].net.solve (step); link[(size_t) i].stage.step (step); } z.solve (step); }
    void settle()
    {
        for (auto& l : link) { l.net.startSettling(); l.stage.k.startSettling(); } z.startSettling();
        idle0 = true; solve (0.0); for (int i = 0; i < 200; ++i) process (0.0); idle0 = false; solve (dt);
        for (int i = 0; i < stages(); ++i) { auto& l = link[(size_t) i]; l.net.startRunning(); l.stage.k.startRunning(); l.bias = std::max (0.5, l.stage.k.volts); } z.startRunning(); restB = restC = 0.0; padX = padY = blockX = blockY = 0.0; eq.reset(); heat = 0.0;
    }
    int model = Crunch, power = PreampOnly, before = 3, masterAt = 3; Knobs now; bool idle0 = false; double dt = 1.0 / 192000, eqIn = 0, padB0 = 0, padB1 = 0, padA1 = 0, padX = 0, padY = 0, blockK = 1, blockX = 0, blockY = 0, restB = 0, restC = 0, older = 0, slope = -2;
    std::array<Link, 6> link; classicpetalumaamp::Net z; classicpetalumaamp::Inverter pi; GraphicEq eq; PowerHouse house;
};
using Engine = classicpetalumaamp::Engine<Channel, Params>;
}
