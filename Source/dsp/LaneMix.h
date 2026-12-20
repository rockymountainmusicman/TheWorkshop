#pragma once

// Parallel lanes (JUCE-free so it can be tested on its own).
//
// The Workshop runs up to four lanes, A to D, side by side. Each lane is its own chain of effects, fed from the input
// (both sides, left only, right only, or the mono sum) and never from another lane, so a left capture in lane A and a right
// capture in lane B each hear only their own clean signal. The lanes are mixed (level, pan, mute, solo, polarity) and the mix
// goes into the stereo bus.
//
// TheVirtualPatchbay: each lane also has a SOURCE and an OUT, which is how the routing configurations are made.
//   source  the Workshop input, or the output of an earlier lane (A feeds B: series; A feeds B and C: a split). The lane's
//           input mode (both / left / right / mono) then picks from that source.
//   out     Auto: the lane is heard unless a later playing lane takes it as its source (so A -> B -> C plays only C).
//           Mix: always heard (with a lane fed from it: wet / dry). Send only: never heard, it only feeds other lanes.
//
//   - A lane plays when it holds at least one effect, or when its out is Mix (an empty lane set to Mix is a clean, dry path).
//     If no lane holds any effect, lane A passes the input straight through
//     (an empty Workshop is a wire, as before). A lane whose source lane is empty takes that lane's source instead.
//   - Delay compensation: every heard lane is delayed to match the most latent path to the mix (a lane fed from another lane
//     adds both latencies), counting bypassed effects too, so the lanes stay in time with each other and the latency the host
//     sees never changes when something is bypassed.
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

    struct Mix { int input = both; float levelDb = 0.0f, pan = 0.0f; bool invert = false; int source = -1; int out = outAuto; };

    // What plays, and how much each lane is delayed.
    struct LaneState
    {
        int  numSlots = 0;
        int  latencyAll = 0;       // every effect in the lane, bypassed or not
        int  latencyActive = 0;    // the effects that are running
        bool mute = false, solo = false;
    };

    struct Plan
    {
        bool plays[kNumLanes] {};      // the lane is processed
        int  source[kNumLanes] {};     // where it is fed from after skipping empty lanes: -1 = the input
        bool heard[kNumLanes] {};      // its output goes to the mix
        bool audible[kNumLanes] {};    // ... and is not muted or hidden by another lane's solo
        int  delay[kNumLanes] {};      // samples added after the lane's effects, before the mix
        int  latency = 0;              // the lanes' latency (before the bus)
    };

    inline Plan plan (const LaneState* s, const Mix* mix = nullptr)
    {
        Plan p;
        bool any = false, anySolo = false;
        for (int i = 0; i < kNumLanes; ++i) any = any || s[i].numSlots > 0;
        for (int i = 0; i < kNumLanes; ++i)
            p.plays[i] = s[i].numSlots > 0 || (mix != nullptr && mix[i].out == outMix) || (i == 0 && ! any);

        // sources: only earlier lanes (no loops), skipping lanes that do not play
        int pathAll[kNumLanes] {}, pathActive[kNumLanes] {};
        for (int i = 0; i < kNumLanes; ++i)
        {
            int src = mix != nullptr ? mix[i].source : -1;
            if (src >= i) src = -1;
            while (src >= 0 && ! p.plays[src]) src = p.source[src];       // an empty lane passes on its own source
            p.source[i] = src;
            pathAll[i]    = s[i].latencyAll    + (src >= 0 ? pathAll[src] : 0);
            pathActive[i] = s[i].latencyActive + (src >= 0 ? pathActive[src] : 0);
        }

        bool listened[kNumLanes] {};
        for (int i = 0; i < kNumLanes; ++i)
            if (p.plays[i] && p.source[i] >= 0) listened[p.source[i]] = true;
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
            p.audible[i] = p.heard[i] && ! s[i].mute && (! anySolo || s[i].solo);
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
            for (int i = 0; i < n; ++i)
            {
                buf[(size_t) pos] = x[i];
                int rd = pos - delay;
                if (rd < 0) rd += kCapacity;
                x[i] = buf[(size_t) rd];
                if (++pos == kCapacity) pos = 0;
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
        Gains last {};
        bool wasPlaying = false;
        void prepare() { alignL.prepare(); alignR.prepare(); last = {}; wasPlaying = false; }
    };

    // One block through the lanes. io holds the input on entry and the lane mix on return. laneL / laneR are per-lane
    // buffers of at least n samples. run (lane, l, r, n) runs the lane's effects in place.
    template <typename RunLane>
    void process (const Plan& p, const Mix* mix, LaneMemory* mem, float* ioL, float* ioR, int n,
                  float* const* laneL, float* const* laneR, RunLane&& run)
    {
        // lanes fed from the input take it before the mix overwrites io
        for (int i = 0; i < kNumLanes; ++i)
            if (p.plays[i] && p.source[i] < 0) fillInput (mix[i].input, ioL, ioR, laneL[i], laneR[i], n);

        // run in order: a lane fed from an earlier lane takes that lane's output (after its effects, before its fader)
        for (int i = 0; i < kNumLanes; ++i)
        {
            if (! p.plays[i]) continue;
            if (p.source[i] >= 0) fillInput (mix[i].input, laneL[p.source[i]], laneR[p.source[i]], laneL[i], laneR[i], n);
            run (i, laneL[i], laneR[i], n);
        }

        std::fill (ioL, ioL + n, 0.0f);
        std::fill (ioR, ioR + n, 0.0f);

        for (int i = 0; i < kNumLanes; ++i)
        {
            auto& m = mem[i];
            if (! p.heard[i])
            {
                if (m.wasPlaying) { m.alignL.reset(); m.alignR.reset(); }
                m.wasPlaying = false;
                m.last = {};
                continue;
            }
            m.wasPlaying = true;
            m.alignL.process (laneL[i], n, p.delay[i]);
            m.alignR.process (laneR[i], n, p.delay[i]);
            const auto g = gains (mix[i].levelDb, mix[i].pan, mix[i].invert, p.audible[i]);
            mixInto (laneL[i], laneR[i], ioL, ioR, n, m.last, g);
            m.last = g;
        }
    }
}
