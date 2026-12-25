#pragma once
// ---------------------------------------------------------------------------
//  WallLimiter.h  -  true-peak brick wall limiter
//
//  JUCE-free, so it can be tested with a plain compiler and shared with the
//  DAWs' master output.
//
//    input gain -> scale so the ceiling is 1.0
//      -> wall 1: true-peak detector, look-ahead, three characters, release
//      -> wall 2: measures wall 1's result again and trims what is left
//      -> back to the ceiling -> safety clamp on the samples -> output
//
//  Why nothing gets past: the gain each sample needs is held for the whole
//  look-ahead (sliding minimum) and then averaged over that same time, so by
//  the time the peak comes out, every value in the average is already low
//  enough. Wall 2 exists because a moving gain can itself lift the curve
//  between two samples by a hair.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>
#if defined (__SSE2__) || defined (_M_X64) || defined (_M_AMD64)
 #include <emmintrin.h>
 #define WALL_SSE 1
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define WALL_NEON 1
#endif

namespace wall
{
constexpr double pi = 3.14159265358979323846;
inline double dbToLin (double db) { return std::exp (db * 0.11512925464970229); }
inline double linToDb (double x)  { return 20.0 * std::log10 (std::max (x, 1.0e-12)); }

enum Character { clean = 0, punch = 1, thick = 2, numCharacters = 3 };

struct Params
{
    double inputDb = 0.0, ceilingDb = -1.0, releaseMs = 120.0;
    int character = clean;
    bool active = true, truePeak = true, link = true, autoRelease = true;
    bool match = false;      // turn the result down by the input gain, for a fair comparison
    bool hearRest = false;   // play only what the wall takes off
};

// ----------------------------- true peak -----------------------------------
// Highest value of the curve around one sample: polyphase windowed sinc at 8x (4x at 176.4 kHz and up) and a parabola
// through the top three points. The result belongs to the sample `delay` calls ago.
//
// Most of the time the music is nowhere near the level that matters, so the work is done in steps: nothing at all while
// no curve through these samples could get there, then only the point halfway, and the full curve when that comes close.
class TruePeak
{
public:
    static constexpr int taps = 64, delay = taps / 2;

    void prepare (double fs)
    {
        over = fs < 100000.0 ? 8 : 4;
        const double beta = 5.0;
        most = 1.0;
        for (int p = 1; p < over; ++p)
        {
            double sum = 0.0;
            std::array<double, taps> c {};
            for (int k = 0; k < taps; ++k)
            {
                // tap k multiplies x[n - k]; phase p sits p/over after sample n - delay
                const double t = (double) (k - delay) + (double) p / over;
                const double u = t / (taps * 0.5);
                const double w = std::abs (u) >= 1.0 ? 0.0 : bessel (beta * std::sqrt (1.0 - u * u)) / bessel (beta);
                c[(size_t) k] = std::sin (pi * t) / (pi * t) * w;
                sum += c[(size_t) k];
            }
            double all = 0.0;
            for (int k = 0; k < taps; ++k) { coef[(size_t) p][(size_t) k] = (float) (c[(size_t) k] / sum); all += std::abs (c[(size_t) k] / sum); }
            most = std::max (most, all * 1.001);
        }
        reset();
    }

    void reset() { hist.fill (0.0f); pos = 0; gapBefore = 0.0; a = b = 0.0; busy = 0; }

