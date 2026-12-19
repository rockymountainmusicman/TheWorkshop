#pragma once
// ---------------------------------------------------------------------------
//  LevelRider.h  -  VU metering and automatic gain staging
//
//  JUCE-free so it can be unit-tested with a plain compiler.
//
//    input -> [input VU] -> loudness (K-weighted) -> gain rider -> gain
//          -> lookahead peak limiter -> [output VU] -> output
//
//  VU meter: average-rectified signal through a second-order system tuned to
//  the classic ballistics (99% in 300 ms, about 1.5% overshoot).
//  Gain rider: slow, gated, deadbanded gain control that steers the K-weighted
//  short-term loudness to a target given in VU relative to a chosen 0 VU level.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include <vector>

namespace steward
{
constexpr double pi = 3.14159265358979323846;

inline double dbToLin (double db) { return std::exp (db * 0.11512925464970229); }
inline double linToDb (double x)  { return 20.0 * std::log10 (std::max (x, 1.0e-12)); }

// --------------------------------- biquad ----------------------------------
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0.0; }
    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

inline double biquadMagnitude (const Biquad& c, double f, double fs)
{
    const double w = 2.0 * pi * f / fs;
    const double cr = std::cos (w), sr = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
    const double nr = c.b0 + c.b1 * cr + c.b2 * c2, ni = -(c.b1 * sr + c.b2 * s2);
    const double dr = 1.0 + c.a1 * cr + c.a2 * c2,   di = -(c.a1 * sr + c.a2 * s2);
    return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
}

// K-weighting (ITU-R BS.1770): high-shelf pre-filter ...
inline Biquad kShelf (double fs)
{
    const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
    const double K = std::tan (pi * f0 / fs);
    const double Vh = std::pow (10.0, G / 20.0);
    const double Vb = std::pow (Vh, 0.4996667741545416);
    const double a0 = 1.0 + K / Q + K * K;
    Biquad b;
    b.b0 = (Vh + Vb * K / Q + K * K) / a0;
    b.b1 = 2.0 * (K * K - Vh) / a0;
    b.b2 = (Vh - Vb * K / Q + K * K) / a0;
    b.a1 = 2.0 * (K * K - 1.0) / a0;
    b.a2 = (1.0 - K / Q + K * K) / a0;
    return b;
}

// ... and the RLB high-pass
inline Biquad kHighpass (double fs)
{
    const double f0 = 38.13547087602444, Q = 0.5003270373238773;
    const double K = std::tan (pi * f0 / fs);
    const double a0 = 1.0 + K / Q + K * K;
    Biquad b;
    b.b0 = 1.0; b.b1 = -2.0; b.b2 = 1.0;
    b.a1 = 2.0 * (K * K - 1.0) / a0;
    b.a2 = (1.0 - K / Q + K * K) / a0;
    return b;
}

// ------------------------------- VU meter ----------------------------------
// H(s) = w0^2 / (s^2 + 2 z w0 s + w0^2); z = 0.8 and w0 = 13.1 rad/s give a
// 99% rise at 300 ms with 1.5% overshoot.
constexpr double vuZeta = 0.8, vuOmega0 = 13.1021;

class VuMeter
{
public:
    void prepare (double fs)
    {
        const double k = 2.0 * fs, k2 = k * k, n0 = vuOmega0 * vuOmega0;
        const double A0 = k2 + 2.0 * vuZeta * vuOmega0 * k + n0;
        bq.b0 = n0 / A0; bq.b1 = 2.0 * n0 / A0; bq.b2 = n0 / A0;
        bq.a1 = 2.0 * (n0 - k2) / A0;
        bq.a2 = (k2 - 2.0 * vuZeta * vuOmega0 * k + n0) / A0;
        bq.reset();
    }
    void reset() { bq.reset(); }

    // rectified (non-negative) level in, meter deflection out
    double process (double rectified) { return bq.process (rectified); }

    // deflection -> VU, where a sine at refDbfs RMS reads 0 VU
    static double toVu (double deflection, double refDbfs)
    {
        const double cal = (2.0 * std::sqrt (2.0) / pi) * dbToLin (refDbfs);   // average of |sine| at that RMS
        return std::max (linToDb (deflection / cal), -60.0);
    }

private:
    Biquad bq;
};

