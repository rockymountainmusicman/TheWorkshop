#pragma once
// Parts shared by the drive pedals: pots, op-amp stages, a small capacitor network solver, diodes and the oversampler. JUCE-free.
// Signals are in volts. 1.0 in the host (full scale) is 1 V, about the hottest peak of a guitar straight into an interface.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace burntumberpedal
{
constexpr double pi = 3.14159265358979323846;

// audio-taper pot: 0 at the bottom, 1 at the top, about 15 % at noon
inline double audioTaper (double x) { return (std::pow (32.0, std::clamp (x, 0.0, 1.0)) - 1.0) / 31.0; }

// analog b(s) / a(s), up to second order, by the bilinear transform
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (std::array<double, 3> b, std::array<double, 3> a, double rate)      // coefficients of 1, s, s^2
    {
        const double c = 2.0 * rate, c2 = c * c, A0 = a[0] + a[1] * c + a[2] * c2;
        b0 = (b[0] + b[1] * c + b[2] * c2) / A0; b1 = 2.0 * (b[0] - b[2] * c2) / A0; b2 = (b[0] - b[1] * c + b[2] * c2) / A0;
        a1 = 2.0 * (a[0] - a[2] * c2) / A0; a2 = (a[0] - a[1] * c + a[2] * c2) / A0;
    }
    double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0.0; }
};

struct HighPass                                                                   // one capacitor into one resistor
{
    double k = 0.0, s = 0.0;
    void set (double hz, double rate) { const double g = std::tan (pi * std::min (hz / rate, 0.49)); k = g / (1.0 + g); }
    double process (double x) { const double v = (x - s) * k, lp = v + s; s = lp + v; return x - lp; }
    void reset() { s = 0.0; }
};

struct LowPass                                                                    // one resistor into one capacitor
{
    double k = 1.0, s = 0.0;
    void set (double hz, double rate) { const double g = std::tan (pi * std::min (hz / rate, 0.49)); k = g / (1.0 + g); }
    double process (double x) { const double v = (x - s) * k, lp = v + s; s = lp + v; return lp; }
    void reset() { s = 0.0; }
};

// Resistors and capacitors between numbered nodes, driven by one voltage, solved with the trapezoidal rule. Node 0 is ground, node 1
// the input. finish() reduces it to a small matrix, so running it is only multiplications.
template <int Nodes, int Caps> class Network
{
public:
    void clear() { G = {}; caps = 0; }
    void resistor (int a, int b, double ohms) { stamp (a, b, 1.0 / ohms); }
    void capacitor (int a, int b, double farads, double rate) { const double g = 2.0 * farads * rate; stamp (a, b, g); cap[(size_t) caps++] = { a, b, g }; }
    void finish()
    {
        constexpr int n = Nodes - 2;                                              // unknown nodes 2 .. Nodes-1
        std::array<std::array<double, 2 * (Nodes - 2)>, Nodes - 2> m {};
        for (int r = 0; r < n; ++r) { for (int c = 0; c < n; ++c) m[r][c] = G[r + 2][c + 2]; m[r][n + r] = 1.0; }
        for (int p = 0; p < n; ++p)
        {
            int best = p; for (int r = p; r < n; ++r) if (std::abs (m[r][p]) > std::abs (m[best][p])) best = r;
            std::swap (m[p], m[best]); const double d = m[p][p]; for (auto& v : m[p]) v /= d;
            for (int r = 0; r < n; ++r) if (r != p) { const double f = m[r][p]; for (int c = 0; c < 2 * n; ++c) m[r][c] -= f * m[p][c]; }
        }
        for (int r = 0; r < n; ++r)
        {
            in[r] = 0.0; for (int c = 0; c < n; ++c) in[r] -= m[r][n + c] * G[c + 2][1];
            for (int k = 0; k < Caps; ++k)
            {
                from[r][k] = 0.0;
                if (cap[k].a >= 2) from[r][k] += m[r][n + cap[k].a - 2];
                if (cap[k].b >= 2) from[r][k] -= m[r][n + cap[k].b - 2];
            }
        }
    }
    double process (double x, int out)
    {
        std::array<double, Nodes> v {}; v[1] = x;
        for (int r = 0; r < Nodes - 2; ++r) { double s = in[r] * x; for (int k = 0; k < Caps; ++k) s += from[r][k] * hist[k]; v[(size_t) r + 2] = s; }
        for (int k = 0; k < Caps; ++k) hist[k] = 2.0 * cap[k].g * (v[(size_t) cap[k].a] - v[(size_t) cap[k].b]) - hist[k];
        return v[(size_t) out];
    }
    void reset() { hist = {}; }
private:
    struct Cap { int a, b; double g; };
    void stamp (int a, int b, double g) { G[a][a] += g; G[b][b] += g; G[a][b] -= g; G[b][a] -= g; }
    std::array<std::array<double, Nodes>, Nodes> G {};
    std::array<Cap, Caps> cap {}; int caps = 0;
    std::array<double, Nodes> in {}; std::array<std::array<double, Caps>, Nodes> from {}; std::array<double, Caps> hist {};
};

