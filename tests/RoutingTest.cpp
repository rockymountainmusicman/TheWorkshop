// Checks the per-slot side and pan maths (dsp/SlotRouting.h): pan laws, the hold line that keeps the untouched side in time,
// and an L/R capture pair made of a Left only slot followed by a Right only slot with different latencies.
#include "dsp/SlotRouting.h"
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static bool near (double a, double b, double tol = 1e-6) { return std::abs (a - b) <= tol; }

// a stand-in effect with a fixed latency and gain, like a NAM capture or an IR with a known delay
struct FakeEffect
{
    int latency; float gain;
    std::vector<float> line;
    int pos = 0;
    FakeEffect (int lat, float g) : latency (lat), gain (g), line ((size_t) lat + 1, 0.0f) {}
    void process (float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            line[(size_t) pos] = x[i];
            const int r = (pos + 1) % (latency + 1);
            x[i] = line[(size_t) r] * gain;
            pos = r;
        }
    }
};

// what WorkshopProcessor::processSlot does for Left only / Right only (one side through the effect, the other held)
static void runOneSide (FakeEffect& fx, wsroute::HoldDelay& hold, bool left, float* L, float* R, int n)
{
    std::vector<float> a (left ? L : R, (left ? L : R) + n);
    fx.process (a.data(), n);
    std::copy (a.begin(), a.end(), left ? L : R);
    hold.process (left ? R : L, n, fx.latency);
}

int main()
{
    // pan laws
    {
        auto c = wsroute::balanceGains (0.0f);
        CHECK (c.l == 1.0f && c.r == 1.0f, "balance centre is untouched");
        auto l = wsroute::balanceGains (-1.0f);
        CHECK (l.l == 1.0f && l.r == 0.0f, "balance hard left");
        auto h = wsroute::balanceGains (0.5f);
        CHECK (near (h.l, 0.5) && h.r == 1.0f, "balance half right");

        auto pc = wsroute::panGains (0.0f);
        CHECK (near (pc.l, 1.0, 1e-6) && near (pc.r, 1.0, 1e-6), "mono pan centre is unity on both sides (%f %f)", pc.l, pc.r);
        for (float p = -1.0f; p <= 1.0f; p += 0.25f)
        {
            auto g = wsroute::panGains (p);
            CHECK (near (g.l * g.l + g.r * g.r, 2.0, 1e-5), "mono pan keeps constant power at %f", p);
        }
        auto pl = wsroute::panGains (-1.0f);
        CHECK (near (pl.r, 0.0, 1e-6) && near (pl.l, 1.41421356, 1e-5), "mono pan hard left");
        CHECK (! wsroute::usesPan (wsroute::leftOnly) && wsroute::usesPan (wsroute::monoPan), "pan only for stereo and mono");
    }

    // hold line: delays by exactly the latency, and 0 latency is a no-op
    {
        wsroute::HoldDelay d;
        d.prepare();
        std::vector<float> x (100, 0.0f);
        x[3] = 1.0f;
        d.process (x.data(), 100, 7);
        CHECK (x[10] == 1.0f && x[3] == 0.0f, "hold line delays by 7");
        std::vector<float> y (10, 0.25f);
        d.process (y.data(), 10, 0);
        CHECK (y[0] == 0.25f, "zero latency leaves the signal alone");
    }

    // an L/R pair: a click on both sides comes out on both sides at the same time, through two slots of different latency
    {
        const int n = 64, latA = 5, latB = 12;
        FakeEffect fxL (latA, 0.8f), fxR (latB, 0.6f);
        wsroute::HoldDelay holdA, holdB;
        holdA.prepare(); holdB.prepare();

        std::vector<float> L (n * 4, 0.0f), R (n * 4, 0.0f);
        L[10] = 1.0f; R[10] = 1.0f;
        for (int b = 0; b < 4; ++b)
        {
            runOneSide (fxL, holdA, true,  L.data() + b * n, R.data() + b * n, n);   // slot 1: Left only
            runOneSide (fxR, holdB, false, L.data() + b * n, R.data() + b * n, n);   // slot 2: Right only
        }
        int peakL = -1, peakR = -1;
        for (int i = 0; i < n * 4; ++i) { if (L[(size_t) i] != 0.0f) peakL = i; if (R[(size_t) i] != 0.0f) peakR = i; }
        CHECK (peakL == peakR && peakL == 10 + latA + latB, "L/R pair stays in time (left at %d, right at %d)", peakL, peakR);
        CHECK (near (L[(size_t) peakL], 0.8) && near (R[(size_t) peakR], 0.6), "each side went through its own capture");
    }

    // the pan ramp ends exactly on the new gains
    {
        std::vector<float> l (32, 1.0f), r (32, 1.0f);
        wsroute::applyRamp (l.data(), r.data(), 32, { 1.0f, 1.0f }, { 0.0f, 0.5f });
        CHECK (near (l[31], 0.0) && near (r[31], 0.5) && l[0] < 1.0f && l[0] > 0.9f, "pan ramp");
    }

    // per-instance time align and polarity
    {
        wsroute::SlotAlign a; a.prepare();
        std::vector<float> L (1000, 0.0f), R (1000, 0.0f);
        L[10] = 1.0f; R[10] = 0.5f;
        a.process (L.data(), R.data(), 1000, 0, 1.0f, true, true);
        CHECK (L[10] == 1.0f && R[10] == 0.5f, "align 0 should pass");
        wsroute::SlotAlign b; b.prepare();
        std::vector<float> l2 (1000, 0.0f), r2 (1000, 0.0f);
        l2[10] = 1.0f; r2[10] = 1.0f;
        b.process (l2.data(), r2.data(), 500, 72, -1.0f, true, false);     // first block ramps the polarity
        b.process (l2.data() + 500, r2.data() + 500, 500, 72, -1.0f, true, false);
        CHECK (l2[10] == 0.0f && std::abs (l2[82] - (1.0f - 2.0f * 83.0f / 500.0f)) < 1e-5f && l2[81] == 0.0f && r2[10] == 1.0f, "72-sample align on the left only (%g %g)", l2[82], r2[10]);
        std::vector<float> l3 (256, 1.0f), r3 (256, 1.0f);
        b.process (l3.data(), r3.data(), 256, 0, -1.0f, true, true);
        CHECK (l3[200] == -1.0f, "settled polarity flip");
        CHECK (wsroute::alignSamples (1.5f, 48000.0) == 72 && wsroute::alignSamples (99.0f, 48000.0) == 960, "align samples");
    }

    std::printf (failures == 0 ? "All routing checks passed\n" : "Some routing checks failed\n");
    return failures == 0 ? 0 : 1;
}