    // Returns the peak around x[n - delay]; with interpolate = false only the sample itself. Peaks that stay below
    // `matters` may come back lower than they are.
    double process (double x, bool interpolate, double matters)
    {
        pos = pos == 0 ? taps - 1 : pos - 1;
        hist[(size_t) pos] = hist[(size_t) (pos + taps)] = (float) x;
        const float* h = hist.data() + pos;              // h[k] = x[n - k]
        const double here = h[delay];

        if (std::abs (x) * most >= matters) busy = taps + 1;
        else if (busy > 0) --busy;
        if (! interpolate || busy == 0) return skip (here);

        const int middle = over / 2;
        const double half = dot (coef[(size_t) middle].data(), h);
        const double near = std::max ({ std::abs (half), std::abs (here), std::abs ((double) h[delay + 1]), std::abs ((double) h[delay - 1]), std::abs ((double) h[delay - 2]) });
        if (near * 1.6 < matters) return skip (here);

        // walk along the curve from this sample to the next one
        double gap = 0.0;
        auto visit = [&] (double y)
        {
            const double m = std::abs (b);
            gap = std::max (gap, m);
            // same sign on all three and the middle one highest: take the top of the parabola
            if (a * b > 0.0 && b * y > 0.0 && m >= std::abs (a) && m >= std::abs (y))
            {
                const double l = std::abs (a), r = std::abs (y), curve = 2.0 * m - l - r;
                if (curve > 1.0e-12) gap = std::max (gap, m + (l - r) * (l - r) / (8.0 * curve));
            }
            a = b; b = y;
        };
        visit (here);
        for (int p = 1; p < over; ++p) visit (p == middle ? half : dot (coef[(size_t) p].data(), h));
        gap = std::max (gap, std::abs (b));

        const double peak = std::max ({ std::abs (here), gapBefore, gap });
        gapBefore = gap;
        return peak;
    }

private:
    double skip (double here) { const double peak = std::max (std::abs (here), gapBefore); a = b = gapBefore = 0.0; return peak; }

    // written out for the processor's wide registers, because not every compiler finds them by itself
    static double dot (const float* c, const float* h)
    {
       #if WALL_SSE
        __m128 s0 = _mm_setzero_ps(), s1 = s0;
        for (int k = 0; k < taps; k += 8)
        {
            s0 = _mm_add_ps (s0, _mm_mul_ps (_mm_loadu_ps (c + k),     _mm_loadu_ps (h + k)));
            s1 = _mm_add_ps (s1, _mm_mul_ps (_mm_loadu_ps (c + k + 4), _mm_loadu_ps (h + k + 4)));
        }
        alignas (16) float v[4];
        _mm_store_ps (v, _mm_add_ps (s0, s1));
        return (double) (v[0] + v[1] + v[2] + v[3]);
       #elif WALL_NEON
        float32x4_t s0 = vdupq_n_f32 (0.0f), s1 = s0;
        for (int k = 0; k < taps; k += 8) { s0 = vfmaq_f32 (s0, vld1q_f32 (c + k), vld1q_f32 (h + k)); s1 = vfmaq_f32 (s1, vld1q_f32 (c + k + 4), vld1q_f32 (h + k + 4)); }
        return (double) vaddvq_f32 (vaddq_f32 (s0, s1));
       #else
        float sum = 0.0f;
        for (int k = 0; k < taps; ++k) sum += c[k] * h[k];
        return (double) sum;
       #endif
    }

