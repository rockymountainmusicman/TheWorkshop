#pragma once
// JUCE-free core of Sand Plate. The sound is cut into 24 slices a third of an octave apart. Each slice shakes the plate in
// its own pattern, and two horns travel over the plate, one for each ear. A horn hears each slice as loudly as the plate moves
// underneath it, and upside down (phase flipped) on the other side of a still line. That is a tremolo and a phase shift that
// happens to every part of the sound at a different moment.
#include "WheelMotion.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace plate
{
constexpr int numBands = 24, numPatterns = 12, chunk = 128;
constexpr double pi = 3.14159265358979323846;

struct Pattern { int m, n, s; };

// The twelve simplest patterns of a square plate, in order of pitch. Slices 1 and 2 share pattern 1, and so on.
inline const std::array<Pattern, numPatterns>& patterns()
{
    static const auto p = []
    {
        struct K { Pattern p; int k; };
        std::vector<K> all;
        for (int m = 0; m <= 6; ++m) for (int n = m; n <= 7; ++n)
            if (m * m + n * n > 1)
            {
                all.push_back ({ { m, n, 1 }, m * m + n * n });
                if (m != n) all.push_back ({ { m, n, -1 }, m * m + n * n });
            }
        std::stable_sort (all.begin(), all.end(), [] (const K& a, const K& b) { return a.k < b.k; });
        std::array<Pattern, numPatterns> out {};
        for (size_t i = 0; i < out.size(); ++i) out[i] = all[i].p;
        return out;
    }();
    return p;
}

// How far the plate moves at x, y (0..1) when it shakes in this pattern: -1..1.
inline double shapeAt (const Pattern& q, double x, double y)
{
    return 0.5 * (std::cos (q.m * pi * x) * std::cos (q.n * pi * y) + q.s * std::cos (q.n * pi * x) * std::cos (q.m * pi * y));
}

struct Params
{
    double speedL = 0.45, speedR = 0.7;          // turns per second
    bool lockL = false, lockR = false;           // true: phaseL / phaseR come from the host's position
    double phaseL = 0.0, phaseR = 0.0;           // turns, at the start of the block
    double travel = 0.3;                         // 0..0.5 of the plate
    double depth = 1.0, ring = 0.12, height = 0.15, wheel = 0.12;   // 0..1 (wheel 0..0.5)
    double lx = 0.3, ly = 0.36, rx = 0.7, ry = 0.6;                 // centres of the two paths, 0..1
};

class Engine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int j = 0; j < numBands; ++j)
        {
            const double f = 60.0 * std::pow (2.0, j / 3.0);
            tanw[(size_t) j] = std::tan (pi * std::min (f, sr * 0.45) / sr);
            const auto& q = patterns()[(size_t) (j / 2)];
            size[(size_t) j] = std::sqrt ((double) (q.m * q.m + q.n * q.n));
        }
        static const int base[4] = { 1433, 1867, 2221, 2707 };
        for (int k = 0; k < 4; ++k) line[(size_t) k].assign ((size_t) std::lround (base[k] * sr / 48000.0), 0.0f);
        roomTone = 1.0 - std::pow (1.0 - 0.42, 48000.0 / sr);
        motion.prepare (sr);
        reset();
    }

    void reset()
    {
        for (auto& c : z) for (auto& b : c) b = {};
        for (auto& g : gain) g.fill (0.0);
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        pos.fill (0); damp.fill (0.0); env.fill (0.0f);
        turnL = 0.0; turnR = 0.5; makeup = 0.0; lastHeight = -1.0;
        motion.reset();
    }

    // l and r in, wet signal out, in place. Any block length; the movement is worked out every 128 samples at most.
    void process (float* l, float* r, int n, const Params& p)
    {
        double hostL = p.phaseL, hostR = p.phaseR;
        for (int at = 0; at < n;)
        {
            const int len = std::min (n - at, chunk);
            move (p, len, hostL, hostR);
            run (l + at, r + at, len, p);
            motion.process (l + at, r + at, len, (float) p.wheel, 2.5f);
            at += len;
        }
    }

    // ---- for the picture
    std::array<double, 4> horns() const { return ear; }                       // left x, y, right x, y
    const std::array<float, numBands>& levels() const { return env; }

    // loudness correction: the average level the horns pick up along their paths, worked out from the settings, so it never pumps
    static double levelFor (const Params& p, const std::array<double, numBands>& sizes)
    {
        double sum = 0.0;
        for (int j = 0; j < numBands; j += 2)
        {
            const double nearness = std::exp (-p.height * 0.18 * sizes[(size_t) j]);
            for (int side = 0; side < 2; ++side) for (int i = 0; i < 16; ++i)
            {
                double x, y; path (p, side, i / 8.0 + 0.03, x, y);
                const double g = nearness * pickup (p, j / 2, x, y); sum += g * g;
            }
        }
        // ringing slices overlap less and a raised horn adds room sound; both corrections (in dB) were measured with pink noise
        const double extra = 4.1 * (1.0 - std::exp (-3.2 * p.ring)) - 2.2 * p.height;
        return trim * std::pow (10.0, extra / 20.0) / std::sqrt (std::max (0.02, sum / (numPatterns * 32.0)));
    }

