#pragma once

// Oxyde: vintage tape machine simulator (JUCE-free so it can be tested on its own).
//
// Five machine styles, each a different character, not a model of any one maker's product:
//   Swiss Studio      - a precise 2-track studio master: tight low end, clean, high headroom
//   Swiss Compact     - a semi-pro compact studio deck: a touch brighter, a little more bump and hiss
//   Japanese Deck     - a 1970s home reel-to-reel: warm, softer top, more wow
//   Japanese Hi-Fi    - a late-70s hi-fi deck: bright and lively, quick to saturate
//   American Broadcast - a big tube-era broadcast / mastering machine: fat head bump, round saturation
// and four tape speeds, 3.75, 7.5, 15 and 30 ips. Slower tape: the head bump moves down, the top end rolls off earlier,
// more hiss and more wow; faster tape: more headroom, extended top, tighter bass.
//
// Chain: input drive > record pre-emphasis > tape saturation (soft, asymmetric, with a little magnetic memory;
//        alias-suppressed with second-order ADAA, so no oversampling is needed)
//        > playback de-emphasis > head bump and low-end loss > high-frequency loss > wow and flutter > hiss > output.
// The wow / flutter delay line adds a fixed latency (kLatencyMs), reported to the host, whether wow is used or not.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Adaa.h"

