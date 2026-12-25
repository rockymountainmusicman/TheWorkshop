#pragma once

// Parallel lanes (JUCE-free so it can be tested on its own).
//
// The Workshop runs up to four lanes, A to D, side by side. Each lane is its own chain of effects, fed from the input
// (both sides, left only, right only, or the mono sum) and never from another lane, so a left capture in lane A and a right
// capture in lane B each hear only their own clean signal. The lanes are mixed (level, pan, mute, solo, polarity) and the mix
// goes into the stereo bus.
//
// TheVirtualPatchbay: each lane has a set of CABLES in, a SEND POINT and an OUT, which is how the routings are made.
//   cables  any of: the Workshop input, and the outputs of earlier lanes (A feeds B: series; A feeds B and C: a split;
//           B and C both feed D: they are summed). No cable = disconnected (silent). The lane's input mode
//           (both / left / right / mono) then picks from what comes in.
//   sends   pre-fader (default): other lanes get the lane right after its effects. Post-fader: they get it after its
//           level, pan, polarity and mute, so a split into B (L64) and C (R64) keeps its panning when both go into D.
//   out     Auto: the lane is heard unless a later playing lane takes it as a cable (so A -> B -> C plays only C).
//           Mix: always heard (with a lane fed from it: wet / dry). Send only: never heard, it only feeds other lanes.
//
//   cable   Every cable, also the one to the mix, carries stereo, the mono sum, or one side on both sides (its mode).
//   mixer   The mix has its own level, pan and mute for each lane, after the lane's own; they never reach the sends.
//
//   - A lane plays when it holds at least one effect, when its out is Mix (an empty lane set to Mix is a clean, dry path),
//     or when it is an empty post-fader send that a later lane listens to (a level / pan stage).
//     If no lane holds any effect, lane A passes the input straight through
//     (an empty Workshop is a wire, as before). A cable from a lane that does not play takes that lane's own cables instead.
//   - Delay compensation: every heard lane is delayed to match the most latent path to the mix (a lane fed from another lane
//     adds both latencies), counting bypassed effects too, so the lanes stay in time with each other and the latency the host
//     sees never changes when something is bypassed. Cables summed into one lane are lined up with each other first.
#include <algorithm>
#include <cmath>
#include <vector>

namespace wslane
{
    constexpr int kNumLanes = 4;
    enum Input { both = 0, leftIn = 1, rightIn = 2, monoSum = 3 };
    constexpr int kNumInputs = 4;

    inline const char* inputName (int i)
    {
        switch (i)
        {
            case leftIn:  return "Left in";
            case rightIn: return "Right in";
            case monoSum: return "Mono sum";
            default:      return "Both in";
        }
    }

    inline const char* laneName (int lane)
    {
        static const char* n[kNumLanes] = { "Lane A", "Lane B", "Lane C", "Lane D" };
        return n[std::clamp (lane, 0, kNumLanes - 1)];
    }

