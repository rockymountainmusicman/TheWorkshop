// Parallel lanes: isolation, the empty-Workshop wire, mute / solo, pan, polarity and delay compensation.
#include "dsp/Patchbay.h"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

using namespace wslane;

struct Rig
{
    LaneState st[kNumLanes];
    Mix mix[kNumLanes];
    std::unique_ptr<LaneMemory[]> mem { new LaneMemory[kNumLanes] };
    std::vector<float> bl[kNumLanes], br[kNumLanes];
    Rig() { for (int i = 0; i < kNumLanes; ++i) { mem[i].prepare(); bl[i].assign (4096, 0); br[i].assign (4096, 0); } }

    template <typename F> void run (std::vector<float>& L, std::vector<float>& R, F&& fx)
    {
        float* pl[kNumLanes]; float* pr[kNumLanes];
        for (int i = 0; i < kNumLanes; ++i) { pl[i] = bl[i].data(); pr[i] = br[i].data(); }
        const auto p = plan (st, mix);
        for (size_t s = 0; s < L.size(); s += 256)
            process (p, mix, mem.get(), L.data() + s, R.data() + s, 256, pl, pr, fx);
    }
};

static void signal (std::vector<float>& L, std::vector<float>& R)
{
    L.assign (4096, 0); R.assign (4096, 0);
    for (size_t i = 0; i < L.size(); ++i) { L[i] = (float) std::sin (0.01 * (double) i); R[i] = (float) std::cos (0.037 * (double) i); }
}

