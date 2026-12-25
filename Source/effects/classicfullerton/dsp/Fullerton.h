#pragma once
// Classic Fullerton: the preamps of eight American amps, 1946 to 1965, solved from their circuits. JUCE-free.
// Each is two gain stages with the amp's own tone and volume circuit between them; the two big tweeds have a cathode follower and its
// tone circuit after that. The output is what each amp sends to its power stage. "Fetzer" puts a J201 JFET on 9 volts in every
// tube socket, biased by the Fetzer Valve's rules, with the same tone circuits around it: an amp in a pedal.
#include "TweedTone.h"

namespace fullerton
{
enum Model { Wood46, Champ55, Wide55, Small57, Big58, Four58, Black64, Twin65, Models };
using classicfullertonamp::KickOff; using classicfullertonamp::KickBoost; using classicfullertonamp::KickPush;

struct Params
{
    int model = Small57; bool fetzer = false; tweedtone::Knobs knobs;
    int kick = KickOff; double kickDb = 10.0, input = 1.0; bool lowJack = false;
};

struct Spec
{
    classicfullertonamp::Device v1, v2; double supply = 250, plate1 = 100.0e3, plate2 = 100.0e3, k1 = 1500, c1 = 25.0e-6, k2 = 1500, c2 = 25.0e-6, follower = 0; bool feedback = false; double level = 1.0;
};

inline Spec spec (int model, bool fetzer)
{
    // output level: a picked guitar comes out about as loud as it went in, with every amp at its starting knobs (see tests)
    static constexpr double tubeLevel[Models] = { 0.00541, 0.00809, 0.00435, 0.0061, 0.137, 0.0524, 0.0416, 0.0474 }, fetzerLevel[Models] = { 0.0879, 0.358, 0.198, 0.246, 2.78, 2.016, 3.56, 5.02 };
    Spec s; s.v1 = s.v2 = classicfullertonamp::tube12AX7();
    switch (model)
    {
        case Wood46:  s.v1 = classicfullertonamp::tube6SC7(); s.v2 = classicfullertonamp::tube6N7(); s.supply = 175; s.plate1 = 250.0e3; s.plate2 = 120.0e3; s.k1 = 3000; s.c1 = 5.0e-6; s.k2 = 10000; s.c2 = 5.0e-6; break;   // halves of shared cathodes
        case Champ55: s.supply = 260; s.k2 = 1.0 / (1.0 / 1500.0 + 1.0 / 22000.0); s.c2 = 0.0; break;
        case Small57: s.k2 = 1.0 / (1.0 / 1500.0 + 1.0 / 22000.0); s.c2 = 0.0; break;           // no capacitor on the second cathode; the 22k goes to the speaker
        case Wide55:  s.v1 = classicfullertonamp::tube12AY7(); s.k1 = 1640; s.c1 = 12.5e-6; break;               // half of a shared 820 ohms and 25 uF
        case Big58:   s.v1 = classicfullertonamp::tube12AY7(); s.k1 = 1640; s.c1 = 12.5e-6; s.supply = 280; s.follower = 100.0e3; s.feedback = true; break;
        case Four58:  s.v1 = classicfullertonamp::tube12AY7(); s.k1 = 1640; s.c1 = 125.0e-6; s.k2 = 820; s.c2 = 0.0; s.supply = 325; s.follower = 100.0e3; break;
        case Black64: s.supply = 280; s.k2 = 1640; s.c2 = 12.5e-6; break;
        default:      s.supply = 410; s.k2 = 1640; s.c2 = 12.5e-6; break;
    }
    s.level = tubeLevel[model];
    if (fetzer)
    {
        s.supply = 9.0; s.v1 = s.v2 = classicfullertonamp::fetzerJ201(); s.plate1 = s.plate2 = classicfullertonamp::fetzerDrain (s.v1, s.supply);
        s.k1 = s.k2 = classicfullertonamp::fetzerSource (s.v1); s.c1 = s.c2 = 0.0; if (s.follower > 0) s.follower = 47.0e3; s.level = fetzerLevel[model];
    }
    return s;
}

class Channel
{
public:
    void prepare (double osRate, const Params& p) { dt = 1.0 / osRate; model = p.model; fetzer = p.fetzer; low = p.lowJack; now = p.knobs; rebuild(); settle(); }

    bool fits (const Params& p) const { return model == p.model && fetzer == p.fetzer; }         // still the same amp

    // move the knobs a little towards where they should be; returns true while they are still moving
    void glide (const Params& p, double k)
    {
        bool moved = now.bright != p.knobs.bright; now.bright = p.knobs.bright; low = p.lowJack;
        auto go = [&] (double& at, double to) { const double d = to - at; if (std::abs (d) <= 0.0) return; at = std::abs (d) < 1.0e-4 ? to : at + d * k; moved = true; };
        go (now.volume, p.knobs.volume); go (now.treble, p.knobs.treble); go (now.middle, p.knobs.middle); go (now.bass, p.knobs.bass);
        if (moved) { build(); solve (dt); }
    }

