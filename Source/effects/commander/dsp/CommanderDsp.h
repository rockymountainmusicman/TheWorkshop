#pragma once

// TheCommander: an FET compander (JUCE-free so it can be tested on its own).
//
// A fast field-effect-transistor style peak compressor and a downward expander in one box:
//   Compress  - the FET compressor alone: very fast attack (20 us .. 800 us), program release (50 ms .. 1.1 s),
//               ratios 2, 4, 8, 12, 20 and ALL (every ratio button held in: a hard, slamming ratio with extra drive).
//   Expand    - the downward expander alone: quiet parts below its threshold are turned down further (noise, bleed).
//   Compand   - both: loud parts are held down, quiet parts pushed down, for a dense, quiet-floored sound.
// INPUT drives the signal into the compressor (as on the classic FET units the threshold is reached by turning the input up;
// a threshold control is there too), OUTPUT sets the level after it. COLOUR adds the FET's harmonic grain, which grows with
// gain reduction. Sidechain high-pass keeps the low end from pumping, MIX gives parallel compression, LINK couples the sides.
#include <algorithm>
#include <cmath>
#include "Adaa.h"

namespace cmdr
{
    constexpr double pi = 3.14159265358979323846;

    enum Mode { compress = 0, expand = 1, compand = 2 };
    constexpr int kNumModes = 3;
    inline const char* modeName (int m) { return m == expand ? "Expand" : m == compand ? "Compand" : "Compress"; }

    constexpr int kNumRatios = 6;
    inline double ratioValue (int i) { static const double r[kNumRatios] = { 2.0, 4.0, 8.0, 12.0, 20.0, 40.0 }; return r[std::clamp (i, 0, kNumRatios - 1)]; }
    inline const char* ratioName (int i) { static const char* n[kNumRatios] = { "2:1", "4:1", "8:1", "12:1", "20:1", "ALL" }; return n[std::clamp (i, 0, kNumRatios - 1)]; }

    struct Params
    {
        int    mode = compress;
        double inputDb = 0.0, outputDb = 0.0;
        double thresholdDb = -18.0;          // compressor
        int    ratio = 1;                    // index: 4:1
        double attackMs = 0.2, releaseMs = 250.0;
        double expThresholdDb = -50.0, expRatio = 2.0, expRangeDb = 40.0;
        double colour = 0.35;                // 0..1
        double scHpfHz = 20.0;
        double mix = 1.0;                    // 0..1
        bool   link = true;
    };

    inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
    inline double gainToDb (double g)  { return 20.0 * std::log10 (std::max (g, 1e-9)); }

    // static curve: gain change in dB (<= 0) for a detector level in dB
    inline double gainComputer (const Params& p, double levelDb)
    {
        double g = 0.0;
        if (p.mode != expand)
        {
            const double r = ratioValue (p.ratio), knee = p.ratio == kNumRatios - 1 ? 2.0 : 6.0;
            const double over = levelDb - p.thresholdDb;
            if (2.0 * over > knee)        g += -over * (1.0 - 1.0 / r);
            else if (2.0 * over > -knee)  g += -(1.0 - 1.0 / r) * (over + knee / 2.0) * (over + knee / 2.0) / (2.0 * knee);
        }
        if (p.mode != compress)
        {
            const double under = p.expThresholdDb - levelDb;
            if (under > 0.0) g -= std::min (p.expRangeDb, under * (std::max (1.0, p.expRatio) - 1.0));
        }
        return g;
    }

    class OnePoleHp
    {
    public:
        void set (double fc, double fs) { a = std::exp (-2.0 * pi * std::clamp (fc, 5.0, fs * 0.45) / fs); }
        double process (double x) { const double y = a * (yPrev + x - xPrev); xPrev = x; yPrev = y; return y; }
        void reset() { xPrev = yPrev = 0.0; }
    private:
        double a = 0.999, xPrev = 0.0, yPrev = 0.0;
    };

    class Compander
    {
    public:
        void prepare (double sampleRate)
        {
            fs = sampleRate;
            for (int c = 0; c < 2; ++c) { env[c] = -120.0; gr[c] = 0.0; sc[c].reset(); dc[c].reset(); colourShaper[c].prepare (fs, kColourSplitHz); }
            update (p);
        }

        void update (const Params& np)
        {
            p = np;
            const double atk = std::clamp (p.attackMs, 0.02, 0.8) * 0.001, rel = std::clamp (p.releaseMs, 50.0, 1100.0) * 0.001;
            aAtt = std::exp (-1.0 / (atk * fs));
            aRel = std::exp (-1.0 / (rel * fs));
            aRelFast = std::exp (-1.0 / (rel * 0.35 * fs));   // the FET's program release: short peaks recover faster
            for (int c = 0; c < 2; ++c) { sc[c].set (p.scHpfHz, fs); dc[c].set (8.0, fs); }
            inG = dbToGain (p.inputDb + (p.ratio == kNumRatios - 1 && p.mode != expand ? 3.0 : 0.0));
            outG = dbToGain (p.outputDb);
        }

        // one stereo sample in place; returns nothing, gain reduction is in lastGrDb()
        void process (float& l, float& r)
        {
            const double x[2] = { (double) l * inG, (double) r * inG };
            double lvl[2];
            for (int c = 0; c < 2; ++c) lvl[c] = gainToDb (std::abs (sc[c].process (x[c])) + 1e-12);
            if (p.link) lvl[0] = lvl[1] = std::max (lvl[0], lvl[1]);

            double y[2];
            for (int c = 0; c < 2; ++c)
            {
                // peak detector in dB: fast up, program-dependent down
                const double a = lvl[c] > env[c] ? aAtt : (gr[c] < -6.0 ? aRelFast : aRel);
                env[c] = a * env[c] + (1.0 - a) * lvl[c];
                const double target = gainComputer (p, env[c]);
                gr[c] = target;
                const double g = dbToGain (gr[c]);
                double s = x[c] * g;
                // the colour's distortion part, alias-suppressed without oversampling (see Adaa.h): ADAA on the band below
                // 8 kHz, whose new harmonics can be heard; above it every new harmonic would land past 20 kHz and fold
                // back as aliasing, so that band only gets the colour's gain. It runs every sample so its history stays
                // continuous when the colour fades in and out
                const double colour = colourShaper[c].process (s);

                // FET colour: second and third harmonics that grow with the gain reduction
                const double k = p.colour * (0.25 + std::min (1.0, -gr[c] / 20.0)) * (p.ratio == kNumRatios - 1 ? 1.6 : 1.0);
                if (k > 0.0)
                {
                    s = s + k * colour;        // = k (0.12 c^2 - 0.08 c^3), c = s clamped to +-2
                    s = dc[c].process (s);
                }
                y[c] = s * outG;
            }
            const double wet = std::clamp (p.mix, 0.0, 1.0);
            l = (float) (wet * y[0] + (1.0 - wet) * (double) l);
            r = (float) (wet * y[1] + (1.0 - wet) * (double) r);
            lastGr = std::min (gr[0], gr[1]);
        }

        double lastGrDb() const { return lastGr; }

    private:
        Params p;
        double fs = 48000.0, aAtt = 0.0, aRel = 0.0, aRelFast = 0.0, inG = 1.0, outG = 1.0;
        double env[2] { -120.0, -120.0 }, gr[2] {}, lastGr = 0.0;
        OnePoleHp sc[2], dc[2];
        static constexpr double kColourSplitHz = 8000.0;
        ufx::adaa::SplitShaper<ufx::adaa::PolyColour> colourShaper[2];
    };
}
