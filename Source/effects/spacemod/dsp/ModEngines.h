#pragma once
// The eight movements of Space Mod. JUCE-free, and nothing is allocated after prepare().
//
//   CHORUS          up to three voices a side, each on its own sweep; the low end stays put.        COLOR = voices
//   FLANGE          one short delay sweeping evenly in pitch, with feedback either way up.           COLOR = feedback, hollow .. metallic
//   TAPE FLANGE     two tape machines playing the same reel. A thumb on the flange lets one fall behind the other and
//                   then overtake it, so the sweep goes right through zero.                          COLOR = wear
//   TREMOLO         from the amps that trade lows against highs, through a smooth pulse, to a chop.   COLOR = shape
//   VIBRATO         true pitch vibrato, all of the sound.                                            COLOR = throb (level and treble)
//   ROTARY SPEAKER  a treble horn and a bass drum, each with its own weight, heard by two microphones. COLOR = horn against drum
//   MICRO PITCH     the sound with two copies, left a little sharp and right a little flat.           COLOR = delay of the copies
//   PHASER          six all-pass stages.                                                             COLOR = feedback
//
// All of them read the same History of the input, so one that was asleep starts with the right sound already in its delay.
// Each gives the finished effect, with its own share of the straight sound, near the loudness of the input.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mods
{
constexpr double pi = 3.14159265358979323846;
enum Type { chorus = 0, flange, tapeFlange, tremolo, vibrato, rotary, microPitch, phaser, numTypes };

struct Info { const char* name; const char* color; const char* colorHelp; float speed, depth, tint; };   // the last three: where a fresh one starts
inline const Info& info (int type)
{
    static const Info t[numTypes] {
        { "Chorus",         "VOICES", "Voices: from one voice a side to three",                                      0.60f, 55.f, 50.f },
        { "Flange",         "REGEN",     "Feedback: none in the middle, hollow to the left, metallic to the right",         0.25f, 70.f, 78.f },
        { "Tape Flange",    "WEAR", "Wear: from fresh tape to an old reel, darker and less steady",               0.12f, 75.f, 30.f },
        { "Tremolo",        "SHAPE",     "Shape: lows against highs to the left, a smooth pulse in the middle, a chop to the right", 5.00f, 60.f, 50.f },
        { "Vibrato",        "THROB",     "Throb: adds a pulse of level and treble to the pitch",                            4.80f, 40.f, 25.f },
        { "Rotary Speaker", "HORN",      "Horn: from mostly the bass drum to mostly the treble horn",                       6.20f, 65.f, 55.f },
        { "Micro Pitch",    "DELAY",     "Delay of the two copies, from tight to wide",                                     0.20f, 40.f, 35.f },
        { "Phaser",         "REGEN",     "Feedback: from soft to vocal",                                                    0.40f, 70.f, 45.f } };
    return t[std::min (std::max (type, 0), numTypes - 1)];
}

inline float clamp01 (float x) { return std::min (std::max (x, 0.0f), 1.0f); }
inline float sine (double phase) { return (float) std::sin (2.0 * pi * phase); }

// The last fifth of a second of the input, left and right. Read with delays in samples, one or more.
class History
{
public:
    void prepare (double sampleRate)
    {
        int need = 1; while (need < (int) (0.2 * sampleRate) + 1024) need <<= 1;
        mask = need - 1;
        for (auto& c : b) c.assign ((size_t) need, 0.0f);
        w = 0;
    }
    void clear() { for (auto& c : b) std::fill (c.begin(), c.end(), 0.0f); }
    // writes a block; afterwards sample i of the block is read with at (c, n - 1 - i + delay)
    void write (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i) { w = (w + 1) & mask; b[0][(size_t) w] = l[i]; b[1][(size_t) w] = r[i]; }
    }
    float at (int c, int d) const { return b[(size_t) c][(size_t) ((w - d) & mask)]; }
    // four-point Hermite, so moving taps keep their treble
    float read (int c, float d) const
    {
        const int k = (int) d; const float f = d - (float) k;
        const float y0 = at (c, k - 1), y1 = at (c, k), y2 = at (c, k + 1), y3 = at (c, k + 2);
        return hermite (y0, y1, y2, y3, f);
    }
    static float hermite (float y0, float y1, float y2, float y3, float f)
    {
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
private:
    std::array<std::vector<float>, 2> b;
    int mask = 0, w = 0;
};

struct OnePole { float z = 0, a = 0; void set (double hz, double sr) { a = (float) (1.0 - std::exp (-2.0 * pi * std::min (hz, 0.45 * sr) / sr)); } float lp (float x) { return z += a * (x - z); } void reset() { z = 0; } };

struct Settings { float speed = 1, depth = 0.5f, color = 0.5f; };     // Hz, 0..1, 0..1

class Engine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        int need = 1; while (need < (int) (0.012 * sr) + 8) need <<= 1;
        fbMask = need - 1;
        for (auto& f : fb) f.assign ((size_t) need, 0.0f);
        lowCut[0].set (140, sr); lowCut[1].set (140, sr);
        reset();
    }

    void setType (int t) { type = std::min (std::max (t, 0), numTypes - 1); reset(); }
    int getType() const { return type; }

    // everything that remembers sound; the motion goes on
    void reset()
    {
        for (auto& f : fb) std::fill (f.begin(), f.end(), 0.0f);
        for (auto* bank : { lowCut, soft, split1, split2, split3, split4, bump })
            for (int c = 0; c < 2; ++c) bank[c].reset();
        for (auto& c : ap) c.fill (0.0f);
        last[0] = last[1] = 0.0f; fbW = 0; fresh = true;
    }

    // the motion alone, for a slot that is asleep
    void idle (int n, const Settings& s) { move (n, s); }

    // Sample i of the block is n - 1 - i samples back in the history. A locked phase (0..1, or -1) comes from the host's timeline.
    void process (const History& h, float* l, float* r, int n, const Settings& target, double lock = -1.0)
    {
        if (fresh) { now = target; fresh = false; }
        // one-block glide of the knobs
        const Settings from = now;
        const float k = 1.0f - std::exp (-(float) n / (float) (0.03 * sr));
        now.speed += (target.speed - now.speed) * k; now.depth += (target.depth - now.depth) * k; now.color += (target.color - now.color) * k;
        const double p0 = phase;
        double inc = (double) now.speed / sr;
        if (lock >= 0.0)                                   // pulled towards the beat, never jumped
        {
            double e = lock - (p0 - std::floor (p0)); e -= std::round (e);
            inc += std::max (-0.3 * inc, std::min (0.3 * inc, 0.25 * e / n));
        }
        float* out[2] = { l, r };
        switch (type)
        {
            case chorus:     doChorus (h, out, n, from, inc); break;
            case flange:     doFlange (h, out, n, from, inc); break;
            case tapeFlange: doTape (h, out, n, from, inc); break;
            case tremolo:    doTremolo (h, out, n, from, inc); break;
            case vibrato:    doVibrato (h, out, n, from, inc); break;
            case rotary:     doRotary (h, out, n, from); break;
            case microPitch: doMicro (h, out, n, from, inc); break;
            default:         doPhaser (h, out, n, from, inc); break;
        }
        phase = p0 + inc * n; time += n / sr;
        if (phase > 1.0e6) phase -= 1.0e6;
    }

    double getPhase() const { return type == rotary ? horn : phase; }

    // The shape a slot's little oscillograph draws: 0..1 over one turn.
    static float shape (int type, double p, float color)
    {
        p -= std::floor (p);
        switch (type)
        {
            case tremolo:    return tremShape (p, color);
            case flange:     return (float) (1.0 - std::abs (2.0 * p - 1.0));
            case phaser:     return 0.5f - 0.5f * (float) std::cos (2.0 * pi * p);
            case tapeFlange: return 0.5f + 0.5f * thumb (p);
            case rotary:     return (float) std::pow (0.5 + 0.5 * std::cos (2.0 * pi * p), 1.6);
            case microPitch: return (float) (p * 3.0 - std::floor (p * 3.0));
            case chorus:     return 0.5f + 0.32f * sine (p) + 0.18f * sine (p * 3.0 + 0.2);
            default:         return 0.5f + 0.5f * sine (p);
        }
    }

