#pragma once
// GateKeeper: a gate, expander and ducker (no JUCE needed, so the tests build on their own).
//
// Signal flow, per sample:
//   sidechain (the input itself, or the external key) -> SC gain -> high-pass / low-pass -> peak detector (dB)
//   -> stereo link -> open / closed state with hysteresis -> static curve (threshold, knee, ratio, range)
//   -> hold -> attack / release smoothing -> gain on the main signal, which is delayed by the lookahead
//   -> mix (with the equally delayed dry signal) -> output gain.
//
// Modes
//   Classic   hard gate; attack and release are straight ramps in dB (the "time to fully open / close").
//   Smooth    the same gate with exponential (one-pole) curves in dB: softer tails, no clicks.
//   Expander  downward expansion with a ratio: 10 dB under the threshold at 1:3 is turned down by 20 dB.
//   Ducker    the gate turned inside out: the signal is turned down by Range while the key is over the threshold.
#include <algorithm>
#include <cmath>
#include <vector>

namespace gk
{
constexpr double pi = 3.14159265358979323846;
inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g)  { return g > 1.0e-7 ? 20.0 * std::log10 (g) : -140.0; }

enum Mode { classic = 0, smooth, expander, ducker, kNumModes };
inline const char* modeName (int m)
{
    static const char* n[] { "Classic", "Smooth", "Expander", "Ducker" };
    return m >= 0 && m < kNumModes ? n[m] : "";
}

constexpr double kMaxLookaheadMs = 10.0;
constexpr double kRangeInfinite = 100.0;   // Range at its top is a true -inf (silence)

struct Params
{
    int    mode = classic;
    double thresholdDb = -40.0;  // -80 .. 0
    double hysteresisDb = 4.0;   // 0 .. 20: once open, the gate closes only this far under the threshold
    double rangeDb = 100.0;      // 0 .. 100 (100 = -inf)
    double ratio = 4.0;          // Expander only, 1 .. 20
    double kneeDb = 0.0;         // 0 .. 24
    double attackMs = 1.0;       // 0.01 .. 250
    double holdMs = 20.0;        // 0 .. 500
    double releaseMs = 120.0;    // 5 .. 4000
    double lookaheadMs = 0.0;    // 0 .. 10 (reported to the host as latency)
    double scGainDb = 0.0;       // -24 .. +24, on the key only
    double scHpfHz = 20.0;       // 20 = off
    double scLpfHz = 20000.0;    // 20000 = off
    double link = 1.0;           // 0 .. 1 stereo link of the detector
    double mix = 1.0;            // 0 .. 1
    double outputDb = 0.0;
    bool   listen = false;       // hear the filtered key instead of the output
};

// RBJ 2nd-order filter (Butterworth Q), direct form 1 in double.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    bool active = false;
    void set (bool highPass, double fc, double fs)
    {
        fc = std::clamp (fc, 10.0, 0.45 * fs);
        const double w = 2.0 * pi * fc / fs, c = std::cos (w), s = std::sin (w), alpha = s / (2.0 * 0.70710678118654752);
        const double a0 = 1.0 + alpha;
        if (highPass) { b0 = (1.0 + c) / 2.0; b1 = -(1.0 + c); b2 = b0; }
        else          { b0 = (1.0 - c) / 2.0; b1 = 1.0 - c;    b2 = b0; }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 = -2.0 * c / a0; a2 = (1.0 - alpha) / a0;
    }
    double run (double x)
    {
        if (! active) return x;
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
    void reset() { x1 = x2 = y1 = y2 = 0; }
};

