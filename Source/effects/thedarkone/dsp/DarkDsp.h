#pragma once

// TheDarkOne: a two-stage mastering compressor (an optical stage, then a discrete VCA stage) into switchable output transformer
// models (Nickel, Iron, Steel). An independent design, built from how this kind of unit is described and measured. JUCE-free.
//
//   Optical   fixed 2:1 ratio with a wide soft knee, about 10 ms attack and a two-stage release: the first half of the gain
//             reduction comes back in about 60 ms, the rest slowly; the longer and harder it has been working, the slower
//             (0.5 to 5 s), as a light-dependent resistor remembers. Threshold and make-up Gain only.
//   Discrete  feed-forward VCA: threshold, ratio 1.2:1 .. 6:1 and Flood (about 20:1), stepped attack 0.1 .. 30 ms, stepped
//             recover 0.1 .. 1.2 s or Dual (two-stage, like the optical), make-up gain.
//   Sidechain high-pass (off, 90 Hz, 150 Hz) for both stages, so the low end does not pump the mix.
//   Transformers  Nickel: cleanest, natural lows, a touch of air. Iron: a Class-A stage with even harmonics and a lift around
//             110 Hz. Steel: the most colour, low-frequency core saturation and a lift around 40 Hz. Transformer saturation grows
//             as the level rises and is strongest in the lows, as in real iron.
// Stereo (one gain reduction for both sides, from the louder) or dual mono (each side its own). Runs at the host rate:
// the transformer curves are alias-suppressed with ADAA (Adaa.h) instead of oversampling. 0 dBFS = +18 dBu: the transformers start to colour above about -12 dBFS.
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>
#include "Adaa.h"

namespace dark
{
    constexpr double kPi = 3.141592653589793;

    constexpr double kRatios[6]   = { 1.2, 2.0, 3.0, 4.0, 6.0, 20.0 };
    constexpr double kAttackMs[6] = { 0.1, 0.5, 1.0, 5.0, 10.0, 30.0 };
    constexpr double kRecoverS[6] = { 0.1, 0.25, 0.5, 0.8, 1.2, -1.0 };     // -1 = Dual
    constexpr double kScHpf[3]    = { 0.0, 90.0, 150.0 };
    enum Transformer { nickel = 0, iron = 1, steel = 2 };