    static double bessel (double x)
    {
        double s = 1.0, t = 1.0;
        for (int i = 1; i < 40; ++i) { t *= (x * 0.5 / i) * (x * 0.5 / i); s += t; }
        return s;
    }
    int over = 8, pos = 0, busy = 0;
    double most = 1.0, gapBefore = 0.0, a = 0.0, b = 0.0;
    std::array<std::array<float, taps>, 8> coef {};
    std::array<float, taps * 2> hist {};
};

// --------------------------- small pieces ----------------------------------
struct Delay
{
    void prepare (int n) { ring.assign ((size_t) std::max (0, n) + 1, 0.0); w = 0; }
    void fill (double v) { std::fill (ring.begin(), ring.end(), v); }
    double process (double x)
    {
        ring[(size_t) w] = x;
        if (++w == (int) ring.size()) w = 0;
        return ring[(size_t) w];                           // n calls old
    }
    // for a ring that is written by hand: the value from n calls ago, n below the length
    double ago (int n) const { const int i = w - 1 - n; return ring[(size_t) (i < 0 ? i + (int) ring.size() : i)]; }
    std::vector<double> ring; int w = 0;
};

// lowest of the last n values
struct SlidingMin
{
    void prepare (int length) { n = length; val.assign ((size_t) n + 1, 1.0); at.assign ((size_t) n + 1, 0); clear(); }
    void clear() { head = count = 0; now = 0; }
    double process (double x)
    {
        const int size = n + 1;
        auto wrapped = [size] (int k) { return (size_t) (k >= size ? k - size : k); };
        while (count > 0 && val[wrapped (head + count - 1)] >= x) --count;
        const auto i = wrapped (head + count);
        val[i] = x; at[i] = now; ++count;
        while (now - at[(size_t) head] >= n) { head = head + 1 == size ? 0 : head + 1; --count; }
        ++now;
        return val[(size_t) head];
    }
    int n = 1, head = 0, count = 0; long long now = 0;
    std::vector<double> val; std::vector<long long> at;
};

// average of the last n values, summed in whole numbers so it never drifts however long it runs
struct Average
{
    void prepare (int length) { n = length; ring.assign ((size_t) n, one); clear(); }
    void clear() { std::fill (ring.begin(), ring.end(), one); sum = one * n; w = 0; }
    double process (double x)
    {
        const auto v = (long long) (x * (double) one);     // rounds down: never above the true average
        sum += v - ring[(size_t) w]; ring[(size_t) w] = v;
        if (++w == n) w = 0;
        return (double) sum / ((double) one * n);
    }
    static constexpr long long one = 1LL << 40;
    int n = 1, w = 0; long long sum = 0; std::vector<long long> ring;
};

// ------------------------- needed gain -> smooth gain ----------------------
class GainShape
{
public:
    // window: samples from the first move to the peak. The gain comes out window - 1 samples after the need went in.
    void prepare (double sampleRate, int window)
    {
        fs = sampleRate;
        const int second = std::max (1, window / 2), first = std::max (1, window + 1 - second);   // lengths add to window + 1
        hold.prepare (window); a.prepare (first); b.prepare (second);
        fast = slow = 0.0; lastLow = lastGain = 1.0; lastHeld = lastFast = 0.0;
    }
    // begin again with empty windows, but as far down as another one is now. Only trust the gain a full window later.
    void startFrom (const GainShape& other)
    {
        hold.clear(); a.clear(); b.clear();
        fast = other.fast; slow = other.slow;
    }
    bool isLike (const GainShape& o) const { return std::abs (fast - o.fast) < 1.0e-7 && std::abs (slow - o.slow) < 1.0e-7; }
    // slowShare: how much of the average reduction stays behind while the fast part recovers
    void setRelease (double fastMs, double slowMs, double slowShare)
    {
        kFast = coef (fastMs); kSlowUp = coef (60.0); kSlowDown = coef (slowMs); share = slowShare;
    }
    double process (double need)
    {
        const double low = hold.process (need);
        if (low != lastLow) { lastLow = low; lastHeld = low < 1.0 ? -linToDb (low) : 0.0; }
        const double held = lastHeld;                                                       // dB of reduction wanted, 0 or more
        slow += (held - slow) * (held > slow ? kSlowUp : kSlowDown);
        const double floorDb = std::max (held, slow * share);
        fast = held >= fast ? held : std::max (held, fast + (floorDb - fast) * kFast);
        if (fast < 1.0e-7) fast = 0.0;
        if (fast != lastFast) { lastFast = fast; lastGain = fast > 0.0 ? dbToLin (-fast) : 1.0; }
        return b.process (a.process (lastGain));
    }
private:
    double coef (double ms) const { return 1.0 - std::exp (-1000.0 / (std::max (1.0, ms) * fs)); }
    double fs = 48000, fast = 0, slow = 0, kFast = 0.01, kSlowUp = 0.01, kSlowDown = 0.01, share = 0;
    double lastLow = 1, lastHeld = 0, lastFast = 0, lastGain = 1;      // the slow sums, kept until something moves
    SlidingMin hold; Average a, b;
};

// ------------------------------- the limiter -------------------------------
class Limiter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        static constexpr double ms[numCharacters] = { 4.0, 1.2, 5.0 };
        longest = 0;
        for (int k = 0; k < numCharacters; ++k) { window[k] = std::max (4, (int) std::lround (ms[k] * 0.001 * fs)); longest = std::max (longest, window[k]); }
        window2 = std::max (4, (int) std::lround (0.001 * fs));
        for (int c = 0; c < 2; ++c)
        {
            detect1[c].prepare (fs); detect2[c].prepare (fs); detectOut[c].prepare (fs);
            needs[c].prepare (longest); needs[c].fill (1.0);
            for (int k = 0; k < numCharacters; ++k) shape[c][k].prepare (fs, window[k]);
            shape2[c].prepare (fs, window2);
            shape2[c].setRelease (30.0, 200.0, 0.0);
            delay1[c].prepare (TruePeak::delay + longest - 1);
            delay2[c].prepare (TruePeak::delay + window2 - 1);
            dry[c].prepare (getLatency()); loud[c].prepare (TruePeak::delay + window2 - 1);
        }
        glide = 1.0 - std::exp (-1.0 / (0.020 * fs));
        step = 1.0 / (0.020 * fs);
        snap();
    }

    int getLatency() const { return 2 * TruePeak::delay + longest + window2 - 2; }

    void setParams (const Params& q)
    {
        if (started && same (p, q)) return;
        p = q;
        inTarget = dbToLin (p.inputDb); ceilTarget = dbToLin (p.ceilingDb);
        const double r = p.releaseMs, s = p.autoRelease ? 1.0 : 0.0;
        for (int c = 0; c < 2; ++c)
        {
            shape[c][clean].setRelease (r,       r * 6.0, 0.70 * s);
            shape[c][punch].setRelease (r * 0.5, r * 3.0, 0.35 * s);
            shape[c][thick].setRelease (r * 2.0, r * 8.0, 0.90 * s);
        }
        if (! started) snap();
    }

    // in place, 1 or 2 channels
    void processFrame (double* x, int channels)
    {
        started = true;
        inGain += (inTarget - inGain) * glide;
        ceil   += (ceilTarget - ceil) * glide;
        ramp (mixOn, p.active); ramp (mixMatch, p.match); ramp (mixRest, p.hearRest); ramp (mixLink, p.link);
        changeCharacter();
        if (twins && (channels != 2 || mixLink < 1.0)) separate();

        inPeak = 0.0; outPeak = 0.0;
        double need[2] = { 1.0, 1.0 }, held[2], pushed[2], g = 1.0, g2 = 1.0;
        for (int c = 0; c < channels; ++c)
        {
            if (! std::isfinite (x[c])) x[c] = 0.0;       // a broken plugin upstream must not get through, or stay in the filters
            x[c] = std::clamp (x[c], -1.0e4, 1.0e4);
            pushed[c] = x[c] * inGain;
            inPeak = std::max (inPeak, std::abs (pushed[c]));
            pushed[c] /= ceil;
            const double pk = detect1[c].process (pushed[c], p.truePeak, target);
            need[c] = pk > target ? target / pk : 1.0;
        }
        if (channels == 2) tie (need);
        for (int c = 0; c < channels; ++c)
        {
            needs[c].process (need[c]);
            if (c == 0 || ! twins)
            {
                g = shape[c][playing].process (needs[c].ago (longest - window[playing]));
                if (coming >= 0) g += (shape[c][coming].process (needs[c].ago (longest - window[coming])) - g) * mixNew;
            }
            held[c] = delay1[c].process (pushed[c]);
            const double y = held[c] * g;
            const double pk = detect2[c].process (y, p.truePeak, target);
            need[c] = pk > target ? target / pk : 1.0;
            held[c] = loud[c].process (held[c]);          // the same moment before any wall, for "hear the rest"
            stage[c] = delay2[c].process (y); first[c] = g;
        }
        if (channels == 2) tie (need);
        const double even = 1.0 + (std::min (1.0, 1.0 / inGain) - 1.0) * mixMatch;
        for (int c = 0; c < channels; ++c)
        {
            if (c == 0 || ! twins) g2 = shape2[c].process (need[c]);
            double y = std::clamp (stage[c] * g2, -1.0, 1.0);
            lowest = std::min (lowest, first[c] * g2);
            y += (std::clamp (held[c] - y, -1.0, 1.0) - y) * mixRest;
            y *= ceil * even;
            const double through = dry[c].process (x[c]);
            y = through + (y - through) * mixOn;
            outPeak = std::max (outPeak, detectOut[c].process (y, true, outFloor));
            x[c] = y;
        }
        if (++meterAt >= 16)                              // the meter does not need a fresh logarithm for every sample
        {
            reduction = lowest < 1.0 ? -linToDb (lowest) * mixOn : 0.0;
            meterAt = 0; lowest = 1.0;
        }
        if (! twins && channels == 2) rejoin();
    }

    // for the meters, after each frame
    double getReductionDb() const { return reduction; }
    double getInputPeak() const   { return inPeak; }                  // after the input gain
    double getOutputTruePeak() const { return outPeak; }
    // the caller already has a peak this high, so lower ones need no exact answer
    void setOutputFloor (double v) { outFloor = v; }

