// JUCE-free sanity checks for the Steward VU meter and leveler.
#include "LevelRider.h"
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } } while (0)

static const double fs = 48000.0;
using namespace steward;

// deterministic noise
static double noise()
{
    static unsigned s = 12345u;
    s = s * 1664525u + 1013904223u;
    return ((double) (s >> 8) / 8388608.0) - 1.0;      // -1..1
}

// white-ish noise scaled to a given RMS (in dBFS), shaped a little so it is not pure white
static double musicLike (double rmsDb)
{
    static double lp = 0.0;
    const double n = noise();
    lp += (n - lp) * 0.3;
    return (0.6 * n + 0.4 * lp * 1.5) * dbToLin (rmsDb) * 1.7;
}

static double sine (int i, double f, double ampLin) { return ampLin * std::sin (2.0 * pi * f * i / fs); }

int main()
{
    // 1. VU ballistics: 99% at ~300 ms, small overshoot, calibrated to 0 VU
    {
        VuMeter m; m.prepare (fs);
        const double ref = -18.0;
        const double amp = dbToLin (ref) * std::sqrt (2.0);          // sine whose RMS is the reference
        double at300 = 0, peak = -99, at10 = 0, at3000 = 0;
        for (int i = 0; i < (int) (3.0 * fs); ++i)
        {
            const double v = VuMeter::toVu (m.process (std::abs (sine (i, 1000.0, amp))), ref);
            if (i == (int) (0.010 * fs)) at10 = v;
            if (i == (int) (0.300 * fs)) at300 = v;
            if (i > (int) (0.2 * fs)) peak = std::max (peak, v);
            at3000 = v;
        }
        std::printf ("VU: 10 ms %.1f, 300 ms %.2f, max %.2f, 3 s %.3f\n", at10, at300, peak, at3000);
        CHECK (std::abs (at3000) < 0.1, "reads 0 VU for a sine at the reference level");
        CHECK (at300 > -0.4 && at300 < 0.05, "about 99% (-0.09 dB) after 300 ms");
        CHECK (peak > 0.05 && peak < 0.3, "overshoot of about 1.5% (0.13 dB)");
        CHECK (at10 < -15.0, "slow at first");

        VuMeter m2; m2.prepare (fs);
        double v6 = 0;
        for (int i = 0; i < (int) (3.0 * fs); ++i)
            v6 = VuMeter::toVu (m2.process (std::abs (sine (i, 1000.0, amp * 2.0))), ref);
        CHECK (std::abs (v6 - 6.02) < 0.1, "+6 dB reads +6 VU");
    }

    // 2. K-weighting shape
    {
        const auto sh = kShelf (fs), hp = kHighpass (fs);
        auto k = [&] (double f) { return 20.0 * std::log10 (biquadMagnitude (sh, f, fs) * biquadMagnitude (hp, f, fs)); };
        std::printf ("K-weighting: 10 Hz %.1f, 100 Hz %.2f, 1 kHz %.2f, 10 kHz %.2f dB\n", k (10), k (100), k (1000), k (10000));
        CHECK (k (10) < -15.0, "10 Hz strongly attenuated");
        CHECK (k (1000) > 0.4 && k (1000) < 1.0, "about +0.7 dB at 1 kHz");
        CHECK (k (10000) > 3.0 && k (10000) < 4.5, "about +4 dB at 10 kHz");
    }

    // 3. Limiter: never exceeds the ceiling, even on a lone spike; transparent below it
    {
        LookaheadLimiter lim; lim.prepare (fs);
        const double ceil = dbToLin (-1.0);
        double peak = 0;
        for (int i = 0; i < (int) fs; ++i)
        {
            double x[2] = { (i == 20000) ? 3.0 : 0.0, 0.0 };
            lim.process (x, 1, ceil, true);
            peak = std::max (peak, std::abs (x[0]));
        }
        std::printf ("limiter spike peak = %.4f (ceiling %.4f)\n", peak, ceil);
        CHECK (peak <= ceil + 1e-9, "single spike held at the ceiling");

        LookaheadLimiter l2; l2.prepare (fs);
        double pk2 = 0;
        for (int i = 0; i < (int) fs; ++i)
        {
            double x[2] = { sine (i, 220.0, 2.0), 0.0 };
            l2.process (x, 1, ceil, true);
            if (i > 5000) pk2 = std::max (pk2, std::abs (x[0]));
        }
        CHECK (pk2 <= ceil + 1e-9, "loud sine held at the ceiling");

        LookaheadLimiter l3; l3.prepare (fs);
        double err = 0;
        const int d = l3.getLatencySamples();
        for (int i = 0; i < (int) fs; ++i)
        {
            double x[2] = { sine (i, 220.0, 0.3), 0.0 };
            l3.process (x, 1, ceil, true);
            if (i > 1000) err = std::max (err, std::abs (x[0] - sine (i - d, 220.0, 0.3)));
        }
        CHECK (err < 1e-9, "transparent below the ceiling (pure delay)");
    }

    // 4. Auto leveling: quiet input is raised, loud input is lowered, to the target
    {
        auto levelOf = [&] (double inRmsDb, Params p, double seconds, double* finalGain)
        {
            LevelRider r; r.setTarget (p); r.prepare (fs);
            for (int i = 0; i < (int) (seconds * fs); ++i)
            {
                const double s = musicLike (inRmsDb);
                double x[2] = { s, s };
                r.processFrame (x, 2);
            }
            if (finalGain) *finalGain = r.getGainDb();
            return r.getShortTermLufs();
        };

        Params p; p.limiter = false; p.rangeDb = 24.0; p.speed = 0.8;
        double g = 0; const double inLoudQuiet = levelOf (-34.0, p, 40.0, &g);
        const double goal = p.refDbfs + p.targetVu;
        std::printf ("quiet input: measured in %.1f LUFS, gain %.1f dB, goal %.1f\n", inLoudQuiet, g, goal);
        CHECK (std::abs (inLoudQuiet + g - goal) < 1.0, "quiet input raised to the target");

        double g2 = 0; const double inLoudHot = levelOf (-8.0, p, 40.0, &g2);
        std::printf ("hot input: measured in %.1f LUFS, gain %.1f dB\n", inLoudHot, g2);
        CHECK (std::abs (inLoudHot + g2 - goal) < 1.0, "hot input lowered to the target");

        // range clamp
        Params q = p; q.rangeDb = 6.0; double g3 = 0;
        levelOf (-40.0, q, 40.0, &g3);
        CHECK (g3 <= 6.01 && g3 > 5.5, "boost limited by the range setting");

        // target offset
        Params t = p; t.targetVu = 3.0; double g4 = 0;
        const double l4 = levelOf (-34.0, t, 40.0, &g4);
        CHECK (std::abs (l4 + g4 - (p.refDbfs + 3.0)) < 1.0, "target in VU is respected");
    }

    // 5. Gate: the gain is held during silence and does not run away
    {
        Params p; p.limiter = false; p.rangeDb = 24.0; p.speed = 0.8;
        LevelRider r; r.setTarget (p); r.prepare (fs);
        for (int i = 0; i < (int) (30.0 * fs); ++i) { const double s = musicLike (-30.0); double x[2] = { s, s }; r.processFrame (x, 2); }
        const double before = r.getGainDb();
        bool held = false;
        for (int i = 0; i < (int) (20.0 * fs); ++i) { double x[2] = { 0.0, 0.0 }; r.processFrame (x, 2); held = held || r.isHolding(); }
        std::printf ("gate: gain before %.2f after silence %.2f\n", before, r.getGainDb());
        CHECK (std::abs (r.getGainDb() - before) < 0.1, "gain held during silence");
        CHECK (held, "holding flag set during silence");
    }

    // 5b. Scene change: a much quieter second scene is re-leveled after the hold
    {
        Params p; p.limiter = false; p.rangeDb = 24.0; p.speed = 0.8;
        LevelRider r; r.setTarget (p); r.prepare (fs);
        for (int i = 0; i < (int) (25.0 * fs); ++i) { const double s = musicLike (-16.0); double x[2] = { s, s }; r.processFrame (x, 2); }
        const double g1 = r.getGainDb();
        for (int i = 0; i < (int) (45.0 * fs); ++i) { const double s = musicLike (-36.0); double x[2] = { s, s }; r.processFrame (x, 2); }
        const double g2 = r.getGainDb();
        std::printf ("scene change: gain %.1f -> %.1f dB (expect about %.1f)\n", g1, g2, g1 + 20.0);
        CHECK (g2 - g1 > 17.0 && g2 - g1 < 23.0, "quieter scene is raised to the target");
    }

    // 6. Manual mode, bypass, silence
    {
        Params p; p.autoLevel = false; p.manualDb = 6.0; p.limiter = false;
        LevelRider r; r.setTarget (p); r.prepare (fs);
        double err = 0;
        const int d = r.getLatencySamples();
        for (int i = 0; i < (int) (3.0 * fs); ++i)
        {
            double x[2] = { sine (i, 440.0, 0.2), 0.0 };
            r.processFrame (x, 1);
            if (i > (int) (2.0 * fs)) err = std::max (err, std::abs (x[0] - 2.0 * sine (i - d, 440.0, 0.2) * 1.0));
        }
        CHECK (err < 0.01, "manual +6 dB doubles the signal");

        Params b; b.active = false;
        LevelRider rb; rb.setTarget (b); rb.prepare (fs);
        double errb = 0;
        for (int i = 0; i < (int) (2.0 * fs); ++i)
        {
            double x[2] = { sine (i, 440.0, 1.5), sine (i, 330.0, 1.5) };
            rb.processFrame (x, 2);
            if (i > 2000) errb = std::max (errb, std::abs (x[0] - sine (i - d, 440.0, 1.5)));
        }
        CHECK (errb < 1e-9, "bypass is a pure delay, no limiting");

        LevelRider rs; rs.setTarget (Params {}); rs.prepare (fs);
        double pk = 0;
        for (int i = 0; i < (int) fs; ++i) { double x[2] = { 0.0, 0.0 }; rs.processFrame (x, 2); pk = std::max (pk, std::abs (x[0])); }
        CHECK (pk == 0.0, "silence stays silent");
    }

    std::printf (failures ? "%d FAILURES\n" : "All DSP tests passed\n", failures);
    return failures ? 1 : 0;
}