// a pair of diodes, one each way: I = 2 Is sinh (V / nVt)
struct Diodes
{
    double Is, nVt;
    // the voltage where  g v + 2 Is sinh (v / nVt) = i.  Starts above the answer, where Newton's steps only ever come down to it.
    double solve (double i, double g) const
    {
        const double m = std::abs (i);
        if (m < 1.0e-15) return i / (g + 2.0 * Is / nVt);
        double v = std::min (m / (g + 2.0 * Is / nVt), nVt * std::asinh (m / (2.0 * Is)));
        for (int k = 0; k < 8; ++k)
        {
            const double e = std::exp (v / nVt), r = 1.0 / e, step = (g * v + Is * (e - r) - m) / (g + Is / nVt * (e + r));
            v -= step; if (step < 1.0e-4) break;
        }
        return i < 0.0 ? -v : v;
    }
};

// A diode pair fed through a resistor, averaged between one sample and the next (first-order antiderivative anti-aliasing), so a hard
// clip does not fold back down as false notes. The antiderivative of v over i is known exactly:  i v - g v^2 / 2 - 2 Is nVt cosh (v / nVt).
struct ClipToGround
{
    double i1 = 0.0, F1 = 0.0; bool fresh = true;
    void reset() { fresh = true; }
    double process (const Diodes& d, double i, double g)
    {
        const double v = d.solve (i, g), s = i - g * v, F = i * v - 0.5 * g * v * v - d.nVt * std::sqrt (s * s + 4.0 * d.Is * d.Is), di = i - i1;
        const double y = ! fresh && std::abs (di) > 1.0e-7 ? (F - F1) / di : v;
        i1 = i; F1 = F; fresh = false; return y;
    }
};

// The output of an amplifier on a 9 V supply: straight, then bending into its limits, each side with its own knee (volts; small is
// firm). Averaged between samples like the diodes above.
class Rails
{
public:
    Rails (double topVolts, double bottomVolts, double topKnee, double bottomKnee) : T (topVolts), B (bottomVolts), dT (topKnee * topKnee), dB (bottomKnee * bottomKnee)
    { zero = 0.5 * (std::sqrt (B * B + dB) - std::sqrt (T * T + dT)); }
    void reset() { x1 = 0.0; F1 = F (0.0); }
    double process (double x)
    {
        const double f = F (x), d = x - x1, y = std::abs (d) > 1.0e-5 ? (f - F1) / d : curve (0.5 * (x + x1));
        x1 = x; F1 = f; return y;
    }
    double curve (double x) const { return 0.5 * (std::sqrt ((x + B) * (x + B) + dB) - std::sqrt ((x - T) * (x - T) + dT)) - zero; }
private:
    static double part (double u, double d) { const double r = std::sqrt (u * u + d), a = std::abs (u), l = 0.5 * d * std::log (a + r); return 0.25 * u * r + 0.5 * (u < 0.0 ? 0.5 * d * std::log (d) - l : l); }
    double F (double x) const { return part (x + B, dB) - part (x - T, dT) - zero * x; }
    double T, B, dT, dB, zero, x1 = 0.0, F1 = 0.0;
};

