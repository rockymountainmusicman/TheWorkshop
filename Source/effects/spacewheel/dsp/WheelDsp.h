#pragma once
// JUCE-free core of SpaceWheel: the motion program that decides, at every moment, how much of each of the five
// impulse-response slots is heard on the left and on the right, plus the IR time shaping (start / length / size).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace wheel
{
constexpr double pi = 3.14159265358979323846;
constexpr int numSlots = 5;
constexpr int maxSteps = 16;

enum class Mode { rotate = 0, pingPong, random, sequence, manual };
enum class Curve { linear = 0, equalPower, sCurve, exponential };

// Step lengths a sequence step can have, in units of the Rate (one unit = one step in the other modes).
inline const std::array<double, 7>& stepLengths() { static const std::array<double, 7> l { 0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0 }; return l; }

struct Step { int slot = 0; int lengthIndex = 2; double glide = 0.5; };   // slot 0..4, glide 0..1

struct Settings
{
    Mode mode = Mode::rotate;
    Curve curve = Curve::equalPower;
    double glide = 0.5;                       // part of each step spent fading to the next (0 = jump, 1 = always moving)
    double spread = 0.0;                      // 0..1: the right channel runs this many steps ahead of the left
    double morph = 0.0;                       // manual mode: 0..1 once around the wheel
    std::array<bool, numSlots> active {};     // slots that are switched on and hold an IR
    std::array<Step, maxSteps> steps {};
    int numSteps = 4;
};

// Where the motion is: blending from one slot to another (x = 0 -> all 'from', 1 -> all 'to').
struct Blend { int from = -1, to = -1; double x = 0.0; int step = -1; };   // step: sequence step playing, or -1

using Gains = std::array<float, numSlots>;

// Crossfade law: gains of the outgoing (a) and incoming (b) slot for a fade position x in 0..1.
inline void crossfade (Curve c, double x, double& a, double& b)
{
    x = std::min (std::max (x, 0.0), 1.0);
    switch (c)
    {
        case Curve::linear:      a = 1.0 - x; b = x; break;
        case Curve::equalPower:  a = std::cos (0.5 * pi * x); b = std::sin (0.5 * pi * x); break;
        case Curve::sCurve:
        {
            const double s = x * x * (3.0 - 2.0 * x);
            a = std::cos (0.5 * pi * s); b = std::sin (0.5 * pi * s); break;
        }
        case Curve::exponential:  // each side moves 60 dB in dB-linear fashion; the two meet at -6 dB
        default:
            a = x >= 1.0 ? 0.0 : std::pow (10.0, -3.0 * x);
            b = x <= 0.0 ? 0.0 : std::pow (10.0, -3.0 * (1.0 - x));
            break;
    }
}

// Within one step of length 1: hold for (1 - glide), then fade to the next slot.
inline double fadePosition (double frac, double glide)
{
    glide = std::min (std::max (glide, 0.0), 1.0);
    if (glide <= 1.0e-6) return 0.0;
    const double start = 1.0 - glide;
    return frac <= start ? 0.0 : (frac - start) / glide;
}

inline uint32_t hash (uint64_t k)
{
    k ^= k >> 33; k *= 0xff51afd7ed558ccdULL; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ULL; k ^= k >> 33;
    return (uint32_t) k;
}

class Program
{
public:
    // The blend at 'units' (time measured in steps of the Rate; it may be fractional and keeps growing).
    Blend blendAt (const Settings& s, double units)
    {
        std::array<int, numSlots> order {};
        int n = 0;
        for (int i = 0; i < numSlots; ++i) if (s.active[(size_t) i]) order[(size_t) n++] = i;
        if (n == 0) return {};
        if (n == 1) return { order[0], order[0], 0.0 };
        if (units < 0.0) units = 0.0;

        switch (s.mode)
        {
            case Mode::manual:
            {
                double m = s.morph - std::floor (s.morph);           // once around the wheel, wrapping
                const double p = m * n;
                const int k = (int) std::floor (p) % n;
                return { order[(size_t) k], order[(size_t) ((k + 1) % n)], p - std::floor (p) };
            }
            case Mode::pingPong:
            {
                const int cycle = 2 * n - 2;
                const auto k = (int64_t) std::floor (units);
                auto at = [&] (int64_t i) { const int c = (int) (i % cycle); return order[(size_t) (c < n ? c : cycle - c)]; };
                return { at (k), at (k + 1), fadePosition (units - (double) k, s.glide) };
            }
            case Mode::random:
            {
                const auto k = (int64_t) std::floor (units);
                return { randomSlot (order, n, k), randomSlot (order, n, k + 1), fadePosition (units - (double) k, s.glide) };
            }
            case Mode::sequence:
            {
                std::array<int, maxSteps> idx {};
                int m = 0;
                double total = 0.0;
                for (int i = 0; i < std::min (std::max (s.numSteps, 1), maxSteps); ++i)
                {
                    const auto& st = s.steps[(size_t) i];
                    if (st.slot >= 0 && st.slot < numSlots && s.active[(size_t) st.slot])
                    {
                        idx[(size_t) m++] = i;
                        total += stepLengths()[(size_t) std::min (std::max (st.lengthIndex, 0), (int) stepLengths().size() - 1)];
                    }
                }
                if (m == 0) break;                                    // no usable step: rotate instead
                const double u = std::fmod (units, total);
                double t = 0.0;
                for (int j = 0; j < m; ++j)
                {
                    const auto& st = s.steps[(size_t) idx[(size_t) j]];
                    const double len = stepLengths()[(size_t) std::min (std::max (st.lengthIndex, 0), (int) stepLengths().size() - 1)];
                    if (u < t + len || j == m - 1)
                    {
                        const auto& next = s.steps[(size_t) idx[(size_t) ((j + 1) % m)]];
                        const double frac = std::min (1.0, (u - t) / len);
                        return { st.slot, next.slot, fadePosition (frac, st.glide), idx[(size_t) j] };
                    }
                    t += len;
                }
                break;
            }
            case Mode::rotate:
            default: break;
        }
        const auto k = (int64_t) std::floor (units);
        return { order[(size_t) (k % n)], order[(size_t) ((k + 1) % n)], fadePosition (units - (double) k, s.glide) };
    }

    // Gains of all five slots at 'units' (with the curve applied).
    Gains gainsAt (const Settings& s, double units)
    {
        Gains g {};
        const auto b = blendAt (s, units);
        if (b.from < 0) return g;
        double a = 1.0, c = 0.0;
        crossfade (s.curve, b.x, a, c);
        if (b.from == b.to) { g[(size_t) b.from] = 1.0f; return g; }
        g[(size_t) b.from] += (float) a;
        g[(size_t) b.to] += (float) c;
        return g;
    }

    // Left and right gains: the right side runs 'spread' steps ahead (in manual mode, spread / slots of a turn).
    void gains (const Settings& s, double units, Gains& left, Gains& right)
    {
        left = gainsAt (s, units);
        if (s.spread <= 1.0e-6) { right = left; return; }
        if (s.mode == Mode::manual)
        {
            int n = 0;
            for (bool a : s.active) n += a ? 1 : 0;
            Settings r = s;
            r.morph = s.morph + s.spread / (double) std::max (1, n);
            right = gainsAt (r, units);
        }
        else right = gainsAt (s, units + s.spread);
    }

    void reset() { cacheStep = INT64_MIN; }

private:
    // Random mode: each step picks a slot different from the step before. Steps are worked out forwards from a cache,
    // so the left and right channels (a few steps apart) agree; a jump far away (the host moved) starts afresh.
    int randomSlot (const std::array<int, numSlots>& order, int n, int64_t step)
    {
        // steps already worked out (up to 60 back) are read from the history, so asking for them in any order is fine
        if (cacheStep != INT64_MIN && cacheN == n && step <= cacheStep && step > cacheStep - 60 && history[(size_t) (step & 63)] >= 0)
            return order[(size_t) std::min (history[(size_t) (step & 63)], n - 1)];
        if (cacheStep == INT64_MIN || step < cacheStep || step > cacheStep + 64 || cacheN != n)
        {
            cacheStep = step; cacheN = n;
            cachePos = (int) (hash ((uint64_t) step * 2654435761ULL + 17) % (uint32_t) n);
            history.fill (-1);
            history[(size_t) (step & 63)] = cachePos;
        }
        while (cacheStep < step)
        {
            ++cacheStep;
            cachePos = (cachePos + 1 + (int) (hash ((uint64_t) cacheStep) % (uint32_t) (n - 1))) % n;
            history[(size_t) (cacheStep & 63)] = cachePos;
        }
        int pos = history[(size_t) (step & 63)];
        if (pos < 0) pos = cachePos;
        return order[(size_t) std::min (pos, n - 1)];
    }

    int64_t cacheStep = INT64_MIN;
    int cacheN = 0, cachePos = 0;
    std::array<int, 64> history {};
};

//==============================================================================
// IR time shaping for one slot (applied to a copy).
struct Shape
{
    double startMs = 0.0;       // trimmed off the start
    double lengthMs = 0.0;      // kept after trim and size, with a short fade out; 0 = all
    double sizePercent = 100.0; // stretches (> 100) or squeezes (< 100) the IR in time
};

// Resamples one channel by 'factor' (2 = twice as long) with linear interpolation (factor 0.25 .. 4).
inline std::vector<float> stretch (const std::vector<float>& x, double factor)
{
    factor = std::min (std::max (factor, 0.25), 4.0);
    if (x.size() < 2 || std::abs (factor - 1.0) < 1.0e-6) return x;
    const size_t n = std::max<size_t> (2, (size_t) std::llround ((double) x.size() * factor));
    std::vector<float> y (n);
    const double step = (double) (x.size() - 1) / (double) (n - 1);
    for (size_t i = 0; i < n; ++i)
    {
        const double pos = (double) i * step;
        const size_t k = std::min ((size_t) pos, x.size() - 2);
        const double f = pos - (double) k;
        y[i] = (float) (x[k] * (1.0 - f) + x[k + 1] * f);
    }
    for (double f = factor; f < 0.75; f *= 2.0)
        for (size_t i = y.size() - 1; i > 0; --i) y[i] = 0.5f * (y[i] + y[i - 1]);
    return y;
}

inline std::vector<std::vector<float>> shapeIr (const std::vector<std::vector<float>>& in, double sampleRate, const Shape& s)
{
    std::vector<std::vector<float>> out;
    for (size_t c = 0; c < std::min<size_t> (2, in.size()); ++c) out.push_back (in[c]);
    if (out.empty() || out[0].empty()) return {};
    const size_t trim = (size_t) std::llround (std::max (0.0, s.startMs) * 0.001 * sampleRate);
    for (auto& ch : out)
    {
        if (trim > 0) ch.erase (ch.begin(), ch.begin() + (std::ptrdiff_t) std::min (trim, ch.size() > 16 ? ch.size() - 16 : (size_t) 0));
        if (std::abs (s.sizePercent - 100.0) > 0.05) ch = stretch (ch, s.sizePercent / 100.0);
        if (s.lengthMs > 0.0)
        {
            const size_t keep = std::max<size_t> (16, (size_t) std::llround (s.lengthMs * 0.001 * sampleRate));
            if (keep < ch.size())
            {
                ch.resize (keep);
                const size_t fade = std::max<size_t> (8, std::min<size_t> (keep / 5, (size_t) (0.03 * sampleRate)));
                for (size_t i = 0; i < fade && i < keep; ++i)
                {
                    const double r = std::cos (0.5 * pi * (double) (i + 1) / (double) fade);
                    ch[keep - fade + i] = (float) (ch[keep - fade + i] * r * r);
                }
            }
        }
    }
    return out;
}
}
