// Tests for Source/dsp/Adaa.h: the antiderivatives are right, aliasing drops (to about the level of 4x oversampling
// or better), the linear response is flat, and LinearMatch nulls against a Shaper in its linear region.
#include "../Source/dsp/Adaa.h"
#include "AliasProbe.h"
#include <cstdio>
#include <cstdlib>

using namespace ufx::adaa;
static int failures = 0;
#define CHECK(c, ...) do { if (! (c)) { ++failures; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

template <class C> static void checkAntiderivatives (const C& c, const char* name, double range, double tolerance = 1e-6)
{
    double worst1 = 0, worst2 = 0;
    for (double x = -range; x <= range; x += range / 397.0)
    {
        const double h = 1e-4;
        worst1 = std::max (worst1, std::abs ((c.F1 (x + h) - c.F1 (x - h)) / (2 * h) - c.f (x)));
        worst2 = std::max (worst2, std::abs ((c.F2 (x + h) - c.F2 (x - h)) / (2 * h) - c.F1 (x)) / (1.0 + std::abs (c.F1 (x))));
    }
    CHECK (worst1 < tolerance && worst2 < tolerance, "%s antiderivatives off: %g %g", name, worst1, worst2);
}

static double gainAt (double hz, std::function<double (double)> proc, double fs = 48000.0)
{
    double re = 0, im = 0;      // correlate with the input frequency over whole cycles (exact for any phase)
    const int n = 48000;
    for (int i = 0; i < 2 * n; ++i)
    {
        const double y = proc (1e-3 * std::sin (2 * kTestPi * hz * i / fs));
        if (i >= n) { re += y * std::cos (2 * kTestPi * hz * i / fs); im += y * std::sin (2 * kTestPi * hz * i / fs); }
    }
    return 20 * std::log10 (2.0 * std::sqrt (re * re + im * im) / n / 1e-3);
}