// --------------------------- lookahead limiter -----------------------------
class LookaheadLimiter
{
public:
    void prepare (double fs, double lookaheadSeconds = 0.0015)
    {
        n = std::max (2, (int) std::lround (lookaheadSeconds * fs));
        for (auto& d : delay) d.assign ((size_t) n, 0.0);
        needRing.assign ((size_t) n, 1.0);
        avgRing.assign ((size_t) n, 1.0);
        avgSum = (double) n;
        w = 0;
        relGain = 1.0;
        aRel = 1.0 - std::exp (-1.0 / (0.080 * fs));
    }

    int getLatencySamples() const { return n - 1; }
    double getReductionDb() const { return -linToDb (relGain); }

    // in place; enabled = false keeps the delay (constant latency) but never reduces gain
    void process (double* x, int channels, double ceilingLin, bool enabled)
    {
        double pk = 0.0;
        for (int c = 0; c < channels; ++c) pk = std::max (pk, std::abs (x[c]));
        const double need = (enabled && pk > ceilingLin) ? ceilingLin / pk : 1.0;

        needRing[(size_t) w] = need;
        double m = 1.0;
        for (int i = 0; i < n; ++i) m = std::min (m, needRing[(size_t) i]);

        avgSum += m - avgRing[(size_t) w];
        avgRing[(size_t) w] = m;
        const double smooth = avgSum / (double) n;

        if (smooth < relGain) relGain = smooth;
        else                  relGain += (smooth - relGain) * aRel;

        const int readIdx = (w + 1) % n;     // oldest sample = delayed by n - 1
        for (int c = 0; c < channels; ++c)
        {
            delay[c][(size_t) w] = x[c];
            x[c] = delay[c][(size_t) readIdx] * relGain;
        }
        w = (w + 1) % n;
    }

private:
    int n = 72, w = 0;
    std::vector<double> delay[2], needRing, avgRing;
    double avgSum = 72.0, relGain = 1.0, aRel = 0.001;
};

// ------------------------------- the leveler -------------------------------
struct Params
{
    bool   active = true;          // false: unity gain, no limiting (meters keep running)
    bool   autoLevel = true;
    bool   limiter = true;
    double targetVu = 0.0;         // average level to hold, in VU
    double refDbfs = -18.0;        // what 0 VU means
    double speed = 0.5;            // 0..1
    double rangeDb = 12.0;         // maximum boost / cut
    double manualDb = 0.0;         // used when autoLevel is off
    double ceilingDb = -1.0;
    double gateLufs = -50.0;       // below this the rider holds its gain
};

class LevelRider
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (int c = 0; c < 2; ++c) { kS[c] = kShelf (fs); kH[c] = kHighpass (fs); }
        inMeter.prepare (fs);
        outMeter.prepare (fs);
        limiter.prepare (fs);
        aM = 1.0 - std::exp (-1.0 / (0.4 * fs));
        aS = 1.0 - std::exp (-1.0 / (3.0 * fs));
        aG = 1.0 - std::exp (-1.0 / (0.05 * fs));
        dt = 32.0 / fs;
        reset();
        current = target;
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { kS[c].reset(); kH[c].reset(); }
        inMeter.reset(); outMeter.reset();
        msM = msS = msG = 0.0; frames = 0.0; wasOpen = false; holding = false; closedTime = 0.0;
        gainDb = 0.0; gainLin = 1.0; counter = 0;
        inEnv = outEnv = 0.0; peakOut = 0.0;
    }

    void setTarget (const Params& p) { target = p; }

    // one frame (n = 1 or 2 channels), in place
    void processFrame (double* x, int n)
    {
        // input meter
        double rect = 0.0, pw = 0.0;
        for (int c = 0; c < n; ++c)
        {
            rect += std::abs (x[c]);
            const double k = kH[c].process (kS[c].process (x[c]));
            pw += k * k;
        }
        inEnv = inMeter.process (rect / n);
        pw /= n;

        // loudness integrators (momentary 0.4 s, short-term 3 s); warm start so the first seconds are not biased
        frames += 1.0;
        msM += (pw - msM) * std::max (aM, 1.0 / frames);
        msG += (pw - msG) * std::max (aG, 1.0 / frames);
        if (wasOpen) msS += (pw - msS) * aS;

        if ((counter++ & 31) == 0) updateGain();

        // gain, limiter, output meter
        double rectOut = 0.0;
        for (int c = 0; c < n; ++c) x[c] *= gainLin;
        limiter.process (x, n, dbToLin (current.ceilingDb), current.limiter && current.active);
        for (int c = 0; c < n; ++c)
        {
            rectOut += std::abs (x[c]);
            peakOut = std::max (peakOut, std::abs (x[c]));
        }
        outEnv = outMeter.process (rectOut / n);
    }

    double getInputVu()  const { return VuMeter::toVu (inEnv,  current.refDbfs); }
    double getOutputVu() const { return VuMeter::toVu (outEnv, current.refDbfs); }
    double getGainDb() const { return gainDb; }
    double getLimiterReductionDb() const { return limiter.getReductionDb(); }
    bool   isHolding() const { return holding; }
    int    getLatencySamples() const { return limiter.getLatencySamples(); }
    double takePeakOut() { const double p = peakOut; peakOut = 0.0; return p; }
    double getMomentaryLufs() const { return lufs (msM); }
    double getShortTermLufs() const { return lufs (msS); }