private:
    void ramp (double& v, bool on) const { v = on ? std::min (1.0, v + step) : std::max (0.0, v - step); }
    static bool same (const Params& a, const Params& b)
    {
        return a.inputDb == b.inputDb && a.ceilingDb == b.ceilingDb && a.releaseMs == b.releaseMs && a.character == b.character && a.active == b.active
            && a.truePeak == b.truePeak && a.link == b.link && a.autoRelease == b.autoRelease && a.match == b.match && a.hearRest == b.hearRest;
    }
    void tie (double* need) const
    {
        const double both = std::min (need[0], need[1]);
        if (mixLink >= 1.0) need[0] = need[1] = both;
        else for (int c = 0; c < 2; ++c) need[c] += (both - need[c]) * mixLink;
    }

    // Only the character in use runs. A new one starts from where the old one is, runs along unheard until it has seen a
    // full window, and is then faded in. Both are low enough by then, and so is any mix of them.
    void changeCharacter()
    {
        if (coming < 0)
        {
            if (p.character == playing) return;
            coming = p.character; mixNew = 0.0; unheard = 2 * window[coming];
            for (int c = 0; c < 2; ++c) shape[c][coming].startFrom (shape[twins ? 0 : c][playing]);
        }
        else if (unheard > 0) --unheard;
        else if ((mixNew += step) >= 1.0) { playing = coming; coming = -1; }
    }

    // While linked, both channels get the same gain, so it is worked out once. The second set of gears picks up from the
    // first when the link is opened, and rests again once the two have become the same.
    void separate()
    {
        for (int k : { playing, coming }) if (k >= 0) shape[1][k] = shape[0][k];
        shape2[1] = shape2[0];
        twins = false; linkedFor = 0;
    }
    void rejoin()
    {
        if (mixLink < 1.0 || coming >= 0) { linkedFor = 0; return; }
        if (++linkedFor < 2 * longest) return;
        linkedFor = 0;
        twins = shape[0][playing].isLike (shape[1][playing]) && shape2[0].isLike (shape2[1]);
    }
    void snap()
    {
        inGain = inTarget; ceil = ceilTarget;
        mixOn = p.active; mixMatch = p.match; mixRest = p.hearRest; mixLink = p.link;
        playing = p.character; coming = -1; twins = p.link;
    }

    static constexpr double target = 0.9997;                          // 0.003 dB of air for rounding to 32-bit float
    Params p;
    double fs = 48000, glide = 0.001, step = 0.001;
    double inGain = 1, inTarget = 1, ceil = 0.8912509381337456, ceilTarget = 0.8912509381337456;
    double mixOn = 1, mixMatch = 0, mixRest = 0, mixLink = 1, mixNew = 0;
    double stage[2] = {}, first[2] = {}, inPeak = 0, reduction = 0, outPeak = 0, outFloor = 0, lowest = 1;
    int playing = clean, coming = -1, unheard = 0, linkedFor = 0, meterAt = 0;
    int window[numCharacters] = {}, longest = 1, window2 = 1;
    bool started = false, twins = true;
    TruePeak detect1[2], detect2[2], detectOut[2];
    Delay needs[2], delay1[2], delay2[2], dry[2], loud[2];
    GainShape shape[2][numCharacters], shape2[2];
};