private:
    static float lerp (float a, float b, float f) { return a + (b - a) * f; }
    static float thumb (double p)      // leans on the flange, holds, lets go: slower near the ends than a sine
    {
        const float s = sine (p);
        return s * (1.35f - 0.35f * s * s);
    }
    static float tremShape (double p, float color)      // 1 = loud. Smooth up to the middle, then towards a square with soft corners
    {
        const float s = sine (p + 0.25), hard = std::max (0.0f, color - 0.5f) * 2.0f;
        if (hard <= 0.0f) return 0.5f + 0.5f * s;
        const float g = 1.0f + 14.0f * hard * hard;
        return 0.5f + 0.5f * std::tanh (g * s) / std::tanh (g);
    }
    // slow waves that never line up, -1..1
    float wander (double t, double k) const
    {
        const double a = 2.0 * pi * t;
        return (float) (0.5 * std::sin (a + k) + 0.3 * std::sin (a * 1.6180339887 + k * 2.9) + 0.2 * std::sin (a * 4.2360679775 + k * 4.1));
    }
    // how far a tap swings (seconds) for a peak pitch change 'bend' at this speed, at most 'most'
    static double swing (double bend, double hz, double most) { return std::min (most, bend / (2.0 * pi * std::max (hz, 0.01))); }

    void move (int n, const Settings& s)
    {
        phase += (double) s.speed / sr * n; time += n / sr;
        spin (s.speed, n);
        horn += hornSpeed / sr * n; drum += drumSpeed / sr * n;
    }
    void spin (float speed, int n)      // the horn is light and changes speed in under a second, the drum takes its time
    {
        hornSpeed += (speed - hornSpeed) * (1.0 - std::exp (-n / (0.55 * sr)));
        drumSpeed += (speed * 0.86 - drumSpeed) * (1.0 - std::exp (-n / (2.2 * sr)));
    }

    void doChorus (const History& h, float* const* out, int n, const Settings& from, double inc)
    {
        auto at = [&] (double p, int c, int v) { return sine (p * (v == 2 ? 1.31 : 1.0) + v / 3.0 + c * 0.25); };
        const float a0 = (float) (swing (0.016 * from.depth, from.speed, 0.0034) * sr), a1 = (float) (swing (0.016 * now.depth, now.speed, 0.0034) * sr);
        static const float base[3] = { 0.0092f, 0.0137f, 0.0191f };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
        {
            const float f = (float) i / (float) n, a = lerp (a0, a1, f), th = lerp (from.color, now.color, f), dp = lerp (from.depth, now.depth, f);
            const double p = phase + inc * i;
            const float g[3] = { 1.0f, clamp01 (th * 2.0f), clamp01 (th * 2.0f - 1.0f) };
            float wet = 0.0f, power = 0.0f;
            for (int v = 0; v < 3; ++v)
            {
                if (g[v] <= 0.0f) continue;
                wet += g[v] * h.read (c, (float) (n - 1 - i) + (float) (base[v] * (c ? 1.07 : 1.0) * sr) + a * at (p, c, v));
                power += g[v] * g[v];
            }
            wet /= std::sqrt (power);
            wet -= lowCut[c].lp (wet);
            const float m = std::min (0.85f, dp * 2.4f);      // the first part of Depth also brings the voices in
            out[c][i] = (h.at (c, n - 1 - i) + wet * m) / std::sqrt (1.0f + 0.62f * m * m);
        }
    }

    void doFlange (const History& h, float* const* out, int n, const Settings& from, double inc)
    {
        const float low = (float) (0.00035 * sr);
        for (int i = 0; i < n; ++i)
        {
            const float f = (float) i / (float) n, d = lerp (from.depth, now.depth, f), q = (lerp (from.color, now.color, f) - 0.5f) * 2.0f;
            const float fbk = 0.86f * q * (0.35f + 0.65f * std::abs (q));
            for (int c = 0; c < 2; ++c)
            {
                const double p = phase + inc * i + c * 0.17;
                const float tri = (float) (1.0 - std::abs (2.0 * (p - std::floor (p)) - 1.0)), s = tri * tri * (3.0f - 2.0f * tri);
                const float del = low * std::exp (s * d * 3.1f);                                         // up to 22 times: 0.35 .. 7.8 ms
                fb[(size_t) c][(size_t) fbW] = h.at (c, n - 1 - i) + fbk * last[c];
                const float wet = readFb (c, std::max (1.0f, del));
                last[c] = wet;
                const float on = std::min (1.0f, 0.25f + d * 3.0f);
                out[c][i] = (h.at (c, n - 1 - i) + (q < 0.0f ? -1.0f : 1.0f) * std::min (1.0f, 0.55f + 0.45f * std::abs (q) * 20.0f) * on * wet * std::sqrt (1.0f - fbk * fbk))
                            / std::sqrt (1.0f + on * on);
            }
            fbW = (fbW + 1) & fbMask;
        }
    }

    void doTape (const History& h, float* const* out, int n, const Settings& from, double inc)
    {
        const float wear = now.color;
        for (int c = 0; c < 2; ++c) { soft[c].set (17000.0 * std::pow (0.28, wear), sr); bump[c].set (95.0, sr); }
        const float mid = (float) (0.0065 * sr);
        for (int i = 0; i < n; ++i)
        {
            const float f = (float) i / (float) n, d = lerp (from.depth, now.depth, f);
            const double p = phase + inc * i, t = time + i / sr;
            // both machines waver a little, each in its own way
            const float ms = (float) (0.001 * sr) * (0.02f + 0.16f * wear);
            const float wa = ms * (wander (t * 0.7, 1.0) + 0.12f * sine (t * 7.3)), wb = ms * (wander (t * 0.83, 4.0) + 0.12f * sine (t * 6.1 + 0.4));
            for (int c = 0; c < 2; ++c)
            {
                const float back = (float) (n - 1 - i), sweep = (float) (0.0058 * sr) * d * thumb (p + c * 0.035);
                const float a = h.read (c, back + mid + wa), b = h.read (c, std::max (1.0f, back + mid + wb + sweep));
                float x = 0.71f * (a + b);
                x = soft[c].lp (x);
                x += 0.35f * wear * bump[c].lp (x);                                                       // the bass bump of a tape head
                out[c][i] = x;
            }
        }
    }

    void doTremolo (const History& h, float* const* out, int n, const Settings& from, double inc)
    {
        for (int c = 0; c < 2; ++c) { split1[c].set (650, sr); }
        for (int i = 0; i < n; ++i)
        {
            const float f = (float) i / (float) n, d = lerp (from.depth, now.depth, f), col = lerp (from.color, now.color, f);
            const double p = phase + inc * i;
            const float s = tremShape (p, col), harm = clamp01 (1.0f - col * 2.0f);
            const float main = 1.0f - d * (1.0f - s), other = 1.0f - d * s;                                 // the highs, and the lows of the amp kind
            const float low = lerp (main, other, harm);
            const float make = 1.0f / std::sqrt (std::max (0.2f, 1.0f - d + d * d * (col > 0.5f ? 0.375f + 0.125f * (col - 0.5f) * 2.0f : 0.375f)));   // steady loudness
            for (int c = 0; c < 2; ++c)
            {
                const float x = h.at (c, n - 1 - i), lo = split1[c].lp (x);
                out[c][i] = (lo * low + (x - lo) * main) * make;
            }
        }
    }

    void doVibrato (const History& h, float* const* out, int n, const Settings& from, double inc)
    {
        const float a0 = (float) (swing (0.034 * from.depth * from.depth, from.speed, 0.0042) * sr), a1 = (float) (swing (0.034 * now.depth * now.depth, now.speed, 0.0042) * sr);
        const float base = (float) (0.0048 * sr);
        for (int c = 0; c < 2; ++c) soft[c].set (1500, sr);
        for (int i = 0; i < n; ++i)
        {
            const float f = (float) i / (float) n, a = lerp (a0, a1, f), th = lerp (from.color, now.color, f) * std::min (1.0f, 2.0f * lerp (from.depth, now.depth, f));
            const double p = phase + inc * i;
            const float s = sine (p), lamp = 0.5f + 0.5f * sine (p + 0.18);            // the lamp trails the pitch a little
            for (int c = 0; c < 2; ++c)
            {
                const float x = h.read (c, (float) (n - 1 - i) + base + a * s), dark = soft[c].lp (x);
                const float dim = th * (1.0f - lamp);
                out[c][i] = (x - 0.55f * dim * (x - dark)) * (1.0f - 0.45f * dim) * (1.0f + 0.26f * th);
            }
        }
    }

    void doRotary (const History& h, float* const* out, int n, const Settings& from)
    {
        for (int c = 0; c < 2; ++c) { split1[c].set (800, sr); split2[c].set (800, sr); split3[c].set (800, sr); split4[c].set (800, sr); soft[c].set (2300, sr); bump[c].set (5200, sr); }
        const double h0 = horn, d0 = drum;
        spin (now.speed, n);
        horn += hornSpeed / sr * n; drum += drumSpeed / sr * n;
        const float base = (float) (0.0012 * sr), reach = (float) (0.00056 * sr);      // a horn mouth 19 cm off its axis
        for (int i = 0; i < n; ++i)
        {
            const float f = (float) i / (float) n, d = lerp (from.depth, now.depth, f), col = lerp (from.color, now.color, f);
            const double ph = h0 + (horn - h0) * f, pd = -(d0 + (drum - d0) * f);
            const float hg = 0.55f + 0.9f * col, dg = 1.45f - 0.9f * col, back = (float) (n - 1 - i);
            for (int c = 0; c < 2; ++c)
            {
                // the cabinet hears both sides; the microphones stand a quarter and a bit apart
                const double mic = c ? 0.17 : -0.17;
                const float fh = (float) std::cos (2.0 * pi * (ph + mic)), fd = (float) std::cos (2.0 * pi * (pd + mic));
                const float dh = back + base - reach * std::min (1.0f, 1.3f * d) * fh;
                const float a = mono (h, dh), wall = mono (h, back + (float) (0.0043 * sr) + reach * d * fh);          // the far wall, facing the other way
                float hi = a + 0.32f * wall;
                float x1 = split1[c].lp (hi); hi -= x1; float x2 = split2[c].lp (hi); hi -= x2;
                const float dark = bump[c].lp (hi), body = soft[c].lp (hi);
                const float away = 0.5f - 0.5f * fh;
                hi = hi + 0.35f * (body - 0.4f * hi) - 0.75f * d * away * (hi - dark);
                hi *= (1.0f - 0.72f * d * away) * (1.0f + 0.42f * d);
                float lo = split3[c].lp (mono (h, back + base - 0.35f * reach * d * fd)); lo = split4[c].lp (lo);
                lo *= (1.0f - 0.5f * d * (0.5f - 0.5f * fd)) * (1.0f + 0.26f * d);
                out[c][i] = 1.16f * (hi * hg + lo * dg);
            }
        }
    }
    static float mono (const History& h, float d) { d = std::max (1.0f, d); return 0.5f * (h.read (0, d) + h.read (1, d)); }

    void doMicro (const History& h, float* const* out, int n, const Settings& from, double inc)
    {
        const double window = 0.055 * sr;
        for (int i = 0; i < n; ++i)
        {
            const float f = (float) i / (float) n, d = lerp (from.depth, now.depth, f), col = lerp (from.color, now.color, f);
            const double p = phase + inc * i;
            const float m = std::min (0.78f, d * 8.0f), back = (float) (n - 1 - i);
            for (int c = 0; c < 2; ++c)
            {
                const double cents = (c ? -1.0 : 1.0) * 25.0 * d * (1.0 + 0.3 * sine (p + c * 0.3));       // Speed: a slow drift of the tuning
                double& r = ramp[c];
                r -= (std::exp2 (cents / 1200.0) - 1.0) / window; r -= std::floor (r);
                const float base = (float) ((0.003 + 0.034 * col * (c ? 1.0 : 0.72)) * sr);
                float wet = 0.0f;
                for (int k = 0; k < 2; ++k)
                {
                    double q = r + 0.5 * k; q -= std::floor (q);
                    const float g = (float) std::sin (pi * q);
                    wet += g * g * h.read (c, back + base + (float) (q * window));
                }
                out[c][i] = (h.at (c, n - 1 - i) + wet * m) / std::sqrt (1.0f + 0.85f * m * m);
            }
        }
    }

    void doPhaser (const History& h, float* const* out, int n, const Settings& from, double inc)
    {
        for (int c = 0; c < 2; ++c)
        {
            auto coef = [&] (double p, float d)
            {
                const double s = 0.5 - 0.5 * std::cos (2.0 * pi * (p + c * 0.12));
                const double hz = std::min (0.4 * sr, 620.0 * std::exp2 ((s - 0.5) * 5.2 * d));          // 100 Hz .. 3.8 kHz at full depth
                const double t = std::tan (pi * hz / sr);
                return (float) ((t - 1.0) / (t + 1.0));
            };
            float a = coef (phase, from.depth);
            const int sub = 32;
            for (int start = 0; start < n; start += sub)
            {
                const int len = std::min (sub, n - start);
                const float a1 = coef (phase + inc * (start + len), lerp (from.depth, now.depth, (float) (start + len) / (float) n));
                const float col = lerp (from.color, now.color, (float) start / (float) n), fbk = 0.78f * col, norm = std::sqrt (1.0f - 0.8f * fbk * fbk);
                for (int i = 0; i < len; ++i)
                {
                    const float g = a + (a1 - a) * (float) i / (float) len, dry = h.at (c, n - 1 - start - i);
                    float x = dry + fbk * last[c];
                    for (auto& z : ap[(size_t) c]) { const float y = g * x + z; z = x - g * y; x = y; }
                    last[c] = x;
                    out[c][start + i] = 0.65f * (dry + x * norm);
                }
                a = a1;
            }
        }
    }

    float readFb (int c, float d) const
    {
        const auto& b = fb[(size_t) c];
        auto y = [&] (int k) { return b[(size_t) ((fbW - k) & fbMask)]; };
        const int k = (int) d; const float f = d - (float) k;
        return History::hermite (y (k - 1), y (k), y (k + 1), y (k + 2), f);
    }

    double sr = 48000.0, phase = 0.0, time = 0.0, horn = 0.0, drum = 0.0, hornSpeed = 0.7, drumSpeed = 0.6;
    double ramp[2] = { 0.0, 0.37 };
    int type = chorus, fbW = 0, fbMask = 0;
    bool fresh = true;
    Settings now;
    std::array<std::vector<float>, 2> fb;
    std::array<std::array<float, 6>, 2> ap {};
    float last[2] {};
    OnePole lowCut[2], soft[2], split1[2], split2[2], split3[2], split4[2], bump[2];
};

//==============================================================================
// Two movements that share the straight sound get louder than either in the middle of a fade; two that don't, don't.
// This listens to how alike the two are and evens the fade out.
struct FadeBalance
{
    void reset() { xy = xx = yy = 0.0; }
    void feed (const float* a, const float* b, int n, double sr)
    {
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < n; ++i) { sxy += a[i] * b[i]; sxx += a[i] * a[i]; syy += b[i] * b[i]; }
        const double k = 1.0 - std::exp (-n / (0.08 * sr));
        xy += (sxy - xy) * k; xx += (sxx - xx) * k; yy += (syy - yy) * k;
    }
    float gain (float a, float b) const
    {
        const double rho = xx > 1.0e-12 && yy > 1.0e-12 ? std::max (-0.4, std::min (1.0, xy / std::sqrt (xx * yy))) : 0.0;
        const double p = a * a + b * b, q = p + 2.0 * a * b * rho;
        return p < 1.0e-9 || q < 1.0e-9 ? 1.0f : (float) std::sqrt (p / q);
    }
    double xy = 0, xx = 0, yy = 0;
};
}
