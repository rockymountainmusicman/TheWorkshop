#include "WydeDsp.h"
#include <cstdio>
#include <vector>
using namespace wyde;
static int fails = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s %s (%.5f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++fails; }

static const double fs = 48000.0;
static const size_t N = 96000;

static void makeStereo (std::vector<float>& L, std::vector<float>& R, double fl, double fr, double ampL, double ampR)
{
    L.resize (N); R.resize (N);
    for (size_t i = 0; i < N; ++i)
    {
        L[i] = (float) (ampL * std::sin (2 * pi * fl * (double) i / fs));
        R[i] = (float) (ampR * std::sin (2 * pi * fr * (double) i / fs + 0.7));
    }
}
static void run (const Params& p, std::vector<float>& L, std::vector<float>& R)
{
    Widener w; w.prepare (fs); w.update (p);
    for (size_t i = 0; i < N; ++i) w.processSample (L[i], R[i]);
}
static double rmsRange (const std::vector<float>& x, size_t a)
{
    double s = 0; for (size_t i = a; i < x.size(); ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (x.size() - a));
}

int main()
{
    std::vector<float> L, R, L0, R0;

    // 100 % width and no other processing is transparent
    Params id; id.width = 100;
    makeStereo (L0, R0, 300, 440, 0.4, 0.3); L = L0; R = R0; run (id, L, R);
    double e = 0; for (size_t i = 0; i < N; ++i) e = std::max (e, (double) std::max (std::abs (L[i] - L0[i]), std::abs (R[i] - R0[i])));
    check (e < 1e-6, "100% width is transparent", e);

    // width 0 is mono
    Params w0; w0.width = 0; L = L0; R = R0; run (w0, L, R);
    e = 0; for (size_t i = 0; i < N; ++i) e = std::max (e, (double) std::abs (L[i] - R[i]));
    check (e < 1e-6, "0% width is mono", e);

    // mono-sum invariance: whatever happens to the side, (L+R) is unchanged
    Params wide; wide.width = 200; wide.sideDb = 6; wide.bassMonoHz = 200; wide.airDb = 6; wide.spread = 100;
    L = L0; R = R0; run (wide, L, R);
    e = 0; for (size_t i = 0; i < N; ++i) e = std::max (e, (double) std::abs ((L[i] + R[i]) - (L0[i] + R0[i])));
    check (e < 1e-5, "mono sum untouched by every side control", e);

    // width 200 doubles the side level
    makeStereo (L0, R0, 500, 500, 0.5, 0.5);
    for (size_t i = 0; i < N; ++i) R0[i] = -L0[i];            // pure side
    Params w2; w2.width = 200; L = L0; R = R0; run (w2, L, R);
    check (std::abs (rmsRange (L, 4800) / rmsRange (L0, 4800) - 2.0) < 0.01, "200% width doubles the side", rmsRange (L, 4800) / rmsRange (L0, 4800));

    // bass mono: a 40 Hz side signal is removed by a 150 Hz crossover, a 2 kHz side signal is kept
    for (double f : { 40.0, 2000.0 })
    {
        makeStereo (L0, R0, f, f, 0.5, 0.5);
        for (size_t i = 0; i < N; ++i) { R0[i] = -L0[i]; }
        Params bm; bm.width = 100; bm.bassMonoHz = 150; L = L0; R = R0; run (bm, L, R);
        const double ratio = rmsRange (L, 24000) / rmsRange (L0, 24000);
        if (f < 100) check (ratio < 0.03, "bass mono removes 40 Hz side", ratio);
        else check (std::abs (ratio - 1.0) < 0.02, "bass mono keeps 2 kHz side", ratio);
    }

    // spread: a side signal keeps about the same level (within 3 dB) and the mid is untouched
    makeStereo (L0, R0, 1500, 1500, 0.5, 0.5); for (size_t i = 0; i < N; ++i) R0[i] = -L0[i];
    Params sp; sp.width = 100; sp.spread = 100; L = L0; R = R0; run (sp, L, R);
    const double db = 20 * std::log10 (rmsRange (L, 24000) / rmsRange (L0, 24000));
    check (std::abs (db) < 3.0, "spread keeps side level", db);

    // correlation meter: identical channels -> +1, inverted -> -1, wide decorrelated -> well below 1
    Correlation c; for (size_t i = 0; i < N; ++i) c.push ((float) std::sin (0.05 * (double) i), (float) std::sin (0.05 * (double) i));
    check (c.value() > 0.999, "correlation +1 for mono", c.value());
    c.reset(); for (size_t i = 0; i < N; ++i) c.push ((float) std::sin (0.05 * (double) i), -(float) std::sin (0.05 * (double) i));
    check (c.value() < -0.999, "correlation -1 for inverted", c.value());

    // stability with extreme settings on noise
    Params ex; ex.width = 200; ex.sideDb = 12; ex.midDb = 12; ex.bassMonoHz = 500; ex.airDb = 9; ex.spread = 100; ex.outDb = 0;
    unsigned s = 7; L.assign (N, 0); R.assign (N, 0);
    for (size_t i = 0; i < N; ++i) { s = s * 1664525u + 1013904223u; L[i] = ((float) (s >> 8) / 8388608.0f - 1.0f) * 0.2f; s = s * 1664525u + 1013904223u; R[i] = ((float) (s >> 8) / 8388608.0f - 1.0f) * 0.2f; }
    run (ex, L, R);
    double mx = 0; bool fin = true; for (size_t i = 0; i < N; ++i) { mx = std::max (mx, (double) std::abs (L[i])); fin = fin && std::isfinite (L[i]) && std::isfinite (R[i]); }
    check (fin && mx < 5.0, "extremes stable", mx);

    std::printf (fails ? "FAILED\n" : "All DSP checks passed\n");
    return fails;
}
