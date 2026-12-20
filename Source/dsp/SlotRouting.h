#pragma once

// Per-slot side and pan (JUCE-free so it can be tested on its own).
//
//   Stereo       the slot runs on both sides as before; Pan works as a balance control (centre = untouched).
//   Left only    the slot hears only the left side and writes only the left side. The right side passes through,
//                delayed by the slot's latency so both sides stay in time. Use it for the left capture of an L/R pair.
//   Right only   the same for the right side.
//   Mono to pan  both sides are summed to mono, run through the slot, and placed with Pan (constant power: the
//                centre is unity on both sides, a hard pan is +3 dB on one side so the loudness does not change).
#include <cmath>
#include <vector>
#include <algorithm>

namespace wsroute
{
    enum Side { stereo = 0, leftOnly = 1, rightOnly = 2, monoPan = 3 };
    constexpr int kNumSides = 4;

    inline const char* sideName (int s)
    {
        switch (s)
        {
            case leftOnly:  return "Left only";
            case rightOnly: return "Right only";
            case monoPan:   return "Mono to pan";
            default:        return "Stereo";
        }
    }

    inline const char* sideTag (int s)     // short tag for the chain list
    {
        switch (s)
        {
            case leftOnly:  return "L";
            case rightOnly: return "R";
            case monoPan:   return "M";
            default:        return "";
        }
    }

    struct Gains { float l = 1.0f, r = 1.0f; };

    // pan -1 (hard left) .. +1 (hard right)
    inline Gains balanceGains (float pan)
    {
        pan = std::clamp (pan, -1.0f, 1.0f);
        return { pan > 0.0f ? 1.0f - pan : 1.0f, pan < 0.0f ? 1.0f + pan : 1.0f };
    }

    inline Gains panGains (float pan)
    {
        pan = std::clamp (pan, -1.0f, 1.0f);
        const double a = (pan + 1.0) * 0.7853981633974483;        // 0 .. pi/2
        return { (float) (std::cos (a) * 1.4142135623730951), (float) (std::sin (a) * 1.4142135623730951) };
    }

    inline bool usesPan (int side) { return side == stereo || side == monoPan; }

    // Delays the side a slot does not touch by the slot's latency. Memory is set aside once (message thread).
    class HoldDelay
    {
    public:
        static constexpr int kCapacity = 16384;      // longest latency that can be matched, in samples

        void prepare()   { if (buf.empty()) buf.assign ((size_t) kCapacity, 0.0f); reset(); }
        void reset()     { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
        bool ready() const { return ! buf.empty(); }

        void process (float* x, int n, int delay)
        {
            if (buf.empty() || delay <= 0) return;
            delay = std::min (delay, kCapacity - 1);
            for (int i = 0; i < n; ++i)
            {
                buf[(size_t) pos] = x[i];
                int r = pos - delay;
                if (r < 0) r += kCapacity;
                x[i] = buf[(size_t) r];
                if (++pos == kCapacity) pos = 0;
            }
        }

    private:
        std::vector<float> buf;
        int pos = 0;
    };

    // Manual time align of a slot's output (0 .. 20 ms at up to 192 kHz), and its polarity. Memory is set aside once (message thread).
    constexpr float kMaxAlignMs = 20.0f;

    class SlotAlign
    {
    public:
        static constexpr int kCapacity = 4096;       // 21 ms at 192 kHz

        void prepare() { if (l.empty()) { l.assign ((size_t) kCapacity, 0.0f); r.assign ((size_t) kCapacity, 0.0f); } reset(); }
        void reset()   { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); pos = 0; lastSign = 1.0f; }

        // delay in samples; sign +1 or -1 (ramped over the block so the polarity switch does not click). doL / doR: which sides
        void process (float* L, float* R, int n, int delay, float sign, bool doL, bool doR)
        {
            if (l.empty()) return;
            delay = std::clamp (delay, 0, kCapacity - 1);
            const float step = (sign - lastSign) / (float) std::max (1, n);
            for (int i = 0; i < n; ++i)
            {
                const float g = lastSign + step * (float) (i + 1);
                int rd = pos - delay; if (rd < 0) rd += kCapacity;
                if (doL) { l[(size_t) pos] = L[i]; L[i] = l[(size_t) rd] * g; }
                if (doR) { r[(size_t) pos] = R[i]; R[i] = r[(size_t) rd] * g; }
                if (++pos == kCapacity) pos = 0;
            }
            lastSign = sign;
        }

        bool idle (int delay, float sign) const { return delay <= 0 && sign > 0.0f && lastSign > 0.0f; }

    private:
        std::vector<float> l, r;
        int pos = 0;
        float lastSign = 1.0f;
    };

    inline int alignSamples (float ms, double sampleRate)
    {
        return (int) std::lround (std::clamp (ms, 0.0f, kMaxAlignMs) * 0.001 * sampleRate);
    }

    // Applies gains that move smoothly from 'from' to 'to' over the block (no zipper noise when Pan is turned).
    inline void applyRamp (float* l, float* r, int n, Gains from, Gains to)
    {
        if (n <= 0) return;
        const float dl = (to.l - from.l) / (float) n, dr = (to.r - from.r) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float gl = from.l + dl * (float) (i + 1), gr = from.r + dr * (float) (i + 1);
            l[i] *= gl;
            r[i] *= gr;
        }
    }
}