// ------------------------------- the foreman -------------------------------
// Watches how hard the wall is working and says how far to turn the input down. Feed it once per frame.
class Foreman
{
public:
    enum State { quiet = 0, easy, working, hot };
    void prepare (double sampleRate) { k = 1.0 - std::exp (-1.0 / (3.0 * sampleRate)); kUp = 1.0 - std::exp (-1.0 / (1.0 * sampleRate)); avg = 0; loudest = 0; kPk = std::exp (-1.0 / (3.0 * sampleRate)); lit = false; }
    void process (double reductionDb, double inputPeak)
    {
        avg += (reductionDb - avg) * (reductionDb > avg ? kUp : k);
        loudest = std::max (loudest * kPk, inputPeak);
    }
    State state()
    {
        // on above 6 dB, off below 5, so the sign does not flicker
        lit = lit ? avg > 5.0 : avg > 6.0;
        return lit ? hot : avg > 0.3 ? working : loudest > 1.0e-3 ? easy : quiet;
    }
    double comeDownDb() const { return std::max (1.0, std::round (avg - 3.0)); }   // back to about 3 dB of limiting
    double averageDb() const  { return avg; }
private:
    double k = 0, kUp = 0, kPk = 0, avg = 0, loudest = 0; bool lit = false;
};
}