// Half-band filter from two chains of all-passes (Valenzuela and Constantinides). Little delay and little work.
class HalfBand
{
public:
    static constexpr int N = 8;
    HalfBand()
    {
        const double tr = 0.05;                                                   // transition width, of the higher rate
        double k = std::tan ((1.0 - tr * 2.0) * pi / 4.0); k *= k;
        const double kk = std::sqrt (std::sqrt (1.0 - k * k)), e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e, q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = N * 2 + 1;
        for (int i = 0; i < N; ++i)
        {
            double num = 0, den = 0.5, sign = 1;
            for (int j = 0; j < 12; ++j, sign = -sign) num += sign * std::pow (q, j * (j + 1)) * std::sin ((2 * j + 1) * (i + 1) * pi / order);
            sign = -1; for (int j = 1; j < 12; ++j, sign = -sign) den += sign * std::pow (q, j * j) * std::cos (2 * j * (i + 1) * pi / order);
            const double w = num * std::pow (q, 0.25) / den, w2 = w * w, u = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            a[(size_t) i] = (1.0 - u) / (1.0 + u);
        }
        reset();
    }
    void reset() { x.fill (0.0); y.fill (0.0); }
    void up (double in, double& first, double& second) { first = chain (in, 0); second = chain (in, 1); }
    double down (double first, double second) { return 0.5 * (chain (second, 0) + chain (first, 1)); }
    double delay() const { double d = 0; for (double c : a) d += (1.0 - c) / (1.0 + c); return d; }   // there and back, for low notes, in samples of the lower rate
private:
    double chain (double v, int from)
    {
        for (int i = from; i < N; i += 2) { const size_t s = (size_t) i; const double r = (v - y[s]) * a[s] + x[s]; x[s] = v; y[s] = r; v = r; }
        return v;
    }
    std::array<double, N> a {}, x {}, y {};
};

constexpr int kKnobs = 4;                                                         // knob 0 .. 2 (0 to 1) and one switch
using Settings = std::array<double, kKnobs>;

// Two channels of a circuit at about 192 kHz. Circuit has  prepare (rate), set (Settings), reset(), double process (double).
template <class Circuit> class Engine
{
public:
    void prepare (double rate, const Settings& s)
    {
        stages = rate < 60000.0 ? 2 : rate < 120000.0 ? 1 : 0; sr = rate;
        for (auto& c : ch) c.circuit.prepare (rate * (1 << stages));
        glide = 1.0 - std::exp (-kStep / (0.015 * rate)); now = want = s; reset();
    }
    void reset()
    {
        now = want; for (auto& c : ch) { c.circuit.set (now); c.circuit.reset(); for (auto& f : c.up) f.reset(); for (auto& f : c.down) f.reset(); }
        left = 0; same = true;
    }
    int latency() const { const double d = HalfBand().delay(); return (int) std::lround (stages == 2 ? 1.5 * d : stages == 1 ? d : 0.0); }

    template <class T> void process (T* const* x, int channels, int n, const Settings& s)
    {
        want = s;
        for (int at = 0; at < n;)
        {
            if (left == 0) { left = kStep; move(); }
            const int m = std::min (left, n - at);
            // a mono guitar on a stereo track costs one channel, not two
            bool twin = channels > 1; for (int i = at; twin && i < at + m; ++i) twin = ! (x[0][i] < x[1][i] || x[0][i] > x[1][i]);
            if (channels > 1 && ! twin && same) ch[1] = ch[0];
            same = channels < 2 || twin;
            run (ch[0], x[0] + at, m); if (channels > 1) { if (twin) std::copy (x[0] + at, x[0] + at + m, x[1] + at); else run (ch[1], x[1] + at, m); }
            at += m; left -= m;
        }
    }

private:
    static constexpr int kStep = 32;
    struct Channel { Circuit circuit; std::array<HalfBand, 2> up, down; };
    void move()
    {
        bool moved = false;
        for (int k = 0; k < kKnobs; ++k)
            if (now[(size_t) k] < want[(size_t) k] || now[(size_t) k] > want[(size_t) k])
            {
                auto& v = now[(size_t) k]; v += (want[(size_t) k] - v) * (k == kKnobs - 1 ? 1.0 : glide);
                if (std::abs (v - want[(size_t) k]) < 1.0e-5) v = want[(size_t) k];
                moved = true;
            }
        if (moved) for (auto& c : ch) c.circuit.set (now);
    }
    template <class T> void run (Channel& c, T* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double in = std::isfinite ((double) x[i]) ? std::clamp ((double) x[i], -30.0, 30.0) : 0.0; double y;
            if (stages == 0) y = c.circuit.process (in);
            else
            {
                double a, b; c.up[0].up (in, a, b);
                if (stages == 1) { a = c.circuit.process (a); b = c.circuit.process (b); }
                else for (double* v : { &a, &b }) { double p, q; c.up[1].up (*v, p, q); p = c.circuit.process (p); q = c.circuit.process (q); *v = c.down[1].down (p, q); }
                y = c.down[0].down (a, b);
            }
            x[i] = (T) y;
        }
    }
    std::array<Channel, 2> ch; Settings now {}, want {}; double sr = 48000.0, glide = 1.0; int stages = 2, left = 0; bool same = true;
};
}