namespace oxyde
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double kLatencyMs = 4.0;

    constexpr int kNumMachines = 5;
    constexpr int kNumSpeeds = 4;
    inline const char* machineName (int m)
    {
        static const char* n[kNumMachines] = { "Swiss Studio", "Swiss Compact", "Japanese Deck", "Japanese Hi-Fi", "American Broadcast" };
        return n[std::clamp (m, 0, kNumMachines - 1)];
    }
    inline const char* speedName (int s) { static const char* n[kNumSpeeds] = { "3.75 ips", "7.5 ips", "15 ips", "30 ips" }; return n[std::clamp (s, 0, kNumSpeeds - 1)]; }
    inline double speedIps (int s) { static const double v[kNumSpeeds] = { 3.75, 7.5, 15.0, 30.0 }; return v[std::clamp (s, 0, kNumSpeeds - 1)]; }

    struct Machine
    {
        double bumpHz15, bumpDb, lowCutHz15;  // head bump and low-end loss at 15 ips
        double hfHz15;                        // -3 dB top end at 15 ips
        double headroom;                      // saturation scale (higher = cleaner)
        double asym;                          // even-harmonic amount
        double hissDb;                        // hiss level at 15 ips (dBFS)
        double wow, flutter;                  // default amounts in % of speed at 15 ips
        double emphasisDb;                    // record pre-emphasis / playback de-emphasis
    };
    inline const Machine& machine (int m)
    {
        static const Machine t[kNumMachines] = {
            {  50.0, 1.8, 18.0, 22000.0, 1.25, 0.05, -78.0, 0.03, 0.02, 6.0 },
            {  60.0, 2.4, 22.0, 20000.0, 1.05, 0.08, -72.0, 0.06, 0.04, 7.0 },
            {  70.0, 2.8, 30.0, 15000.0, 0.85, 0.12, -66.0, 0.12, 0.06, 8.0 },
            {  65.0, 2.2, 26.0, 18000.0, 0.75, 0.10, -68.0, 0.09, 0.07, 9.0 },
            {  45.0, 3.5, 16.0, 19000.0, 0.95, 0.16, -70.0, 0.05, 0.03, 6.5 },
        };
        return t[std::clamp (m, 0, kNumMachines - 1)];
    }

    struct Params
    {
        int    machine = 0, speed = 2;     // 15 ips
        double driveDb = 0.0;              // into the tape
        double bias = 0.5;                 // 0 under-biased (bright, gritty) .. 1 over-biased (dark, clean)
        double bump = 1.0;                 // head bump amount 0..2 (x the machine's)
        double wow = 1.0, flutter = 1.0;   // 0..3 (x the machine's)
        double hiss = 0.0;                 // 0..1
        double outputDb = 0.0;
        double mix = 1.0;
        bool   autoGain = true;            // undo the drive in level, so driving changes the sound, not the loudness
    };

    // RBJ biquad (transposed direct form II, double)
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() { z1 = z2 = 0; }
        void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
        { b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0; }

        void peak (double fs, double f, double q, double db)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
            set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        }
        void highShelf (double fs, double f, double db)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / fs, c = std::cos (w), s = std::sin (w);
            const double al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
            set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                 (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        }
        void lowPass (double fs, double f, double q)
        {
            const double w = 2 * pi * std::min (f, fs * 0.45) / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
            set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void highPass (double fs, double f, double q)
        {
            const double w = 2 * pi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
        }
    };

    // the tape's transfer: soft, a little asymmetric, with a small magnetic memory (hysteresis-like lag)
    inline double saturate (double x, double headroom, double asym, double& mem, double memAmt)
    {
        const double u = x / headroom + memAmt * mem;
        double y = std::tanh (u) + asym * (std::tanh (u * u * 0.5));
        mem = 0.9 * mem + 0.1 * (y - u * 0.8);
        return y * headroom;
    }

    // The same transfer, alias-suppressed without oversampling: second-order ADAA on both curves (see Adaa.h). The
    // even-harmonic curve tanh (u^2 / 2) has no closed-form antiderivative, so it uses one shared table.
    inline const ufx::adaa::TableCurve& evenCurveTable()
    {
        static const ufx::adaa::TableCurve t = [] { ufx::adaa::TableCurve c; c.build ([] (double u) { return std::tanh (u * u * 0.5); }, 64.0, 0.5); return c; }();
        return t;
    }

    struct TapeSaturator
    {
        ufx::adaa::Adaa2 odd, even;
        ufx::adaa::Compensator comp;
        ufx::adaa::Tanh tanhCurve;
        ufx::adaa::TableRef evenCurve { &evenCurveTable() };
        double mem = 0.0;

        void reset() { odd.reset (tanhCurve); even.reset (evenCurve); comp.reset(); mem = 0.0; }

        double process (double x, double headroom, double asym, double memAmt)
        {
            const double u = x / headroom + memAmt * mem;
            const double y = comp.process (odd.process (u, tanhCurve) + asym * even.process (u, evenCurve));
            mem = 0.9 * mem + 0.1 * (y - u * 0.8);
            return y * headroom;
        }
    };

    class Tape
    {
    public:
        void prepare (double sampleRate)
        {
            fs = sampleRate;
            const int maxDelay = (int) std::ceil (fs * kLatencyMs * 2.0 / 1000.0) + 8;
            for (int c = 0; c < 2; ++c) { line[c].assign ((size_t) maxDelay, 0.0f); dry[c].assign ((size_t) maxDelay, 0.0f); }
            pos = 0;
            reset();
            update (p);
        }

        int latencySamples() const { return (int) std::lround (fs * kLatencyMs / 1000.0); }

        void reset()
        {
            for (int c = 0; c < 2; ++c)
            {
                pre[c].reset(); de[c].reset(); bumpF[c].reset(); lowCut[c].reset(); hf1[c].reset(); hf2[c].reset(); hissF[c].reset();
                sat[c].reset(); dcX[c] = dcY[c] = 0.0;
                std::fill (line[c].begin(), line[c].end(), 0.0f);
                std::fill (dry[c].begin(), dry[c].end(), 0.0f);
            }
            wowPh = flutPh = 0.0; drift = 0.0;
            rng = 22222u;   // same hiss and drift after every reset, so renders repeat
        }

        void update (const Params& np)
        {
            p = np;
            const auto& m = machine (p.machine);
            const double sp = speedIps (p.speed) / 15.0;          // 0.25 .. 2
            const double bias = std::clamp (p.bias, 0.0, 1.0);
            const double emph = m.emphasisDb + (0.5 - bias) * 4.0;  // under-bias: more HF drive (bright, gritty)
            const double emphHz = 3000.0 * std::sqrt (sp);
            for (int c = 0; c < 2; ++c)
            {
                pre[c].highShelf (fs, emphHz, emph);
                de[c].highShelf (fs, emphHz, -emph);
                bumpF[c].peak (fs, m.bumpHz15 * std::sqrt (sp) * (sp < 1 ? 0.9 : 1.0), 1.2, m.bumpDb * std::clamp (p.bump, 0.0, 2.0) * (sp > 1.5 ? 0.8 : 1.0));
                lowCut[c].highPass (fs, m.lowCutHz15 * std::sqrt (sp), 0.6);
                const double hf = std::min (fs * 0.45, m.hfHz15 * std::pow (sp, 0.75) * (1.15 - 0.3 * bias));
                hf1[c].lowPass (fs, hf, 0.54);
                hf2[c].lowPass (fs, hf * 1.25, 1.3);
                hissF[c].highPass (fs, 1500.0, 0.5);
            }
            headroom = m.headroom * (0.8 + 0.2 * std::sqrt (sp)) * (0.85 + 0.3 * bias);
            asym = m.asym;
            driveG = std::pow (10.0, p.driveDb / 20.0);
            outG = std::pow (10.0, (p.outputDb - (p.autoGain ? p.driveDb * 0.85 : 0.0)) / 20.0);
            // modulation depths in seconds of delay: pitch deviation = 2 pi f A
            const double slow = 1.0 / std::sqrt (sp);
            wowA  = (m.wow * std::clamp (p.wow, 0.0, 3.0) * slow / 100.0) / (2 * pi * wowHz);
            flutA = (m.flutter * std::clamp (p.flutter, 0.0, 3.0) * slow / 100.0) / (2 * pi * flutHz);
            hissG = std::clamp (p.hiss, 0.0, 1.0) * std::pow (10.0, (m.hissDb - 10.0 * std::log2 (sp) * 0.9 + 12.0) / 20.0);
        }

        void process (float& l, float& r)
        {
            const double in[2] = { l, r };
            // modulated read position (same for both sides: it is one tape)
            wowPh += wowHz / fs; if (wowPh >= 1) wowPh -= 1;
            flutPh += flutHz / fs; if (flutPh >= 1) flutPh -= 1;
            rng = rng * 1664525u + 1013904223u;
            drift = 0.9995 * drift + 0.0005 * ((double) (rng >> 8) / 8388608.0 - 1.0);
            const double base = fs * kLatencyMs / 1000.0;
            const double mod = fs * (wowA * (std::sin (2 * pi * wowPh) + 0.6 * drift * 8.0) + flutA * std::sin (2 * pi * flutPh));
            const double d = std::clamp (base + mod, 1.0, (double) line[0].size() - 3.0);

            double out[2];
            for (int c = 0; c < 2; ++c)
            {
                double x = in[c] * driveG;
                x = pre[c].process (x);
                x = sat[c].process (x, headroom, asym, 0.15);
                x = de[c].process (x);
                // the even harmonics leave a little DC: block it
                const double y = x - dcX[c] + 0.9995 * dcY[c]; dcX[c] = x; dcY[c] = y; x = y;
                x = bumpF[c].process (lowCut[c].process (x));
                x = hf2[c].process (hf1[c].process (x));

                line[c][(size_t) pos] = (float) x;
                dry[c][(size_t) pos] = (float) in[c];
                out[c] = read (line[c], d);
                if (hissG > 0.0)
                {
                    rng = rng * 1664525u + 1013904223u;
                    out[c] += hissG * hissF[c].process ((double) (rng >> 8) / 8388608.0 - 1.0);
                }
            }
            const double wet = std::clamp (p.mix, 0.0, 1.0);
            const int n = (int) line[0].size();
            int rd = pos - latencySamples(); if (rd < 0) rd += n;
            l = (float) (wet * out[0] * outG + (1 - wet) * dry[0][(size_t) rd]);
            r = (float) (wet * out[1] * outG + (1 - wet) * dry[1][(size_t) rd]);
            if (++pos >= n) pos = 0;
        }

    private:
        double read (const std::vector<float>& b, double d) const
        {
            const int n = (int) b.size();
            double rp = (double) pos - d;
            while (rp < 0) rp += n;
            const int i0 = (int) rp;
            const double f = rp - i0;
            const int im = (i0 - 1 + n) % n, i1 = (i0 + 1) % n, i2 = (i0 + 2) % n;
            const double y0 = b[(size_t) im], y1 = b[(size_t) i0], y2 = b[(size_t) i1], y3 = b[(size_t) i2];
            // cubic (Catmull-Rom)
            return y1 + 0.5 * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0)));
        }

        Params p;
        double fs = 48000.0;
        Biquad pre[2], de[2], bumpF[2], lowCut[2], hf1[2], hf2[2], hissF[2];
        TapeSaturator sat[2];
        double dcX[2] {}, dcY[2] {};
        double headroom = 1.0, asym = 0.0, driveG = 1.0, outG = 1.0, hissG = 0.0;
        double wowA = 0.0, flutA = 0.0, wowPh = 0.0, flutPh = 0.0, drift = 0.0;
        const double wowHz = 0.8, flutHz = 9.0;
        std::vector<float> line[2], dry[2];
        int pos = 0;
        uint32_t rng = 22222u;
    };
}