int main()
{
    // an empty Workshop is a wire
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
        r.run (L, R, [] (int, float*, float*, int) {});
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::max (std::abs (L[i] - L0[i]), std::abs (R[i] - R0[i])));
        CHECK (e < 1e-6f, "empty Workshop should pass the input (%g)", e);
    }

    // the L / R capture pair: lane A hears only the left input (x2, panned hard left), lane B only the right (inverted, hard right)
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
        r.st[0].numSlots = 1; r.mix[0].input = leftIn;  r.mix[0].pan = -1.0f;
        r.st[1].numSlots = 1; r.mix[1].input = rightIn; r.mix[1].pan = +1.0f;
        r.run (L, R, [] (int lane, float* l, float* rr, int n)
        {
            for (int i = 0; i < n; ++i) { if (lane == 0) { l[i] *= 2; rr[i] *= 2; } else { l[i] = -l[i]; rr[i] = -rr[i]; } }
        });
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::max (std::abs (L[i] - 2 * L0[i]), std::abs (R[i] + R0[i])));
        std::printf ("L/R pair in two lanes: largest error %.2g (isolated: left = 2 x left in, right = -right in)\n", e);
        CHECK (e < 1e-5f, "lanes are not isolated (%g)", e);
    }

    // mute and solo
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        r.st[0].numSlots = 1; r.st[1].numSlots = 1; r.st[2].numSlots = 1;
        r.st[1].solo = true; r.mix[1].levelDb = -6.0206f;
        r.run (L, R, [] (int, float*, float*, int) {});
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 0.5f * L0[i]));
        CHECK (e < 1e-4f, "solo: only lane B at -6 dB (%g)", e);
        Rig m; signal (L, R);
        m.st[0].numSlots = 1; m.st[0].mute = true;
        m.run (L, R, [] (int, float*, float*, int) {});
        float pk = 0; for (size_t i = 256; i < L.size(); ++i) pk = std::max (pk, std::abs (L[i]));
        CHECK (pk < 1e-6f, "muted lane should be silent (%g)", pk);
    }

    // parallel lanes sum; polarity cancels
    {
        Rig r; std::vector<float> L, R; signal (L, R);
        r.st[0].numSlots = 1; r.st[1].numSlots = 1; r.mix[1].invert = true;
        r.run (L, R, [] (int, float*, float*, int) {});
        float pk = 0; for (size_t i = 256; i < L.size(); ++i) pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i])));
        CHECK (pk < 1e-6f, "a lane and its inverted twin should cancel (%g)", pk);
    }

    // delay compensation: lane A has 100 samples of latency, lane B none, so B is delayed 100 and they cancel when inverted
    {
        Rig r; std::vector<float> L, R; signal (L, R);
        r.st[0].numSlots = 1; r.st[0].latencyAll = r.st[0].latencyActive = 100;
        r.st[1].numSlots = 1; r.mix[1].invert = true;
        const auto p = plan (r.st, r.mix);
        CHECK (p.latency == 100 && p.delay[0] == 0 && p.delay[1] == 100, "plan %d %d %d", p.latency, p.delay[0], p.delay[1]);
        std::vector<float> d0 (100, 0.0f), d1 (100, 0.0f);
        r.run (L, R, [&] (int lane, float* l, float* rr, int n)
        {
            if (lane != 0) return;                       // a 100-sample latency, like a linear-phase effect
            auto delay = [] (std::vector<float>& d, float* x, int n)
            {
                for (int i = 0; i < n; ++i) { const float y = d.front(); d.erase (d.begin()); d.push_back (x[i]); x[i] = y; }
            };
            delay (d0, l, n); delay (d1, rr, n);
        });
        float pk = 0; for (size_t i = 512; i < L.size(); ++i) pk = std::max (pk, std::abs (L[i]));
        std::printf ("delay compensation: residual %.2g with 100 samples between lanes\n", pk);
        CHECK (pk < 1e-5f, "lanes not aligned (%g)", pk);

        // bypassing lane A's effect keeps the total latency: lane A is then delayed instead
        r.st[0].latencyActive = 0;
        const auto q = plan (r.st, r.mix);
        CHECK (q.latency == 100 && q.delay[0] == 100 && q.delay[1] == 100, "bypass keeps latency");
    }

    // pan law of the lane balance
    {
        const auto c = gains (0, 0, false, true), hl = gains (0, -1, false, true), hr = gains (-6.0206f, 0.5f, false, true);
        CHECK (c.l == 1 && c.r == 1 && hl.l == 1 && hl.r == 0 && std::abs (hr.l - 0.25f) < 1e-3f && std::abs (hr.r - 0.5f) < 1e-3f, "lane gains");
        CHECK (gains (0, 0, false, false).l == 0, "not audible = silent");
    }

    // TheVirtualPatchbay: series A -> B -> C plays only C, and each lane works on the one before it
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        for (int i = 0; i < 3; ++i) r.st[i].numSlots = 1;
        r.mix[1].source = 0; r.mix[2].source = 1;
        r.run (L, R, [] (int, float* l, float* rr, int n) { for (int i = 0; i < n; ++i) { l[i] *= 2; rr[i] *= 2; } });
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 8 * L0[i]));
        CHECK (e < 1e-4f, "series: x2 three times = x8 (%g)", e);
        const auto p = plan (r.st, r.mix);
        CHECK (! p.heard[0] && ! p.heard[1] && p.heard[2], "series: only the last lane is heard");
    }
    // a series through an empty lane skips it: A -> (B empty) -> C means C is fed from A
    {
        Rig r; r.st[0].numSlots = 1; r.st[2].numSlots = 1; r.mix[1].source = 0; r.mix[2].source = 1;
        const auto p = plan (r.st, r.mix);
        CHECK (p.source[2] == 0 && ! p.heard[0] && p.heard[2], "skip the empty lane");
    }
    // wet / dry: A to the mix always and also feeding B (a reverb at x0.5): dry + wet
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        r.st[0].numSlots = 1; r.st[1].numSlots = 1; r.mix[0].out = outMix; r.mix[1].source = 0;
        r.run (L, R, [] (int lane, float* l, float* rr, int n) { if (lane == 1) for (int i = 0; i < n; ++i) { l[i] *= 0.5f; rr[i] *= 0.5f; } });
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 1.5f * L0[i]));
        CHECK (e < 1e-4f, "wet / dry (%g)", e);
    }
    // split after A into B (left) and C (right): latencies add along each path and the heard lanes line up
    {
        Rig r; for (int i = 0; i < 3; ++i) r.st[i].numSlots = 1;
        r.st[0].latencyAll = r.st[0].latencyActive = 64;
        r.st[1].latencyAll = r.st[1].latencyActive = 100;
        r.mix[1].source = 0; r.mix[2].source = 0;
        const auto p = plan (r.st, r.mix);
        CHECK (p.latency == 164 && p.delay[1] == 0 && p.delay[2] == 100 && ! p.heard[0], "split plan: %d %d %d", p.latency, p.delay[1], p.delay[2]);
        r.mix[3].source = 3; CHECK (plan (r.st, r.mix).source[3] == -1, "a lane cannot feed itself");
    }
    // an empty lane set to Mix is a dry path: dry + a lane at x2 = x3
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        r.mix[0].out = outMix; r.st[1].numSlots = 1;
        r.run (L, R, [] (int lane, float* l, float* rr, int n) { if (lane == 1) for (int i = 0; i < n; ++i) { l[i] *= 2; rr[i] *= 2; } });
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 3 * L0[i]));
        CHECK (e < 1e-4f, "dry lane + effect lane (%g)", e);
    }
    // send only: the lane is not heard
    {
        Rig r; r.st[0].numSlots = 1; r.st[1].numSlots = 1; r.mix[0].out = outSend;
        CHECK (! plan (r.st, r.mix).heard[0] && plan (r.st, r.mix).heard[1], "send only");
    }

    // every ready-made routing: sources only from earlier lanes, something is heard, and the L / R one is isolated
    for (int k = 0; k < wspatch::kNumConfigs; ++k)
    {
        const auto& c = wspatch::config (k);
        Rig r;
        for (int i = 0; i < kNumLanes; ++i) { r.st[i].numSlots = 1; r.mix[i].source = c.lane[i].source; r.mix[i].input = c.lane[i].input; r.mix[i].out = c.lane[i].out; r.mix[i].pan = c.lane[i].pan; }
        const auto p = plan (r.st, r.mix);
        bool heard = false;
        for (int i = 0; i < kNumLanes; ++i) { CHECK (c.lane[i].source < i, "%s: lane %d source", c.name, i); heard = heard || p.heard[i]; }
        CHECK (heard, "%s: nothing heard", c.name);
    }
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
        const auto& c = wspatch::config (2);
        for (int i = 0; i < 2; ++i) { r.st[i].numSlots = 1; r.mix[i].source = c.lane[i].source; r.mix[i].input = c.lane[i].input; r.mix[i].pan = c.lane[i].pan; }
        r.run (L, R, [] (int, float*, float*, int) {});
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::max (std::abs (L[i] - L0[i]), std::abs (R[i] - R0[i])));
        CHECK (e < 1e-6f, "L / R captures routing passes each side only through its own lane (%g)", e);
    }

    std::printf (failures == 0 ? "All lane checks passed\n" : "Some lane checks failed\n");
    return failures == 0 ? 0 : 1;
}