class Gate
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const int maxLa = (int) std::ceil (kMaxLookaheadMs * 0.001 * fs) + 1;
        for (auto& d : delay) d.assign ((size_t) maxLa + 1, 0.0f);
        writePos = 0;
        detRelease = std::exp (-1.0 / (0.010 * fs));   // 10 ms peak detector fall
        configured = false;
        update (p);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            env[c] = 0; red[c] = p.mode == ducker ? 0.0 : p.rangeDb; open[c] = false; holdLeft[c] = 0;
            hpf[c].reset(); lpf[c].reset();
            std::fill (delay[c].begin(), delay[c].end(), 0.0f);
        }
    }

    void update (const Params& np)
    {
        const bool filtersChanged = std::abs (np.scHpfHz - p.scHpfHz) > 1.0e-9 || std::abs (np.scLpfHz - p.scLpfHz) > 1.0e-9 || ! configured;
        p = np;
        p.rangeDb = std::clamp (p.rangeDb, 0.0, kRangeInfinite);
        p.ratio = std::max (1.0, p.ratio);
        if (filtersChanged)
            for (int c = 0; c < 2; ++c)
            {
                hpf[c].active = p.scHpfHz > 20.5;    hpf[c].set (true, p.scHpfHz, fs);
                lpf[c].active = p.scLpfHz < 19999.0; lpf[c].set (false, p.scLpfHz, fs);
            }
        configured = true;
        la = std::clamp ((int) std::lround (p.lookaheadMs * 0.001 * fs), 0, (int) delay[0].size() - 2);
        holdSamples = (int) std::lround (p.holdMs * 0.001 * fs);
        attCoef = std::exp (-1.0 / (std::max (0.01, p.attackMs) * 0.001 * fs));
        relCoef = std::exp (-1.0 / (std::max (1.0, p.releaseMs) * 0.001 * fs));
        // Classic: straight ramps across the whole range (at least 24 dB so short ranges still move at a sensible speed)
        const double span = std::max (24.0, std::min (p.rangeDb, 80.0));
        attStep = span / std::max (1.0, p.attackMs * 0.001 * fs);
        relStep = span / std::max (1.0, p.releaseMs * 0.001 * fs);
        scGain = dbToGain (p.scGainDb);
        outGain = dbToGain (p.outputDb);
    }

    int latencySamples() const { return la; }

    // The static curve on its own: how many dB the gate turns down for a key level (dB), when open or closed.
    double staticReduction (double levelDb, bool isOpen) const
    {
        const double thr = isOpen ? p.thresholdDb - p.hysteresisDb : p.thresholdDb;
        const double under = thr - levelDb, k = p.kneeDb;
        double r;
        if (p.mode == expander)
        {
            const double slope = p.ratio - 1.0;
            if (k <= 0.0)              r = under > 0.0 ? under * slope : 0.0;
            else if (under <= -k / 2)  r = 0.0;
            else if (under >= k / 2)   r = under * slope;
            else                       r = slope * (under + k / 2) * (under + k / 2) / (2.0 * k);
            r = std::min (r, p.rangeDb);
        }
        else
        {
            double t;
            if (k <= 0.0) t = under > 0.0 ? 1.0 : 0.0;
            else { t = std::clamp ((under + k / 2) / k, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t); }
            r = t * p.rangeDb;
        }
        return r;
    }

    // l, r: the main signal (changed in place).  kl, kr: the key (the main input itself, or the external sidechain).
    void process (float& l, float& r, float kl, float kr)
    {
        double lvl[2];
        float* io[2] { &l, &r };
        const double key[2] { kl * scGain, kr * scGain };
        for (int c = 0; c < 2; ++c)
        {
            const double k = lpf[c].run (hpf[c].run (key[c]));
            lastKey[c] = (float) k;
            const double a = std::abs (k);
            env[c] = a > env[c] ? a : env[c] * detRelease;
            lvl[c] = gainToDb (env[c]);
        }
        const double mx = std::max (lvl[0], lvl[1]);
        lastKeyDb = mx;
        double worst = 0.0;
        bool anyOpen = false;
        for (int c = 0; c < 2; ++c)
        {
            const double level = (1.0 - p.link) * lvl[c] + p.link * mx;
            const double thr = open[c] ? p.thresholdDb - p.hysteresisDb : p.thresholdDb;
            open[c] = level >= thr;
            double target;
            if (open[c]) { holdLeft[c] = holdSamples; target = 0.0; }
            else if (holdLeft[c] > 0) { --holdLeft[c]; target = 0.0; }
            else target = staticReduction (level, false);

            // red[c]: the gate's own reduction (0 = open).  Opening (less reduction) uses Attack, closing uses Release.
            double& g = red[c];
            if (p.mode == classic)
                g = target < g ? std::max (target, g - attStep) : std::min (target, g + relStep);
            else
                g = target + (g - target) * (target < g ? attCoef : relCoef);

            const double applied = p.mode == ducker ? p.rangeDb - g : g;
            const double gain = (applied >= kRangeInfinite - 1.0e-6) ? 0.0 : dbToGain (-applied);
            worst = std::max (worst, applied);
            anyOpen = anyOpen || (p.mode == ducker ? g < p.rangeDb * 0.5 : g < 1.0);

            // lookahead: the main signal is delayed, the key is not
            auto& d = delay[c];
            const int size = (int) d.size();
            d[(size_t) writePos] = *io[c];
            int rp = writePos - la; if (rp < 0) rp += size;
            const double dry = d[(size_t) rp];
            const double y = p.listen ? lastKey[c] : dry * ((1.0 - p.mix) + p.mix * gain) * outGain;
            *io[c] = (float) y;
        }
        if (++writePos >= (int) delay[0].size()) writePos = 0;
        lastReduction = worst;
        lastOpen = anyOpen;
    }

    double lastReductionDb() const { return lastReduction; }   // dB the signal is turned down by (>= 0)
    double lastKeyLevelDb() const { return lastKeyDb; }
    bool isOpen() const { return lastOpen; }                     // Ducker: true while ducking
    const Params& params() const { return p; }

private:
    Params p;
    bool configured = false;
    double fs = 48000.0;
    Biquad hpf[2], lpf[2];
    double env[2] {}, red[2] { 100.0, 100.0 };
    bool open[2] {};
    int holdLeft[2] {};
    float lastKey[2] {};
    std::vector<float> delay[2] { std::vector<float> (2, 0.0f), std::vector<float> (2, 0.0f) };
    int writePos = 0, la = 0, holdSamples = 0;
    double detRelease = 0.99, attCoef = 0, relCoef = 0, attStep = 1, relStep = 1, scGain = 1, outGain = 1;
    double lastReduction = 0, lastKeyDb = -140;
    bool lastOpen = false;
};
} // namespace gk