    struct Settings
    {
        bool optoOn = true;
        double optoThresholdDb = -18.0;   // -40 .. 0
        double optoGainDb = 0.0;          // 0 .. 20
        bool discreteOn = true;
        double discreteThresholdDb = -12.0;
        int ratio = 1, attack = 3, recover = 5;
        double discreteGainDb = 0.0;
        bool dualMono = false;
        int sidechainHpf = 0;
        int transformer = nickel;
        double inputDb = 0.0, outputDb = 0.0, mix = 1.0;
    };

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        bool on = false;
        void reset() { z1 = z2 = 0; }
        double process (double x)
        {
            if (! on) return x;
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; on = true; }
        void highpass (double fs, double f, double q = 0.7071)
        {
            if (f <= 0) { on = false; return; }
            const double w = 2 * kPi * f / fs, c = std::cos (w), a = std::sin (w) / (2 * q);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a);
        }
        void peak (double fs, double f, double q, double db)
        {
            if (std::abs (db) < 1e-3) { on = false; return; }
            const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / fs, c = std::cos (w), a = std::sin (w) / (2 * q);
            set (1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A);
        }
        void highShelf (double fs, double f, double db)
        {
            if (std::abs (db) < 1e-3) { on = false; return; }
            const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), s = std::sin (w);
            const double alpha = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * alpha;
            set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                 (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        }
    };

    inline double toDb (double g) { return 20.0 * std::log10 (std::max (g, 1e-12)); }
    inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }

    // gain reduction (dB, positive) of a compressor curve with a soft knee
    inline double curve (double levelDb, double thresholdDb, double ratio, double kneeDb)
    {
        const double over = levelDb - thresholdDb, slope = 1.0 - 1.0 / ratio;
        if (over <= -kneeDb * 0.5) return 0.0;
        if (over >= kneeDb * 0.5) return over * slope;
        const double t = over + kneeDb * 0.5;
        return slope * t * t / (2.0 * kneeDb);
    }

    class Compressor
    {
    public:
        void prepare (double sampleRate)
        {
            fs = sampleRate;
            for (auto& c : ch) c = {};
            update();
        }

        void setSettings (const Settings& n)
        {
            const bool filters = n.sidechainHpf != s.sidechainHpf || n.transformer != s.transformer;
            s = n;
            if (filters) update();
        }
        const Settings& settings() const { return s; }

        void reset() { for (auto& c : ch) { const auto keep = c.scHp; c = {}; c.scHp = keep; c.scHp.reset(); } update(); }

        // the meters (dB of gain reduction, largest of the two sides since the last read)
        std::atomic<float> optoGr { 0.0f }, discreteGr { 0.0f };

        void process (double* l, double* r, int n)
        {
            const double in = fromDb (s.inputDb), optoMake = fromDb (s.optoGainDb), discMake = fromDb (s.discreteGainDb), out = fromDb (s.outputDb);
            const double mix = std::clamp (s.mix, 0.0, 1.0);
            const double ratio = kRatios[std::clamp (s.ratio, 0, 5)];
            const double attackMs = kAttackMs[std::clamp (s.attack, 0, 5)];
            const double recoverS = kRecoverS[std::clamp (s.recover, 0, 5)];
            const double aOptoAtt = coeff (0.010), aOptoFast = coeff (0.060), aDiscAtt = coeff (attackMs * 0.001);
            const double aDiscRel = recoverS > 0 ? coeff (recoverS) : coeff (0.1);
            const double aRms = coeff (0.005), aPeakRel = coeff (0.005);
            float oMax = optoGr.load(), dMax = discreteGr.load();

            for (int i = 0; i < n; ++i)
            {
                double x[2] = { l[i] * in, r[i] * in };
                const double dry[2] = { x[0], x[1] };

                // --- optical stage
                if (s.optoOn)
                {
                    double target[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        auto& st = ch[(size_t) c];
                        const double sc = st.scHp.process (x[c]);
                        st.rms += (sc * sc - st.rms) * aRms;
                        target[c] = curve (10.0 * std::log10 (st.rms * 2.0 + 1e-24), s.optoThresholdDb, 2.0, 12.0);
                    }
                    if (! s.dualMono) target[0] = target[1] = std::max (target[0], target[1]);
                    for (int c = 0; c < 2; ++c)
                    {
                        auto& st = ch[(size_t) c];
                        const double gr = optoStep (st.optoFast, st.optoSlow, st.optoMemory, target[c], aOptoAtt, aOptoFast);
                        x[c] *= fromDb (-gr) * optoMake;
                        oMax = std::max (oMax, (float) gr);
                    }
                }

                // --- discrete (VCA) stage
                if (s.discreteOn)
                {
                    double target[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        auto& st = ch[(size_t) c];
                        const double sc = st.scHp2.process (x[c]);
                        st.peak = std::max (std::abs (sc), st.peak + (0.0 - st.peak) * aPeakRel);
                        target[c] = curve (toDb (st.peak), s.discreteThresholdDb, ratio, 4.0);
                    }
                    if (! s.dualMono) target[0] = target[1] = std::max (target[0], target[1]);
                    for (int c = 0; c < 2; ++c)
                    {
                        auto& st = ch[(size_t) c];
                        double gr;
                        if (recoverS < 0) gr = optoStep (st.discFast, st.discSlow, st.discMemory, target[c], aDiscAtt, coeff (0.1));
                        else
                        {
                            st.disc += (target[c] - st.disc) * (target[c] > st.disc ? aDiscAtt : aDiscRel);
                            gr = st.disc;
                        }
                        x[c] *= fromDb (-gr) * discMake;
                        dMax = std::max (dMax, (float) gr);
                    }
                }

                // --- output transformer, then mix with the (input-trimmed) dry signal and the output level
                for (int c = 0; c < 2; ++c)
                {
                    const double y = transformer (ch[(size_t) c], x[c]);
                    // the dry side through the same (flat) linear response as the saturating wet side, so the blend
                    // does not comb at high frequencies
                    const double d = ch[(size_t) c].dryMatch.process (dry[c]);
                    const double o = (mix * y + (1.0 - mix) * d) * out;
                    (c == 0 ? l : r)[i] = o;
                }
            }
            optoGr.store (oMax);
            discreteGr.store (dMax);
        }

        // steady-state response of the transformer's EQ (for the tests)
        double transformerEqDb (double hz) const
        {
            const auto& c = ch[0];
            double re = 1, im = 0;
            for (const Biquad* b : { &c.eq1, &c.eq2 })
            {
                if (! b->on) continue;
                const double w = 2 * kPi * hz / fs;
                const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
                const double nr = b->b0 + b->b1 * cr + b->b2 * c2r, ni = b->b1 * ci + b->b2 * c2i;
                const double dr = 1 + b->a1 * cr + b->a2 * c2r, di = b->a1 * ci + b->a2 * c2i;
                const double hr = (nr * dr + ni * di) / (dr * dr + di * di), hi = (ni * dr - nr * di) / (dr * dr + di * di);
                const double tr = re * hr - im * hi, ti = re * hi + im * hr;
                re = tr; im = ti;
            }
            return 10.0 * std::log10 (re * re + im * im);
        }

    private:
        struct Channel
        {
            Biquad scHp, scHp2, eq1, eq2, dcBlock;
            double rms = 0, peak = 0, disc = 0;
            double optoFast = 0, optoSlow = 0, optoMemory = 0;
            double discFast = 0, discSlow = 0, discMemory = 0;
            double low = 0;                                   // low band for the core saturation
            ufx::adaa::Shaper<ufx::adaa::TanhResidual> core;
            ufx::adaa::Shaper<ufx::adaa::Square> evenBend;
            ufx::adaa::Shaper<ufx::adaa::KneeLimit> limit { ufx::adaa::KneeLimit { 1.6, 0.8 } };
            ufx::adaa::LinearMatch dryMatch;
        };

        double coeff (double seconds) const { return 1.0 - std::exp (-1.0 / (std::max (seconds, 1e-6) * fs)); }

        // two-stage release: half the gain reduction follows a fast release, half a slow one whose time grows with use
        double optoStep (double& fast, double& slow, double& memory, double target, double aAtt, double aFast)
        {
            const double slowTime = 0.5 + 4.5 * memory;
            const double aSlow = coeff (slowTime);
            fast += (target - fast) * (target > fast ? aAtt : aFast);
            slow += (target - slow) * (target > slow ? aAtt : aSlow);
            const double gr = 0.5 * (fast + slow);
            memory += gr > 2.0 ? (1.0 - memory) / (10.0 * fs) : -memory / (30.0 * fs);
            return gr;
        }

        void update()
        {
            for (auto& c : ch)
            {
                c.scHp.highpass (fs, kScHpf[std::clamp (s.sidechainHpf, 0, 2)]);
                c.scHp2 = c.scHp;
                c.scHp2.reset();
                switch (s.transformer)
                {
                    case iron:  c.eq1.peak (fs, 110.0, 0.9, 1.0);  c.eq2.highShelf (fs, 14000.0, -0.3); break;
                    case steel: c.eq1.peak (fs, 40.0, 0.8, 1.3);   c.eq2.highShelf (fs, 9000.0, 0.4);   break;
                    default:    c.eq1.on = false;                   c.eq2.highShelf (fs, 12000.0, 0.8);  break;
                }
                c.dcBlock.highpass (fs, 5.0);
            }
        }

        // core saturation in the low band (odd harmonics, strongest in the lows), Class-A asymmetry (even harmonics),
        // the transformer's EQ, and a soft limit at the output stage's headroom
        double transformer (Channel& c, double x)
        {
            static const double drive[3] = { 0.35, 0.8, 1.6 };       // low-band core saturation
            static const double even[3]  = { 0.0, 0.07, 0.035 };     // Class-A asymmetry
            const int t = std::clamp (s.transformer, 0, 2);
            const double aLow = 1.0 - std::exp (-2 * kPi * 160.0 / fs);
            c.low += (x - c.low) * aLow;
            const double d = drive[t];
            // every curve is alias-suppressed without oversampling (second-order ADAA, see Adaa.h). The two colour
            // stages add only their distortion part through ADAA, so the clean signal keeps its exact phase.
            if (c.core.curve.d != d) { c.core.curve.d = d; c.core.curveChanged(); }
            double y = x + c.core.process (c.low);               // = x - low + tanh (low d) / d
            y += even[t] * c.evenBend.process (y);               // = y + even y^2
            y = c.dcBlock.process (y);
            y = c.eq2.process (c.eq1.process (y));
            return c.limit.process (y);                          // = headroom (y)
        }

        // the output stage: clean up to about +20 dBu, then a smooth knee to its +22 dBu limit
        static double headroom (double y)
        {
            constexpr double limit = 1.6, knee = 0.8;
            const double a = std::abs (y) / limit;
            if (a <= knee) return y;
            return std::copysign ((knee + (1.0 - knee) * std::tanh ((a - knee) / (1.0 - knee))) * limit, y);
        }

        double fs = 96000.0;
        Settings s;
        std::array<Channel, 2> ch;
    };
}
