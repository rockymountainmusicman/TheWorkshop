// TheCommander: static curve, compression of a loud tone, expansion of a quiet one, mix and transparency.
#include "CommanderDsp.h"
#include <cstdio>
#include <vector>
using namespace cmdr;
static int fails = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++fails; }

static double runTone (const Params& p, double ampDb, double* grOut = nullptr)
{
    Compander c; c.prepare (48000.0); c.update (p);
    const double a = dbToGain (ampDb);
    double peak = 0;
    for (int i = 0; i < 96000; ++i)
    {
        float l = (float) (a * std::sin (2 * pi * 1000.0 * i / 48000.0)), r = l;
        c.process (l, r);
        if (i > 72000) peak = std::max (peak, (double) std::abs (l));
    }
    if (grOut) *grOut = c.lastGrDb();
    return gainToDb (peak);
}

int main()
{
    Params p; p.colour = 0.0;
    check (std::abs (gainComputer (p, -40.0)) < 1e-9, "below threshold: no change");
    check (std::abs (gainComputer (p, -18.0 + 20.0) + 15.0) < 1e-9, "4:1, 20 dB over: -15 dB", gainComputer (p, 2.0));
    Params e = p; e.mode = expand;
    check (std::abs (gainComputer (e, -60.0) + 10.0) < 1e-9, "1:2 expander, 10 dB under: -10 dB", gainComputer (e, -60.0));
    check (gainComputer (e, -10.0) == 0.0, "expander leaves loud parts alone");

    const double quiet = runTone (p, -40.0);
    check (std::abs (quiet + 40.0) < 0.1, "quiet tone untouched in compress mode", quiet);
    double gr = 0;
    const double loud = runTone (p, -2.0, &gr);
    check (loud < -8.0 && gr < -8.0, "loud tone compressed (peak dB)", loud);

    Params cp = p; cp.mode = compand;
    const double exq = runTone (cp, -62.0);
    check (exq < -70.0, "compand: very quiet tone pushed down", exq);

    Params m = p; m.mix = 0.0;
    const double dry = runTone (m, -2.0);
    check (std::abs (dry + 2.0) < 0.05, "mix 0 = dry", dry);

    Params all = p; all.ratio = kNumRatios - 1;
    const double slam = runTone (all, -2.0);
    check (slam < loud, "ALL squeezes harder than 4:1", slam);

    std::printf (fails == 0 ? "All TheCommander checks passed\n" : "Some TheCommander checks failed\n");
    return fails == 0 ? 0 : 1;
}
