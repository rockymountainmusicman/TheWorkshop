// GateKeeper: static curve, gating, hysteresis, hold, lookahead, expander, ducker, link, sidechain filter, external key, mix.
#include "GateDsp.h"
#include <cstdio>
#include <vector>
using namespace gk;
static int fails = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++fails; }

constexpr double fs = 48000.0;
static double sine (double ampDb, double hz, int i) { return dbToGain (ampDb) * std::sin (2 * pi * hz * i / fs); }

// Runs a tone through the gate for `secs` and returns the output peak (dB) over the last 0.1 s.
static double runTone (Gate& g, double ampDb, double secs, double hz = 1000.0, int* counter = nullptr)
{
    const int n = (int) (secs * fs);
    double peak = 0;
    int start = counter ? *counter : 0;
    for (int i = 0; i < n; ++i)
    {
        float l = (float) sine (ampDb, hz, start + i), r = l;
        g.process (l, r, l, r);
        if (i > n - (int) (0.1 * fs)) peak = std::max (peak, (double) std::abs (l));
    }
    if (counter) *counter += n;
    return gainToDb (peak);
}

int main()
{
    Params p;   // Classic, -40 dB threshold, 4 dB hysteresis, range -inf, hold 20 ms, release 120 ms
    {
        Gate g; g.update (p); g.prepare (fs);
        check (g.staticReduction (-30.0, false) == 0.0, "static: over the threshold, open");
        check (g.staticReduction (-50.0, false) == 100.0, "static: under the threshold, closed (-inf)");
        Params k = p; k.kneeDb = 12.0; g.update (k);
        const double mid = g.staticReduction (-40.0, false);
        check (mid > 40.0 && mid < 60.0, "static: knee is half way at the threshold", mid);
        Params e = p; e.mode = expander; e.ratio = 3.0; e.rangeDb = 60.0; g.update (e);
        check (std::abs (g.staticReduction (-50.0, false) - 20.0) < 1e-9, "expander 1:3, 10 dB under: -20 dB", g.staticReduction (-50.0, false));
        check (g.staticReduction (-90.0, false) == 60.0, "expander stops at Range");
    }
    {
        Gate g; g.update (p); g.prepare (fs);
        const double loud = runTone (g, -20.0, 0.5);
        check (std::abs (loud + 20.0) < 0.05, "tone over the threshold passes untouched", loud);
        const double quiet = runTone (g, -50.0, 1.0);
        check (quiet < -130.0, "tone under the threshold is silenced", quiet);
    }
    {   // hysteresis: -42 dB is under the -40 threshold but over the -44 close point
        Gate g; g.update (p); g.prepare (fs);
        int t = 0;
        runTone (g, -42.0, 0.5, 1000.0, &t);
        check (g.lastReductionDb() > 90.0, "hysteresis: -42 dB does not open a closed gate", g.lastReductionDb());
        runTone (g, -30.0, 0.3, 1000.0, &t);
        const double stay = runTone (g, -42.0, 0.5, 1000.0, &t);
        check (std::abs (stay + 42.0) < 0.1, "hysteresis: -42 dB keeps an open gate open", stay);
        Params h = p; h.hysteresisDb = 0.0; g.update (h);
        const double shut = runTone (g, -42.0, 1.0, 1000.0, &t);
        check (shut < -100.0, "no hysteresis: -42 dB closes it", shut);
    }
    {   // hold: after the tone stops, the gain stays up for Hold, then releases
        Params h = p; h.holdMs = 100.0; h.releaseMs = 10.0; h.mode = classic;
        Gate g; g.update (h); g.prepare (fs);
        runTone (g, -20.0, 0.3);
        int i = 0;
        double redAt50 = 0, redAt200 = 0;
        for (; i < (int) (0.3 * fs); ++i)
        {
            float l = 0, r = 0; g.process (l, r, l, r);
            if (i == (int) (0.05 * fs)) redAt50 = g.lastReductionDb();
            if (i == (int) (0.20 * fs)) redAt200 = g.lastReductionDb();
        }
        check (redAt50 < 0.01, "hold: still open 50 ms after the tone (hold 100 ms)", redAt50);
        check (redAt200 > 90.0, "hold: closed 200 ms after the tone", redAt200);
    }
    {   // lookahead: a burst after silence comes through whole when the gate looks ahead
        auto burstLoss = [] (double laMs)
        {
            Params q; q.attackMs = 1.0; q.lookaheadMs = laMs;
            Gate g; g.update (q); g.prepare (fs);
            const int lat = g.latencySamples(), onset = 4800;
            double inE = 0, outE = 0;
            std::vector<float> out;
            for (int i = 0; i < onset + 2400 + lat; ++i)
            {
                float x = i >= onset && i < onset + 2400 ? (float) sine (-12.0, 200.0, i - onset) : 0.0f, l = x, r = x;
                g.process (l, r, x, x);
                out.push_back (l);
            }
            for (int i = 0; i < 240; ++i)   // the first 5 ms of the burst
            {
                inE += std::pow (sine (-12.0, 200.0, i), 2);
                outE += std::pow (out[(size_t) (onset + lat + i)], 2);
            }
            return std::make_pair (10.0 * std::log10 (outE / inE), lat);
        };
        const auto [noLa, lat0] = burstLoss (0.0);
        const auto [withLa, lat5] = burstLoss (5.0);
        check (lat0 == 0 && lat5 == 240, "lookahead: 5 ms = 240 samples of latency", lat5);
        check (noLa < -0.5, "no lookahead: the attack of the burst is softened", noLa);
        check (withLa > -0.1, "5 ms lookahead: the attack comes through whole", withLa);
    }
    {   // expander, in time: a tone 10 dB under at 1:2 settles 10 dB down
        Params e = p; e.mode = expander; e.ratio = 2.0; e.rangeDb = 40.0; e.hysteresisDb = 0.0;
        Gate g; g.update (e); g.prepare (fs);
        const double out = runTone (g, -50.0, 1.5);
        check (std::abs (out + 60.0) < 0.5, "expander: -50 dB in, -60 dB out", out);
    }
    {   // ducker: an external key over the threshold turns the music down by Range
        Params d = p; d.mode = ducker; d.rangeDb = 12.0; d.attackMs = 5.0; d.releaseMs = 50.0;
        Gate g; g.update (d); g.prepare (fs);
        double pk = 0;
        for (int i = 0; i < (int) fs; ++i)
        {
            float l = (float) sine (-20.0, 300.0, i), r = l;
            g.process (l, r, 0.0f, 0.0f);   // silent key
            if (i > (int) (0.8 * fs)) pk = std::max (pk, (double) std::abs (l));
        }
        check (std::abs (gainToDb (pk) + 20.0) < 0.05, "ducker: silent key, music untouched", gainToDb (pk));
        pk = 0;
        for (int i = 0; i < (int) fs; ++i)
        {
            float l = (float) sine (-20.0, 300.0, i), r = l;
            const float key = (float) sine (-10.0, 1000.0, i);
            g.process (l, r, key, key);
            if (i > (int) (0.8 * fs)) pk = std::max (pk, (double) std::abs (l));
        }
        check (std::abs (gainToDb (pk) + 32.0) < 0.1, "ducker: loud key, music down 12 dB", gainToDb (pk));
    }
    {   // stereo link: loud left, quiet right
        auto rightOut = [] (double link)
        {
            Params q; q.link = link;
            Gate g; g.update (q); g.prepare (fs);
            double pk = 0;
            for (int i = 0; i < (int) fs; ++i)
            {
                float l = (float) sine (-10.0, 1000.0, i), r = (float) sine (-60.0, 1000.0, i);
                g.process (l, r, l, r);
                if (i > (int) (0.8 * fs)) pk = std::max (pk, (double) std::abs (r));
            }
            return gainToDb (pk);
        };
        const double linked = rightOut (1.0), unlinked = rightOut (0.0);
        check (std::abs (linked + 60.0) < 0.1, "link 100%: the quiet side opens with the loud one", linked);
        check (unlinked < -130.0, "link 0%: the quiet side gates on its own", unlinked);
    }
    {   // sidechain HPF: a loud 50 Hz tone does not open the gate once the key is high-passed at 1 kHz
        Params q = p; q.scHpfHz = 1000.0; q.holdMs = 0.0;
        Gate g; g.update (q); g.prepare (fs);
        const double out = runTone (g, -30.0, 1.0, 50.0);
        check (out < -100.0, "SC HPF 1 kHz: 50 Hz at -30 dB stays gated", out);
        Params q2 = p;
        Gate g2; g2.update (q2); g2.prepare (fs);
        const double open = runTone (g2, -30.0, 1.0, 50.0);
        check (std::abs (open + 30.0) < 0.2, "no SC HPF: 50 Hz at -30 dB opens it", open);
    }
    {   // mix 0 = the dry signal; listen = the key
        Params q = p; q.mix = 0.0;
        Gate g; g.update (q); g.prepare (fs);
        const double dry = runTone (g, -60.0, 0.5);
        check (std::abs (dry + 60.0) < 0.05, "mix 0%: dry signal, even when closed", dry);
        Params ls = p; ls.listen = true;
        Gate g2; g2.update (ls); g2.prepare (fs);
        const double key = runTone (g2, -60.0, 0.5);
        check (std::abs (key + 60.0) < 0.05, "listen: hear the key even when the gate is closed", key);
    }
    {   // silence and denormals: no NaN, no blow-up
        Params q = p; q.mode = smooth; q.scHpfHz = 80.0; q.scLpfHz = 8000.0; q.lookaheadMs = 10.0;
        Gate g; g.update (q); g.prepare (96000.0);
        bool finite = true;
        for (int i = 0; i < 96000; ++i) { float l = 1e-30f, r = -1e-30f; g.process (l, r, l, r); finite = finite && std::isfinite (l) && std::isfinite (r); }
        check (finite, "silence at 96 kHz with 10 ms lookahead stays finite");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