private:
    static constexpr double trim = 0.6835;                                      // measured: pink noise in = same loudness out

    static void path (const Params& p, int side, double turn, double& x, double& y)
    {
        const double t = 2.0 * pi * turn;
        x = std::clamp ((side ? p.rx : p.lx) + p.travel * std::cos (t), 0.0, 1.0);
        y = std::clamp ((side ? p.ry : p.ly) + p.travel * std::sin (t * 1.5), 0.0, 1.0);
    }
    static double pickup (const Params& p, int pattern, double x, double y)
    {
        return 1.0 - p.depth + p.depth * 1.9 * shapeAt (patterns()[(size_t) pattern], x, y);
    }

    void move (const Params& p, int len, double& hostL, double& hostR)
    {
        const double drift = motion.drift ((float) p.wheel), t = len / sr;
        // the path closes after two turns (1.5 loops up and down for each one across), so the turn count wraps at 2
        auto step = [&] (double& turn, double speed, bool lock, double& host)
        {
            if (lock) { host += speed * t; turn = host; } else turn += speed * drift * t;
            turn -= 2.0 * std::floor (turn * 0.5);
        };
        step (turnL, p.speedL, p.lockL, hostL); step (turnR, p.speedR, p.lockR, hostR);
        path (p, 0, turnL, ear[0], ear[1]); path (p, 1, turnR, ear[2], ear[3]);
    }

    void run (float* l, float* r, int len, const Params& p)
    {
        const double Q = 3.0 * std::pow (30.0, p.ring), k = 1.0 / Q, level = k * std::pow (Q / 3.0, 0.45);
        const double follow = 1.0 - std::pow (0.75, len / (double) chunk), fall = std::pow (0.97, len * 48000.0 / (chunk * sr));
        const double target = levelFor (p, size), m0 = makeup > 0.0 ? makeup : target;
        makeup = m0 + (target - m0) * (1.0 - std::pow (0.95, len / (double) chunk));
        double wl[chunk] {}, wr[chunk] {};
        for (int j = 0; j < numBands; ++j)
        {
            const size_t b = (size_t) j;
            const double g = tanw[b], a1 = 1.0 / (1.0 + g * (g + k)), nearness = std::exp (-p.height * 0.18 * size[b]);
            double pk = 0.0;
            for (int c = 0; c < 2; ++c)
            {
                const float* in = c ? r : l; double* out = c ? wr : wl;
                const double to = nearness * pickup (p, j / 2, ear[(size_t) c * 2], ear[(size_t) c * 2 + 1]);
                double& gc = gain[(size_t) c][b]; const double d = (to - gc) * follow / len; double v = gc;
                double s1 = z[(size_t) c][b].a, s2 = z[(size_t) c][b].b;
                for (int i = 0; i < len; ++i)
                {
                    v += d;
                    const double bp = a1 * (s1 + g * (in[i] - s2)), lp = s2 + g * bp;
                    s1 = 2.0 * bp - s1; s2 = 2.0 * lp - s2;
                    const double y = bp * level; out[i] += y * v;
                    pk = std::max (pk, std::abs (y));
                }
                gc = v; z[(size_t) c][b] = { std::abs (s1) < 1e-15 ? 0.0 : s1, std::abs (s2) < 1e-15 ? 0.0 : s2 };
            }
            env[b] = (float) std::max (pk, env[b] * fall);
        }
        const double h0 = lastHeight < 0.0 ? p.height : lastHeight; lastHeight = h0 + (p.height - h0) * follow;
        for (int i = 0; i < len; ++i)
        {
            const double f = (i + 1) / (double) len, send = 0.3 * (h0 + (lastHeight - h0) * f), mk = m0 + (makeup - m0) * f;
            double o[4], sum = 0.0;
            for (size_t q = 0; q < 4; ++q) { damp[q] += (line[q][(size_t) pos[q]] - damp[q]) * roomTone; o[q] = damp[q]; sum += o[q]; }
            sum *= 0.5;
            for (size_t q = 0; q < 4; ++q)
            {
                const double v = (q & 1 ? wr[i] : wl[i]) * send + 0.86 * (o[q] - sum);
                line[q][(size_t) pos[q]] = std::abs (v) < 1e-15 ? 0.0f : (float) v;
                if (++pos[q] >= (int) line[q].size()) pos[q] = 0;
            }
            l[i] = (float) ((wl[i] + o[0] + o[2]) * mk); r[i] = (float) ((wr[i] + o[1] + o[3]) * mk);
        }
    }

    struct State { double a = 0.0, b = 0.0; };
    double sr = 48000.0, turnL = 0.0, turnR = 0.5, makeup = 0.0, lastHeight = -1.0, roomTone = 0.42;
    std::array<double, numBands> tanw {}, size {};
    std::array<std::array<State, numBands>, 2> z {};
    std::array<std::array<double, numBands>, 2> gain {};
    std::array<float, numBands> env {};
    std::array<double, 4> ear { 0.6, 0.36, 0.4, 0.6 };
    std::array<std::vector<float>, 4> line; std::array<int, 4> pos {}; std::array<double, 4> damp {};
    WheelMotion motion;
};
}
