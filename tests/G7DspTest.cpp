// TheG7: the time-domain circuit model must match the circuit's analytic response, be flat with the sliders centred,
// have its bands where the parts put them, stay bounded when driven hard and survive sliders being moved quickly.
#include "G7Dsp.h"
#include <cstdio>
#include <random>
#include <vector>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static double gainDb (g7::Eq& eq, double fs, double hz, double amp = 0.01)
{
    eq.reset();
    const int settle = (int) (fs * 0.6), measure = (int) (fs * 0.2);
    double in2 = 0.0, out2 = 0.0;
    for (int i = 0; i < settle + measure; ++i)
    {
        const double x = amp * std::sin (2.0 * 3.141592653589793 * hz * i / fs);
        const double y = eq.processSample (0, x);
        if (i >= settle) { in2 += x * x; out2 += y * y; }
    }
    return 10.0 * std::log10 (out2 / in2);
}

// The circuit runs at the host rate (no oversampling: the bands are pre-warped and the clipping uses ADAA), so every
// check runs at the usual host rates.
static void runAt (double fs)
{
    std::printf ("--- %.0f Hz\n", fs);
    g7::Eq eq;
    eq.prepare (fs);

    std::array<double, g7::kNumSliders> flat;
    flat.fill (0.5);

    // centred: flat through the whole chain (pre- and de-emphasis cancel)
    eq.setPositions (flat);
    double worst = 0.0;
    for (double hz : { 60.0, 100.0, 400.0, 1000.0, 3000.0, 6400.0, 12000.0 })
        worst = std::max (worst, std::abs (gainDb (eq, fs, hz)));
    // the real circuit loses about 0.4 dB in its input divider (10k into 470k) and output network (1k into 100k)
    CHECK (worst < 0.8, "not flat with the sliders centred (worst %.2f dB)", worst);
    std::printf ("flat: worst %.2f dB\n", worst);

    // the time-domain model against the analytic response, for a range of settings
    const std::vector<std::array<double, 8>> settings = {
        { 1.0, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5 },
        { 0.5, 0.5, 0.5, 0.0, 0.5, 0.5, 0.5, 0.5 },
        { 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 1.0, 0.5 },
        { 0.8, 0.3, 0.2, 0.9, 0.7, 0.1, 0.4, 0.6 },
        { 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.0 },
    };
    double worstModel = 0.0;
    for (auto& p : settings)
    {
        for (double hz : { 80.0, 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6400.0 })
        {
            eq.setPositions (flat);
            const double base = gainDb (eq, fs, hz);      // the fixed input / output losses, taken out so the EQ shape is compared
            eq.setPositions (p);
            const double m = gainDb (eq, fs, hz) - base, a = g7::responseDb (p, hz);
            worstModel = std::max (worstModel, std::abs (m - a));
            CHECK (std::abs (m - a) < 0.25, "model %.2f dB vs circuit %.2f dB at %.0f Hz", m, a, hz);
        }
    }
    std::printf ("model vs analytic: worst %.2f dB\n", worstModel);

    // band centres and range (analytic): full boost of one band, others centred
    const double centres[] = { 100, 200, 400, 800, 1600, 3200 };
    for (int b = 0; b < 6; ++b)
    {
        auto p = flat; p[(size_t) b] = 1.0;
        double best = -1e9, at = 0;
        for (double hz = 40; hz < 12000; hz *= 1.005)
        {
            const double d = g7::responseDb (p, hz);
            if (d > best) { best = d; at = hz; }
        }
        p[(size_t) b] = 0.0;
        const double cut = g7::responseDb (p, at);
        std::printf ("band %-4s peak %6.0f Hz  %+5.1f / %+5.1f dB\n", g7::kBandNames[b], at, best, cut);
        CHECK (at > centres[b] * 0.85 && at < centres[b] * 1.15, "band %d peak at %.0f Hz", b, at);
        CHECK (best > 12.0 && best < 18.0 && std::abs (best + cut) < 0.2, "band %d range %.1f / %.1f", b, best, cut);
    }
    {
        auto p = flat; p[7] = 1.0;
        const double lv = g7::responseDb (p, 1000.0);
        std::printf ("level max %+5.1f dB\n", lv);
        CHECK (lv > 14.0 && lv < 15.5, "level range %.1f", lv);
    }

    // driven hard with everything boosted: the op-amps clip, the output stays bounded
    {
        std::array<double, 8> hot; hot.fill (1.0);
        eq.setPositions (hot);
        eq.reset();
        double peak = 0.0;
        for (int i = 0; i < (int) fs; ++i)
        {
            const double y = eq.processSample (0, 2.0 * std::sin (2.0 * 3.141592653589793 * 3000.0 * i / fs));
            if (i > fs / 2) peak = std::max (peak, std::abs (y));
        }
        CHECK (std::isfinite (peak) && peak < 4.0 && peak > 0.3, "hard drive peak %.2f", peak);
        std::printf ("hard drive output peak %.2f (clipped near the 9 V rails)\n", peak);
    }

    // sliders thrown around every 64 samples: no blow-up
    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<double> u (0.0, 1.0);
        eq.reset();
        double peak = 0.0;
        for (int blk = 0; blk < 3000; ++blk)
        {
            std::array<double, 8> p;
            for (auto& v : p) v = u (rng);
            eq.setPositions (p);
            for (int i = 0; i < 64; ++i)
            {
                const double y = eq.processSample (1, 0.3 * (u (rng) - 0.5));
                peak = std::max (peak, std::abs (y));
            }
        }
        CHECK (std::isfinite (peak) && peak < 4.0, "slider sweep peak %.2f", peak);
    }

}

int main()
{
    for (double fs : { 44100.0, 48000.0, 96000.0 }) runAt (fs);
    std::printf (failures == 0 ? "All G7 checks passed\n" : "Some G7 checks failed\n");
    return failures == 0 ? 0 : 1;
}