int main()
{
    // ---- antiderivatives
    checkAntiderivatives (Tanh {}, "Tanh", 30);
    checkAntiderivatives (SoftLimit { 4.5 }, "SoftLimit", 40);
    checkAntiderivatives (AsymSoftLimit { 2.0, 3.0 }, "AsymSoftLimit", 30);
    checkAntiderivatives (KneeLimit { 1.6, 0.8 }, "KneeLimit", 10);
    checkAntiderivatives (PolyColour {}, "PolyColour", 5, 1e-5);
    checkAntiderivatives (Square {}, "Square", 5, 1e-5);
    checkAntiderivatives (HardClip {}, "HardClip", 5, 1e-5);
    checkAntiderivatives (TanhResidual { 1.6 }, "TanhResidual", 10);

    TableCurve tanhTable; tanhTable.build ([] (double x) { return std::tanh (x); });
    TableRef tr { &tanhTable };
    checkAntiderivatives (tr, "TableCurve(tanh)", 60);
    double worstF2 = 0;
    for (double x = -70; x <= 70; x += 0.0137) worstF2 = std::max (worstF2, std::abs (tr.F2 (x) - logCoshIntegral (x)));
    CHECK (worstF2 < 1e-9, "table F2 differs from the closed form by %g", worstF2);

    // ---- aliasing: tanh at three drives and three pitches. Reference numbers for 4x oversampling with a steep
    // linear-phase FIR (measured in the same probe): -32.5/-29.6/-25.1 dB at drive 30 for 2/5/10 kHz.
    std::printf ("%-8s %-6s %10s %10s %10s %14s %14s\n", "f0", "drive", "naive", "ADAA2", "table", "naive <16k", "ADAA2 <16k");
    for (int bin : { 2729, 6829, 13649 })
        for (double drive : { 3.0, 10.0, 30.0 })
        {
            auto naive = aliasprobe::measure ([&] (double x) { return std::tanh (drive * x); }, bin, 0.9);
            Shaper<Tanh> s; s.reset();
            auto ad = aliasprobe::measure ([&] (double x) { return s.process (drive * x); }, bin, 0.9);
            Shaper<Tanh> s16; s16.reset();      // the same, counting only aliases below 16 kHz (the audible part)
            auto ad16 = aliasprobe::measure ([&] (double x) { return s16.process (drive * x); }, bin, 0.9, 16, 16000.0);
            auto nv16 = aliasprobe::measure ([&] (double x) { return std::tanh (drive * x); }, bin, 0.9, 16, 16000.0);
            Shaper<TableRef> t; t.curve = tr; t.reset();
            auto at = aliasprobe::measure ([&] (double x) { return t.process (drive * x); }, bin, 0.9);
            std::printf ("%-8.0f %-6.0f %10.1f %10.1f %10.1f %14.1f %14.1f\n", bin * 48000.0 / 65536, drive, naive.aliasDb, ad.aliasDb, at.aliasDb, nv16.aliasDb, ad16.aliasDb);
            CHECK (ad.aliasDb < naive.aliasDb - 6.0, "ADAA did not reduce aliasing enough (%g vs %g)", ad.aliasDb, naive.aliasDb);
            CHECK (std::abs (at.aliasDb - ad.aliasDb) < 1.5 || at.aliasDb < -90, "table ADAA differs from closed form (%g vs %g)", at.aliasDb, ad.aliasDb);
            if (drive >= 10) CHECK (ad16.aliasDb < -29.0, "audible aliasing at drive %g, %d: %g dB", drive, bin, ad16.aliasDb);
        }

    // ---- diode pair (TheHorseman / TheKing style): table from the Newton solver
    {
        DiodePairSolver d; d.R = 1e3; d.Is = 5e-6; d.vf = d.vr = 1.3 * 0.02585;
        TableCurve dt; dt.build (d, 64.0, 0.05);
        checkAntiderivatives (TableRef { &dt }, "TableCurve(diodes)", 8, 1e-5);
        auto naive = aliasprobe::measure ([&] (double x) { return d (8.0 * x); }, 6829, 0.9);
        Shaper<TableRef> s; s.curve.table = &dt; s.reset();
        auto ad = aliasprobe::measure ([&] (double x) { return s.process (8.0 * x); }, 6829, 0.9);
        std::printf ("diode clipper, 5 kHz:   naive %6.1f dB   ADAA2 %6.1f dB\n", naive.aliasDb, ad.aliasDb);
        CHECK (ad.aliasDb < naive.aliasDb - 10.0, "diode ADAA %g vs naive %g", ad.aliasDb, naive.aliasDb);
    }

    // ---- linear region: flat, and LinearMatch nulls against it
    for (double hz : { 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 20000.0 })
    {
        Shaper<Tanh> s; s.reset();
        const double g = gainAt (hz, [&] (double x) { return s.process (x); });
        CHECK (std::abs (g) < 0.01, "linear gain at %g Hz is %g dB", hz, g);
        Shaper<Tanh> s2; s2.reset(); LinearMatch m; m.reset();
        double err = 0, ref = 0;
        for (int i = 0; i < 48000; ++i)
        {
            const double x = 1e-3 * std::sin (2 * kTestPi * hz * i / 48000.0);
            const double a = s2.process (x), b = m.process (x);
            if (i > 1000) { err = std::max (err, std::abs (a - b)); ref = std::max (ref, std::abs (a)); }
        }
        CHECK (20 * std::log10 (err / ref + 1e-30) < -80, "LinearMatch null at %g Hz only %g dB", hz, 20 * std::log10 (err / ref));
    }

    // ---- no blow-ups: silence, DC, steps, a held value, a knob moving
    {
        Shaper<SoftLimit> s; s.curve.L = 4.5; s.reset();
        double worst = 0;
        for (int i = 0; i < 20000; ++i)
        {
            const double x = (i < 5000 ? 0.0 : i < 8000 ? 3.0 : i < 8001 ? -40.0 : (i % 2 ? 1e-9 : 0.0)) + (i > 12000 ? 20.0 * std::sin (i * 0.3) : 0.0);
            if (i % 64 == 0) { s.curve.L = 4.5 + std::sin (i * 0.001); s.curveChanged(); }
            const double y = s.process (x);
            CHECK (std::isfinite (y), "not finite at %d", i);
            worst = std::max (worst, std::abs (y));
        }
        CHECK (worst < 8.0, "overshoot %g", worst);
    }

    std::printf (failures ? "%d FAILED\n" : "all Adaa tests passed\n", failures);
    return failures ? 1 : 0;
}