    // the lane's input, from the (input-selected, gated) Workshop input
    inline void fillInput (int mode, const float* inL, const float* inR, float* l, float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float a = inL[i], b = inR[i];
            if (mode == leftIn) b = a;
            else if (mode == rightIn) a = b;
            else if (mode == monoSum) a = b = 0.5f * (inL[i] + inR[i]);
            l[i] = a; r[i] = b;
        }
    }

    struct Gains { float l = 0.0f, r = 0.0f; };

    // level in dB, pan -1..1 as a balance (centre = both sides at the level; hard left = left at the level, right silent)
    inline Gains gains (float levelDb, float pan, bool invert, bool audible)
    {
        if (! audible) return {};
        const float g = (levelDb <= -60.0f ? 0.0f : std::pow (10.0f, levelDb / 20.0f)) * (invert ? -1.0f : 1.0f);
        pan = std::clamp (pan, -1.0f, 1.0f);
        return { g * (pan > 0.0f ? 1.0f - pan : 1.0f), g * (pan < 0.0f ? 1.0f + pan : 1.0f) };
    }

    // adds the lane into the mix with gains that move smoothly over the block
    inline void mixInto (const float* l, const float* r, float* outL, float* outR, int n, Gains from, Gains to)
    {
        if (n <= 0) return;
        const float dl = (to.l - from.l) / (float) n, dr = (to.r - from.r) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            outL[i] += l[i] * (from.l + dl * (float) (i + 1));
            outR[i] += r[i] * (from.r + dr * (float) (i + 1));
        }
    }

    enum Out { outAuto = 0, outMix = 1, outSend = 2 };
    constexpr int kNumOuts = 3;
    inline const char* outName (int o) { return o == outMix ? "Mix" : o == outSend ? "Send only" : "Auto"; }

    // Where a lane is fed from: a set of patch cables. Bit 0 is the Workshop input, bit 1 + k is lane k (only earlier lanes
    // count, so there are no loops). Several cables are summed (B and C both into D). No cable at all = disconnected: silence.
    constexpr unsigned kFromInput = 1u;
    constexpr unsigned fromLane (int k) { return 1u << (k + 1); }
    constexpr unsigned fromSource (int src) { return src < 0 ? kFromInput : fromLane (src); }   // the old single source
    inline bool feedsFrom (unsigned from, int k) { return (from & fromLane (k)) != 0; }

    struct Mix { int input = both; float levelDb = 0.0f, pan = 0.0f; bool invert = false; unsigned from = kFromInput; int out = outAuto;
                 int alignSamples = 0;     // manual time align of the lane, added after the compensation (not compensated)
                 bool postFader = false;   // its sends to other lanes carry its level, pan and polarity (and its mute)
                 // what each cable in carries, as an Input: [0] the input, [1 + k] lane k. "input" above picks once more from their sum
                 int cableMode[kNumLanes + 1] {};
                 // the lane's strip in the mix's mixer
                 int mixMode = both; float mixLevelDb = 0.0f, mixPan = 0.0f; };

    // What plays, and how much each lane is delayed.
    struct LaneState
    {
        int  numSlots = 0;
        int  latencyAll = 0;       // every effect in the lane, bypassed or not
        int  latencyActive = 0;    // the effects that are running
        bool mute = false, solo = false;
        bool mixMute = false;      // muted in the mixer only; its sends carry on
    };

    struct Plan
    {
        bool plays[kNumLanes] {};      // the lane is processed
        unsigned from[kNumLanes] {};   // its cables after skipping empty lanes (bit 0 = input, 1 + k = lane k)
        int  source[kNumLanes] {};     // the first of them: -1 = the input, -2 = disconnected
        int  feedDelay[kNumLanes][kNumLanes + 1] {};   // [lane][0 = input, 1 + k = lane k]: lines up summed cables
        int  cableMode[kNumLanes][kNumLanes + 1] {};   // what each of those cables carries (an Input)
        bool heard[kNumLanes] {};      // its output goes to the mix
        bool audible[kNumLanes] {};    // ... and is not muted or hidden by another lane's solo
        bool muted[kNumLanes] {};      // its M button (also silences its post-fader sends)
        int  delay[kNumLanes] {};      // samples added after the lane's effects, before the mix
        int  latency = 0;              // the lanes' latency (before the bus)
    };

    inline Plan plan (const LaneState* s, const Mix* mix = nullptr)
    {
        Plan p;
        bool any = false, anySolo = false;
        unsigned from[kNumLanes];
        for (int i = 0; i < kNumLanes; ++i)
        {
            any = any || s[i].numSlots > 0;
            from[i] = (mix != nullptr ? mix[i].from : kFromInput) & ((2u << i) - 1u);     // the input and earlier lanes only
        }
        // a lane plays when it has effects, is set to Mix, or is a post-fader send that a playing later lane listens to
        // (an empty post-fader lane is a level / pan stage). From the last lane back, so chains of those work.
        for (int i = kNumLanes - 1; i >= 0; --i)
        {
            bool listenedPost = false;
            if (mix != nullptr && mix[i].postFader)
                for (int j = i + 1; j < kNumLanes; ++j) listenedPost = listenedPost || (p.plays[j] && feedsFrom (from[j], i));
            p.plays[i] = s[i].numSlots > 0 || (mix != nullptr && mix[i].out == outMix) || listenedPost || (i == 0 && ! any);
        }

        // cables: an empty lane that does not play passes on its own cables; latencies add along each path, and when several
        // cables are summed, the earlier ones wait for the latest so they line up
        int pathAll[kNumLanes] {}, pathActive[kNumLanes] {};
        for (int i = 0; i < kNumLanes; ++i)
        {
            unsigned f = from[i] & kFromInput;
            if (mix != nullptr) p.cableMode[i][0] = mix[i].cableMode[0];
            for (int k = 0; k < i; ++k)
            {
                if (! feedsFrom (from[i], k)) continue;
                const int mode = mix != nullptr ? mix[i].cableMode[k + 1] : (int) both;
                const unsigned added = (p.plays[k] ? fromLane (k) : p.from[k]) & ~f;      // around an empty lane, this cable's mode counts
                for (int j = -1; j < i; ++j) if ((added & fromSource (j)) != 0) p.cableMode[i][j + 1] = mode;
                f |= added;
            }
            p.from[i] = f;
            p.source[i] = -2;
            int inAll = 0, inActive = 0;
            for (int k = -1; k < i; ++k)
            {
                if ((f & fromSource (k)) == 0) continue;
                if (p.source[i] == -2) p.source[i] = k;
                inAll    = std::max (inAll,    k < 0 ? 0 : pathAll[k]);
                inActive = std::max (inActive, k < 0 ? 0 : pathActive[k]);
            }
            for (int k = -1; k < i; ++k)
                if ((f & fromSource (k)) != 0) p.feedDelay[i][k + 1] = inActive - (k < 0 ? 0 : pathActive[k]);
            pathAll[i]    = s[i].latencyAll    + inAll;
            pathActive[i] = s[i].latencyActive + inActive;
        }

        bool listened[kNumLanes] {};
        for (int i = 0; i < kNumLanes; ++i)
            if (p.plays[i])
                for (int k = 0; k < i; ++k) if (feedsFrom (p.from[i], k)) listened[k] = true;
        bool anyHeard = false;
        for (int i = 0; i < kNumLanes; ++i)
        {
            const int out = mix != nullptr ? mix[i].out : outAuto;
            p.heard[i] = p.plays[i] && (out == outMix || (out == outAuto && ! listened[i]));
            anyHeard = anyHeard || p.heard[i];
        }
        if (! anyHeard && ! any) p.heard[0] = true;                       // the empty Workshop stays a wire

        for (int i = 0; i < kNumLanes; ++i)
        {
            anySolo = anySolo || (p.heard[i] && s[i].solo);
            if (p.heard[i]) p.latency = std::max (p.latency, pathAll[i]);
        }
        for (int i = 0; i < kNumLanes; ++i)
        {
            p.muted[i] = s[i].mute;
            p.audible[i] = p.heard[i] && ! s[i].mute && ! s[i].mixMute && (! anySolo || s[i].solo);
            p.delay[i] = p.heard[i] ? std::max (0, p.latency - pathActive[i]) : 0;
        }
        return p;
    }

    // A delay that keeps writing while its length is zero, so changing the length never plays stale audio.
    class AlignDelay
    {
    public:
        static constexpr int kCapacity = 32768;

        void prepare() { if (buf.empty()) buf.assign ((size_t) kCapacity, 0.0f); reset(); }
        void reset()   { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }

        void process (float* x, int n, int delay)
        {
            if (buf.empty()) return;
            delay = std::clamp (delay, 0, kCapacity - 1);
            while (n > 0)                        // in runs that don't wrap, so they are plain copies
            {
                const int rd = pos >= delay ? pos - delay : pos - delay + kCapacity;
                int len = std::min ({ n, kCapacity - pos, kCapacity - rd });
                if (delay > 0) len = std::min (len, delay);        // what is read must have been written
                std::copy (x, x + len, buf.begin() + pos);
                if (delay > 0) std::copy (buf.begin() + rd, buf.begin() + rd + len, x);
                pos += len; if (pos == kCapacity) pos = 0;
                x += len; n -= len;
            }
        }

    private:
        std::vector<float> buf;
        int pos = 0;
    };
}