private:
    static double lufs (double ms) { return -0.691 + 10.0 * std::log10 (ms + 1.0e-15); }

    void updateGain()
    {
        current = target;   // control values are applied directly; the gain itself is slew limited

        // Gate: closed in silence, and closed during pauses that fall well below the recent average,
        // so the rider holds its gain instead of chasing the pause. If the level stays low for a while it is
        // treated as a new, quieter scene and the estimate restarts from the current level.
        const double lm = lufs (msM), lg = lufs (msG);
        double ls = lufs (msS);
        const bool loudEnough = lg >= current.gateLufs;
        const bool nearRecent = msS <= 0.0 || lg >= ls - 12.0;
        const bool newScene = ! wasOpen && closedTime > 1.5 && lm >= current.gateLufs;
        const bool open = loudEnough && (nearRecent || newScene);
        if (open && ! wasOpen && (msS <= 0.0 || newScene)) msS = msM;
        closedTime = open ? 0.0 : closedTime + dt * 32.0;
        wasOpen = open;
        ls = lufs (msS);

        double wanted = 0.0, rateUp = 60.0, rateDown = 60.0;
        holding = false;

        if (! current.active)
        {
            wanted = 0.0;
        }
        else if (! current.autoLevel)
        {
            wanted = current.manualDb;
        }
        else if (! open)
        {
            holding = true;
            wanted = gainDb;
        }
        else
        {
            const double goal = current.refDbfs + current.targetVu;
            const double est = std::abs (lm - ls) > 6.0 ? lm : ls;        // big jump: trust the fast measure
            wanted = std::clamp (goal - est, -current.rangeDb, current.rangeDb);

            double err = wanted - gainDb;
            const double dead = 0.25;                                      // ignore tiny deviations
            err = (std::abs (err) <= dead) ? 0.0 : err - std::copysign (dead, err);
            wanted = gainDb + err;

            rateUp = std::pow (12.0, current.speed);                       // 1 .. 12 dB/s
            rateDown = 2.0 * rateUp;                                       // cut faster than boost
            const double scale = 1.0 + std::min (std::abs (err) / 6.0, 3.0);   // far from target: speed up
            rateUp *= scale; rateDown *= scale;
        }

        const double err = wanted - gainDb;
        const double step = err > 0.0 ? std::min (err, rateUp * dt) : std::max (err, -rateDown * dt);
        gainDb += step;
        gainDb = std::clamp (gainDb, -48.0, 48.0);
        gainLin = dbToLin (gainDb);
    }

    double fs = 48000.0, dt = 0.001;
    Params target, current;
    Biquad kS[2], kH[2];
    VuMeter inMeter, outMeter;
    LookaheadLimiter limiter;
    double aM = 0.0001, aS = 0.00001, aG = 0.001;
    double msM = 0.0, msS = 0.0, msG = 0.0, frames = 0.0, closedTime = 0.0;
    bool wasOpen = false, holding = false;
    double gainDb = 0.0, gainLin = 1.0;
    int counter = 0;
    double inEnv = 0.0, outEnv = 0.0, peakOut = 0.0;
};

} // namespace steward
