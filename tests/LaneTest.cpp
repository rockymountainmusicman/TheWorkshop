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

    // ... from the very first sample, whatever the block size: no fade-in over the first block after prepare()
    {
        for (int blockSize : { 256, 37, 1 })
        {
            Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
            r.mix[0].levelDb = -6.0f;                                    // a lane level, so there is a gain to (not) ramp to
            float* pl[kNumLanes]; float* pr[kNumLanes];
            for (int i = 0; i < kNumLanes; ++i) { pl[i] = r.bl[i].data(); pr[i] = r.br[i].data(); }
            const auto p = plan (r.st, r.mix);
            for (size_t s0 = 0; s0 < L.size(); s0 += (size_t) blockSize)
            {
                const int n = (int) std::min ((size_t) blockSize, L.size() - s0);
                process (p, r.mix, r.mem.get(), L.data() + s0, R.data() + s0, n, pl, pr, [] (int, float*, float*, int) {});
            }
            const float g = std::pow (10.0f, -6.0f / 20.0f);
            float e = 0; for (size_t i = 0; i < L.size(); ++i) e = std::max (e, std::max (std::abs (L[i] - g * L0[i]), std::abs (R[i] - g * R0[i])));
            CHECK (e < 1e-6f, "first block after prepare should start at the lane level, %d-sample blocks (%g)", blockSize, e);
        }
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

    // cables that carry stereo, mono or one side, after the source lane's pan; and the mixer's strips, which the sends never hear
    {
        auto pass = [] (int, float*, float*, int) {};
        auto worst = [] (const std::vector<float>& x, auto want) { float e = 0; for (size_t i = 512; i < x.size(); ++i) e = std::max (e, std::abs (x[i] - want (i))); return e; };
        for (int mode = 0; mode < kNumInputs; ++mode)
        {
            Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
            // A splits into B (left) and C (right); both feed D, C's cable in this mode; only D is heard
            for (auto& s : r.st) s.numSlots = 1;
            r.mix[1].from = r.mix[2].from = fromLane (0); r.mix[3].from = fromLane (1) | fromLane (2);
            r.mix[1].pan = -1.0f; r.mix[2].pan = 1.0f; r.mix[1].postFader = r.mix[2].postFader = true;
            r.mix[3].cableMode[3] = mode;
            r.run (L, R, pass);
            const float cl = mode == rightIn ? 1.0f : mode == monoSum ? 0.5f : 0.0f, cr = mode == leftIn ? 0.0f : mode == monoSum ? 0.5f : 1.0f;
            const float e = std::max (worst (L, [&] (size_t i) { return L0[i] + cl * R0[i]; }), worst (R, [&] (size_t i) { return cr * R0[i]; }));
            CHECK (e < 1e-5f, "split A > B + C > D, C's cable as %s (%g)", inputName (mode), e);
        }
        {
            Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
            r.st[0].numSlots = r.st[1].numSlots = 1;
            r.mix[1].from = fromLane (0); r.mix[0].out = outMix; r.mix[0].postFader = true;
            r.mix[0].mixLevelDb = -6.0206f; r.mix[0].mixPan = -1.0f;                      // A at half, left; B hears all of A
            r.mix[1].mixMode = monoSum;
            r.run (L, R, pass);
            const float e = std::max (worst (L, [&] (size_t i) { return 0.5f * L0[i] + 0.5f * (L0[i] + R0[i]); }), worst (R, [&] (size_t i) { return 0.5f * (L0[i] + R0[i]); }));
            CHECK (e < 1e-4f, "the mixer's level, pan and mono (%g)", e);
            signal (L, R);
            Rig m; m.st[0].numSlots = m.st[1].numSlots = 1; m.st[0].mixMute = true;
            m.mix[1].from = fromLane (0); m.mix[0].out = outMix; m.mix[0].postFader = true;
            m.run (L, R, pass);
            const float em = worst (L, [&] (size_t i) { return L0[i]; });
            CHECK (em < 1e-5f, "a lane muted in the mixer still feeds the next one (%g)", em);
        }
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
        r.mix[1].from = fromSource (0); r.mix[2].from = fromSource (1);
        r.run (L, R, [] (int, float* l, float* rr, int n) { for (int i = 0; i < n; ++i) { l[i] *= 2; rr[i] *= 2; } });
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 8 * L0[i]));
        CHECK (e < 1e-4f, "series: x2 three times = x8 (%g)", e);
        const auto p = plan (r.st, r.mix);
        CHECK (! p.heard[0] && ! p.heard[1] && p.heard[2], "series: only the last lane is heard");
    }
    // a series through an empty lane skips it: A -> (B empty) -> C means C is fed from A
    {
        Rig r; r.st[0].numSlots = 1; r.st[2].numSlots = 1; r.mix[1].from = fromSource (0); r.mix[2].from = fromSource (1);
        const auto p = plan (r.st, r.mix);
        CHECK (p.source[2] == 0 && ! p.heard[0] && p.heard[2], "skip the empty lane");
    }
    // wet / dry: A to the mix always and also feeding B (a reverb at x0.5): dry + wet
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        r.st[0].numSlots = 1; r.st[1].numSlots = 1; r.mix[0].out = outMix; r.mix[1].from = fromSource (0);
        r.run (L, R, [] (int lane, float* l, float* rr, int n) { if (lane == 1) for (int i = 0; i < n; ++i) { l[i] *= 0.5f; rr[i] *= 0.5f; } });
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 1.5f * L0[i]));
        CHECK (e < 1e-4f, "wet / dry (%g)", e);
    }
    // split after A into B (left) and C (right): latencies add along each path and the heard lanes line up
    {
        Rig r; for (int i = 0; i < 3; ++i) r.st[i].numSlots = 1;
        r.st[0].latencyAll = r.st[0].latencyActive = 64;
        r.st[1].latencyAll = r.st[1].latencyActive = 100;
        r.mix[1].from = fromSource (0); r.mix[2].from = fromSource (0);
        const auto p = plan (r.st, r.mix);
        CHECK (p.latency == 164 && p.delay[1] == 0 && p.delay[2] == 100 && ! p.heard[0], "split plan: %d %d %d", p.latency, p.delay[1], p.delay[2]);
        r.mix[3].from = fromLane (3); CHECK (plan (r.st, r.mix).source[3] == -2, "a lane cannot feed itself");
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
        for (int i = 0; i < kNumLanes; ++i) { r.st[i].numSlots = 1; r.mix[i].from = c.lane[i].from; r.mix[i].postFader = c.lane[i].postFader; r.mix[i].input = c.lane[i].input; r.mix[i].out = c.lane[i].out; r.mix[i].pan = c.lane[i].pan; }
        const auto p = plan (r.st, r.mix);
        bool heard = false;
        for (int i = 0; i < kNumLanes; ++i) { CHECK ((c.lane[i].from >> (i + 1)) == 0 && c.lane[i].from != 0, "%s: lane %d cables", c.name, i); heard = heard || p.heard[i]; }
        CHECK (heard, "%s: nothing heard", c.name);
    }
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
        const auto& c = wspatch::config (2);
        for (int i = 0; i < 2; ++i) { r.st[i].numSlots = 1; r.mix[i].from = c.lane[i].from; r.mix[i].postFader = c.lane[i].postFader; r.mix[i].input = c.lane[i].input; r.mix[i].pan = c.lane[i].pan; }
        r.run (L, R, [] (int, float*, float*, int) {});
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::max (std::abs (L[i] - L0[i]), std::abs (R[i] - R0[i])));
        CHECK (e < 1e-6f, "L / R captures routing passes each side only through its own lane (%g)", e);
    }

    // the phase-match meter: two lanes in phase read +1, inverted -1; manual align of a lane delays it (uncompensated)
    {
        Rig r; std::vector<float> L, R; signal (L, R);
        r.st[0].numSlots = 1; r.st[1].numSlots = 1;
        r.run (L, R, [] (int, float*, float*, int) {});
        CHECK (r.mem[0].correlation() > 0.97f && r.mem[1].correlation() > 0.97f, "in phase: %.3f", r.mem[0].correlation());
        Rig q; signal (L, R);
        q.st[0].numSlots = 1; q.st[1].numSlots = 1; q.mix[1].invert = true; q.mix[1].levelDb = -6.0f;
        q.run (L, R, [] (int, float*, float*, int) {});
        CHECK (q.mem[1].correlation() < -0.97f, "inverted lane: %.3f", q.mem[1].correlation());
        Rig a; std::vector<float> L2 (4096, 0.0f), R2 (4096, 0.0f);
        L2[300] = R2[300] = 1.0f;
        a.st[0].numSlots = 1; a.mix[0].alignSamples = 37;
        a.run (L2, R2, [] (int, float*, float*, int) {});
        CHECK (L2[337] == 1.0f && L2[300] == 0.0f, "lane align 37 samples");
        CHECK (plan (a.st, a.mix).latency == 0, "lane align is not compensated");
    }

    // --- cables, sums and post-fader sends ---
    // B and C both into D: summed, and lined up when B has more latency than C
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        for (int i = 0; i < 4; ++i) r.st[i].numSlots = 1;
        r.st[1].latencyAll = r.st[1].latencyActive = 50;
        r.mix[1].from = fromLane (0); r.mix[2].from = fromLane (0); r.mix[3].from = fromLane (1) | fromLane (2);
        const auto p = plan (r.st, r.mix);
        CHECK (p.feedDelay[3][3] == 50 && p.feedDelay[3][2] == 0 && p.latency == 50 && p.heard[3] && ! p.heard[1] && ! p.heard[2] && ! p.heard[0],
               "sum plan: C waits %d, latency %d", p.feedDelay[3][3], p.latency);
        std::vector<float> d0 (50, 0.0f), d1 (50, 0.0f);
        r.run (L, R, [&] (int lane, float* l, float* rr, int n)
        {
            if (lane != 1) return;
            auto delay = [] (std::vector<float>& d, float* x, int n)
            { for (int i = 0; i < n; ++i) { const float y = d.front(); d.erase (d.begin()); d.push_back (x[i]); x[i] = y; } };
            delay (d0, l, n); delay (d1, rr, n);
        });
        float e = 0; for (size_t i = 512; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 2 * L0[i - 50]));
        std::printf ("B + C into D: largest error %.2g (summed and lined up)\n", e);
        CHECK (e < 1e-4f, "B + C into D (%g)", e);
    }
    // post-fader sends keep the split's pan: B (hard left, x1) and C (hard right, -6 dB) into D
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L, R0 = R;
        r.st[0].numSlots = 1; r.st[3].numSlots = 1;                              // B and C empty: level / pan stages
        r.mix[0].out = outSend;
        r.mix[1].from = fromLane (0); r.mix[1].postFader = true; r.mix[1].pan = -1.0f; r.mix[1].out = outSend;
        r.mix[2].from = fromLane (0); r.mix[2].postFader = true; r.mix[2].pan = 1.0f; r.mix[2].levelDb = -6.0206f; r.mix[2].out = outSend;
        r.mix[3].from = fromLane (1) | fromLane (2);
        const auto p = plan (r.st, r.mix);
        CHECK (p.plays[1] && p.plays[2] && p.heard[3] && ! p.heard[1] && ! p.heard[2], "empty post-fader lanes play");
        r.run (L, R, [] (int, float*, float*, int) {});
        float e = 0; for (size_t i = 512; i < L.size(); ++i) e = std::max (e, std::max (std::abs (L[i] - L0[i]), std::abs (R[i] - 0.5f * R0[i])));
        CHECK (e < 1e-4f, "post-fader split keeps its pan (%g)", e);
        // muting B silences its post-fader send
        Rig m; signal (L, R);
        for (int i = 0; i < 4; ++i) { m.st[i] = r.st[i]; m.mix[i] = r.mix[i]; }
        m.st[1].mute = true;
        m.run (L, R, [] (int, float*, float*, int) {});
        float pk = 0; for (size_t i = 512; i < L.size(); ++i) pk = std::max (pk, std::abs (L[i]));
        CHECK (pk < 1e-5f, "muted post-fader send (%g)", pk);
    }
    // pre-fader sends ignore the fader (as before)
    {
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        r.st[0].numSlots = 1; r.st[1].numSlots = 1; r.mix[0].levelDb = -60.0f; r.mix[1].from = fromLane (0);
        r.run (L, R, [] (int, float*, float*, int) {});
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - L0[i]));
        CHECK (e < 1e-5f, "pre-fader send (%g)", e);
    }
    // a disconnected lane is silent; the input and a lane can be summed into one lane
    {
        Rig r; std::vector<float> L, R; signal (L, R);
        r.st[0].numSlots = 1; r.mix[0].from = 0;
        r.run (L, R, [] (int, float*, float*, int) {});
        float pk = 0; for (size_t i = 256; i < L.size(); ++i) pk = std::max (pk, std::abs (L[i]));
        CHECK (pk < 1e-6f && plan (r.st, r.mix).source[0] == -2, "disconnected lane (%g)", pk);
        Rig q; signal (L, R); auto L0 = L;
        q.st[0].numSlots = 1; q.st[1].numSlots = 1; q.mix[0].out = outSend; q.mix[1].from = kFromInput | fromLane (0);
        q.run (L, R, [] (int lane, float* l, float* rr, int n) { if (lane == 0) for (int i = 0; i < n; ++i) { l[i] *= 2; rr[i] *= 2; } });
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::abs (L[i] - 3 * L0[i]));
        CHECK (e < 1e-4f, "input + lane A into B (%g)", e);
    }
    // the split routing: A on input 1, B and C post-fader L64 / R64, summed into D
    {
        int k = wspatch::kNumConfigs - 1;
        const auto& c = wspatch::config (k);
        Rig r; std::vector<float> L, R; signal (L, R); auto L0 = L;
        r.st[0].numSlots = 1; r.st[3].numSlots = 1;
        for (int i = 0; i < kNumLanes; ++i) { r.mix[i].from = c.lane[i].from; r.mix[i].input = c.lane[i].input; r.mix[i].out = c.lane[i].out; r.mix[i].pan = c.lane[i].pan; r.mix[i].postFader = c.lane[i].postFader; }
        const auto p = plan (r.st, r.mix);
        CHECK (p.heard[3] && ! p.heard[0] && ! p.heard[1] && ! p.heard[2], "%s: only D heard", c.name);
        r.run (L, R, [] (int, float*, float*, int) {});
        float e = 0; for (size_t i = 256; i < L.size(); ++i) e = std::max (e, std::max (std::abs (L[i] - 1.36f * L0[i]), std::abs (R[i] - 1.36f * L0[i])));
        CHECK (e < 1e-4f, "%s: input 1 through both halves (%g)", c.name, e);
    }

    std::printf (failures == 0 ? "All lane checks passed\n" : "Some lane checks failed\n");
    return failures == 0 ? 0 : 1;
}