namespace wslane
{
    struct LaneMemory
    {
        AlignDelay alignL, alignR;
        Gains last {}, lastSend {}, lastMix { 1.0f, 1.0f };
        bool wasPlaying = false;
        bool fresh = true;        // first block since prepare(): start at the gains instead of fading in, so the start doesn't depend on the block size

        // lining up summed cables into this lane: [0] the input, [1 + k] lane k
        AlignDelay feedL[kNumLanes + 1], feedR[kNumLanes + 1];
        bool feedUsed[kNumLanes + 1] {};

        // for the patchbay's meters: the lane's peak in the mix, and how well it lines up with the rest of the mix
        float peak = 0.0f;
        double xy = 0.0, xx = 0.0, yy = 0.0;      // smoothed sums: lane x rest, lane^2, rest^2
        bool hasRest = false;
        float correlation() const { return hasRest && xx > 1e-12 && yy > 1e-12 ? (float) (xy / std::sqrt (xx * yy)) : 0.0f; }

        void prepare()
        {
            alignL.prepare(); alignR.prepare(); last = lastSend = {}; lastMix = { 1.0f, 1.0f }; wasPlaying = false; fresh = true; peak = 0.0f; xy = xx = yy = 0.0; hasRest = false;
            for (int k = 0; k <= kNumLanes; ++k) { feedL[k].prepare(); feedR[k].prepare(); feedUsed[k] = false; }
        }
    };