    double process (double x)                               // volts in, output level out
    {
        // both 68k in parallel at jack 1; at jack 2 they halve the signal and act as 34k just the same. The 1946 amp's jack 1 is its microphone
        // input, straight to the grid, and jack 2 the instrument input, through a pair of 75k
        const double g1 = classicfullertonamp::gridVolts (first.dev, low ? 0.5 * x : x, model != Wood46 ? 34.0e3 : low ? 37.5e3 : 5.0e3, first.k.volts, ig1);
        a.listen(); const double i1 = first.run (g1, a.openDrive (into2), a.driveOhms());
        const double fb = s.feedback ? tapNow / 4.7e6 : 0.0; double ig = 0.0;
        const double g2 = classicfullertonamp::gridVolts (second().dev, a.openOut (-i1, fb), a.outOhms(), second().k.volts, ig); into2 = fb - ig; a.finish (-i1, into2);
        heat = std::max ({ heat, std::abs (g1) / bias1, std::abs (g2) / bias2 });
        b.listen(); double out;
        if (s.follower > 0)
        {
            pair.run (g2, s.supply, s.plate2, b.openDrive(), b.driveOhms());
            out = b.openOut (pair.i2); tapNow = b.tapVolts (pair.i2, 0.0); b.finish (pair.i2, 0.0);
        }
        else { const double i2 = last.run (g2, b.openDrive(), b.driveOhms()); out = b.openOut (-i2); b.finish (-i2, 0.0); }
        return out * s.level;
    }

    int model = 0; bool fetzer = false; double heat = 0.0;
    struct Idle { double plate1, cathode1, plate2, cathode2, follower; };
    Idle idle() const { return { s.supply - first.i * s.plate1, first.k.volts, s.supply - (s.follower > 0 ? (s.supply - pair.vp) / s.plate2 : last.i) * s.plate2, (s.follower > 0 ? pair.first.k.volts : last.k.volts), pair.vk }; }
    const Spec& parts() const { return s; }

private:
    classicfullertonamp::Stage& second() { return s.follower > 0 ? pair.first : last; }

    void rebuild()
    {
        s = spec (model, fetzer); first = {}; last = {}; pair = {};
        first.dev = s.v1; first.k.set (s.k1, s.c1); second().dev = s.v2; second().k.set (s.k2, s.c2);
        pair.second = s.v2; pair.supply = s.supply; pair.vp = pair.vk = pair.wasP = pair.wasK = 0.65 * s.supply; into2 = tapNow = 0.0; build();
    }
    void build()
    {
        a.clear(); const int p1 = a.node(); a.supply (p1, s.supply, s.plate1); int g = 0;
        switch (model)
        {
            case Wood46:  g = tweedtone::woodVolume (a, p1, now); break;
            case Champ55: g = tweedtone::champVolume (a, p1, now); break;
            case Small57: g = tweedtone::smallTweed (a, p1, now); break;
            case Wide55:  g = tweedtone::wideTweed (a, p1, now); break;
            case Big58:   g = tweedtone::bigTweedVolume (a, p1, now); a.R (g, 0, 4.7e6); break;
            case Four58:  g = tweedtone::bigTweedVolume (a, p1, now); break;
            default:      g = tweedtone::blackface (a, p1, now, model == Twin65); break;
        }
        a.drive = p1; a.out = a.tap = g;
        a.C (g, 0, second().dev.stray + second().dev.miller * (s.v2.jfet ? 6.0 : model == Wood46 ? 28.0 : s.c2 > 0 ? 61.0 : 38.0));      // the tube's own capacitance, grown by its gain

        b.clear(); const int p2 = b.node(); b.drive = p2;
        if (s.follower > 0) { b.R (p2, 0, s.follower); int tap = 0; if (model == Big58) { b.out = tweedtone::bigTweedTone (b, p2, now, tap); b.tap = tap; } else { b.out = b.tap = tweedtone::fourTenTone (b, p2, now); b.R (b.out, 0, 2.0e6); } b.C (b.out, 0, 110.0e-12); }
        else
        {
            b.supply (p2, s.supply, s.plate2); const int o = b.node(); b.out = b.tap = o;
            if (model == Wood46) { b.C (p2, o, 0.05e-6); b.R (o, 0, 260.0e3); b.out = b.tap = tweedtone::woodTone (b, o, now); }
            else if (model == Small57 || model == Champ55) { b.C (p2, o, 0.02e-6); b.R (o, 0, 220.0e3); }
            else if (model == Wide55) { b.C (p2, o, 0.02e-6); b.R (o, 0, 1.0e6); }
            else { const int m = b.node(); b.C (p2, m, 0.047e-6); b.R (m, o, 220.0e3); b.R (o, 0, 1.0e6); }
        }
    }
    void solve (double step) { a.solve (step); b.solve (step); first.step (step); second().step (step); }
    void settle()                                           // find where everything idles, then start from there without a thump
    {
        a.startSettling(); b.startSettling(); first.k.startSettling(); second().k.startSettling(); solve (0.0);
        bias1 = bias2 = 1.0; for (int i = 0; i < 40; ++i) process (0.0);
        solve (dt); a.startRunning(); b.startRunning(); first.k.startRunning(); second().k.startRunning();
        bias1 = std::max (0.1, first.k.volts); bias2 = std::max (0.1, second().k.volts); heat = 0.0;
    }

    Spec s; tweedtone::Knobs now; bool low = false; double dt = 1.0 / 192000, into2 = 0, ig1 = 0, tapNow = 0, bias1 = 1, bias2 = 1;
    classicfullertonamp::Net a, b; classicfullertonamp::Stage first, last; classicfullertonamp::Follower pair;
};

using Engine = classicfullertonamp::Engine<Channel, Params>;
}