    // adds src (scaled by a gain that moves over the block) into dst
    inline void addScaled (const float* src, float* dst, int n, float from, float to)
    {
        const float d = (to - from) / (float) n;
        for (int i = 0; i < n; ++i) dst[i] += src[i] * (from + d * (float) (i + 1));
    }

    // One block through the lanes. io holds the input on entry and the lane mix on return. laneL / laneR are per-lane
    // buffers of at least n samples. run (lane, l, r, n) runs the lane's effects in place.
    template <typename RunLane>
    void process (const Plan& p, const Mix* mix, LaneMemory* mem, float* ioL, float* ioR, int n,
                  float* const* laneL, float* const* laneR, RunLane&& run)
    {
        if (n <= 0) return;
        constexpr int kChunk = 256;
        float tl[kChunk], tr[kChunk];

        // one cable into lane i: the source's signal (scaled for a post-fader send), delayed to line up, added to the lane
        auto feed = [&] (int i, int k, const float* sl, const float* sr, Gains from, Gains to, bool unity)
        {
            const int slot = k + 1;
            const int d = p.feedDelay[i][slot], mode = p.cableMode[i][slot];
            auto& m = mem[i];
            const bool summed = (p.from[i] & ~fromSource (k)) != 0;
            const bool useDelay = summed || d > 0;
            if (useDelay && ! m.feedUsed[slot]) { m.feedL[slot].reset(); m.feedR[slot].reset(); }
            m.feedUsed[slot] = useDelay;
            for (int s0 = 0; s0 < n; s0 += kChunk)
            {
                const int len = std::min (kChunk, n - s0);
                std::copy (sl + s0, sl + s0 + len, tl);
                std::copy (sr + s0, sr + s0 + len, tr);
                if (useDelay) { m.feedL[slot].process (tl, len, d); m.feedR[slot].process (tr, len, d); }
                if (mode != both)                       // the source's level and pan first, then what the cable takes of it
                {
                    if (! unity)
                        for (int x = 0; x < len; ++x)
                        {
                            const float at = (float) (s0 + x + 1) / (float) n;
                            tl[x] *= from.l + (to.l - from.l) * at; tr[x] *= from.r + (to.r - from.r) * at;
                        }
                    fillInput (mode, tl, tr, tl, tr, len);
                }
                if (unity || mode != both)
                    for (int x = 0; x < len; ++x) { laneL[i][s0 + x] += tl[x]; laneR[i][s0 + x] += tr[x]; }
                else
                {
                    // the ramp over the whole block, cut into chunks
                    const float fl = from.l + (to.l - from.l) * (float) s0 / (float) n, fr = from.r + (to.r - from.r) * (float) s0 / (float) n;
                    const float el = from.l + (to.l - from.l) * (float) (s0 + len) / (float) n, er = from.r + (to.r - from.r) * (float) (s0 + len) / (float) n;
                    addScaled (tl, laneL[i] + s0, len, fl, el);
                    addScaled (tr, laneR[i] + s0, len, fr, er);
                }
            }
        };
        auto forgetUnused = [&] (int i)
        {
            for (int k = -1; k < kNumLanes; ++k)
                if (k >= i || (p.from[i] & fromSource (k)) == 0) mem[i].feedUsed[k + 1] = false;
        };

        // lanes fed from the input take it before the mix overwrites io
        for (int i = 0; i < kNumLanes; ++i)
        {
            if (! p.plays[i]) { for (int k = 0; k <= kNumLanes; ++k) mem[i].feedUsed[k] = false; continue; }
            std::fill (laneL[i], laneL[i] + n, 0.0f);
            std::fill (laneR[i], laneR[i] + n, 0.0f);
            if ((p.from[i] & kFromInput) != 0) feed (i, -1, ioL, ioR, {}, {}, true);
        }

        // post-fader sends: the source lane's level, pan, polarity and mute (not its solo or out)
        Gains sendTo[kNumLanes];
        for (int k = 0; k < kNumLanes; ++k)
            sendTo[k] = mix[k].postFader ? gains (mix[k].levelDb, mix[k].pan, mix[k].invert, ! p.muted[k]) : Gains { 1.0f, 1.0f };

        // run in order: a lane fed from earlier lanes takes their outputs (after their effects, before their mix fader
        // unless they send post-fader), summed and lined up, then picks its input side
        for (int i = 0; i < kNumLanes; ++i)
        {
            if (! p.plays[i]) continue;
            for (int k = 0; k < i; ++k)
                if (feedsFrom (p.from[i], k))
                    feed (i, k, laneL[k], laneR[k], mix[k].postFader ? (mem[k].fresh ? sendTo[k] : mem[k].lastSend) : Gains { 1.0f, 1.0f }, sendTo[k], ! mix[k].postFader);
            forgetUnused (i);
            fillInput (mix[i].input, laneL[i], laneR[i], laneL[i], laneR[i], n);
            run (i, laneL[i], laneR[i], n);
        }
        for (int k = 0; k < kNumLanes; ++k) mem[k].lastSend = sendTo[k];

        std::fill (ioL, ioL + n, 0.0f);
        std::fill (ioR, ioR + n, 0.0f);

        Gains inMix[kNumLanes];                  // what the lane's buffer is played at, for the meters
        for (int i = 0; i < kNumLanes; ++i)
        {
            auto& m = mem[i];
            if (! p.heard[i])
            {
                if (m.wasPlaying) { m.alignL.reset(); m.alignR.reset(); }
                m.wasPlaying = false;
                m.last = {}; m.lastMix = { 1.0f, 1.0f };
                m.peak = 0.0f; m.xy = m.xx = m.yy = 0.0; m.hasRest = false;
                continue;
            }
            m.wasPlaying = true;
            const int d = p.delay[i] + std::max (0, mix[i].alignSamples);
            m.alignL.process (laneL[i], n, d);
            m.alignR.process (laneR[i], n, d);
            const auto g = gains (mix[i].levelDb, mix[i].pan, mix[i].invert, p.audible[i]);
            const auto strip = gains (mix[i].mixLevelDb, mix[i].mixPan, false, true);
            const auto g0 = m.fresh ? g : m.last, strip0 = m.fresh ? strip : m.lastMix;
            if (mix[i].mixMode == both)
            {
                inMix[i] = { g.l * strip.l, g.r * strip.r };
                mixInto (laneL[i], laneR[i], ioL, ioR, n, { g0.l * strip0.l, g0.r * strip0.r }, inMix[i]);
            }
            else                                 // the lane's own level and pan, what the cable takes of that, then the mixer's strip
            {
                for (int x = 0; x < n; ++x)
                {
                    const float at = (float) (x + 1) / (float) n;
                    laneL[i][x] *= g0.l + (g.l - g0.l) * at; laneR[i][x] *= g0.r + (g.r - g0.r) * at;
                }
                fillInput (mix[i].mixMode, laneL[i], laneR[i], laneL[i], laneR[i], n);
                inMix[i] = strip;
                mixInto (laneL[i], laneR[i], ioL, ioR, n, strip0, strip);
            }
            m.last = g; m.lastMix = strip;
        }
        for (int i = 0; i < kNumLanes; ++i) mem[i].fresh = false;

        // meters: each heard lane's level in the mix and its correlation with everything else in the mix
        int heardCount = 0;
        for (int i = 0; i < kNumLanes; ++i) heardCount += p.audible[i] ? 1 : 0;
        for (int i = 0; i < kNumLanes; ++i)
        {
            auto& m = mem[i];
            if (! p.heard[i]) continue;
            const auto g = inMix[i];
            float pk = 0.0f;
            if (heardCount <= 1)                                        // nothing to compare it with: only its level
            {
                for (int k = 0; k < n; ++k) pk = std::max (pk, std::max (std::abs (laneL[i][k] * g.l), std::abs (laneR[i][k] * g.r)));
                m.hasRest = false;
                m.xy = m.xx = m.yy = 0.0;
                m.peak = std::max (pk, m.peak);
                continue;
            }
            double xy = 0, xx = 0, yy = 0;
            for (int k = 0; k < n; ++k)
            {
                const float a = 0.5f * (laneL[i][k] * g.l + laneR[i][k] * g.r);
                const float rest = 0.5f * (ioL[k] + ioR[k]) - a;
                pk = std::max (pk, std::max (std::abs (laneL[i][k] * g.l), std::abs (laneR[i][k] * g.r)));
                xy += (double) a * rest; xx += (double) a * a; yy += (double) rest * rest;
            }
            const double keep = 0.92;                                    // about a third of a second at 512-sample blocks
            m.xy = m.xy * keep + xy; m.xx = m.xx * keep + xx; m.yy = m.yy * keep + yy;
            m.hasRest = heardCount > 1 && p.audible[i];
            m.peak = std::max (pk, m.peak);
        }
    }
}
