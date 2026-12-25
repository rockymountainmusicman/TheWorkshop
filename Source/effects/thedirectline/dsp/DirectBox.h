#pragma once
// The Direct Line: two direct boxes. JUCE-free. 1.0 in the plugin is 1 volt in the circuit.
//
//   Tube    a 6N1P with both halves in parallel, self-biased, into a 4.2:1 output transformer. No feedback. 0 to 16 dB is the range of
//           the kind of box it follows; the knob goes on to 28 to push it harder.
//   Clean   a high-impedance transistor box, set to the figures published for that kind: 0.018 % distortion at 1 V peak to peak,
//           1 % at 5 V peak to peak, and a 30 kHz filter on the way out.
//
// Only the figures are followed. The circuit in here is our own.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dl
{
constexpr double pi = 3.14159265358979323846;
inline double dbToLin (double db) { return std::pow (10.0, db / 20.0); }
inline double linToDb (double v)  { return 20.0 * std::log10 (std::max (v, 1.0e-9)); }

enum Voice { tube, clean };
constexpr double realRangeDb = 16.0, padDb = -15.0;

struct Params
{
    int voice = tube;
    double gainDb = 8.0, outputDb = 0.0;
    bool active = true, pad = false, flip = false, match = true;
};

// ---------------------------------------------------------------- oversampling
// Two all-pass chains make a half-band filter (elliptic, after Valenzuela and Constantinides). Hardly any delay, so it can be played through.
class HalfBand
{
public:
    void design (int count, double transition)               // transition: width as a part of the higher rate
    {
        double k = std::tan ((1.0 - transition * 2.0) * pi / 4.0); k *= k;
        const double kk = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = count * 2 + 1;
        a.resize ((size_t) count);
        for (int c = 1; c <= count; ++c)
        {
            double num = 0.0, den = 0.0;
            for (int i = 0, s = 1; i < 12; ++i, s = -s) num += std::pow (q, i * (i + 1)) * std::sin ((i * 2 + 1) * c * pi / order) * s;
            for (int i = 1, s = -1; i < 12; ++i, s = -s) den += std::pow (q, i * i) * std::cos (i * 2 * c * pi / order) * s;
            const double w = num * std::pow (q, 0.25) / (den + 0.5), ww = w * w;
            const double x = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
            a[(size_t) c - 1] = (1.0 - x) / (1.0 + x);
        }
        reset();
    }
    void reset() { up.assign (a.size(), {}); down.assign (a.size(), {}); }

    void rise (double x, double& y0, double& y1) { y0 = chain (up, 0, x); y1 = chain (up, 1, x); }
    double fall (double x0, double x1) { return 0.5 * (chain (down, 0, x1) + chain (down, 1, x0)); }

private:
    struct Memory { double x = 0.0, y = 0.0; };
    double chain (std::vector<Memory>& m, size_t from, double x)
    {
        for (size_t i = from; i < a.size(); i += 2)
        {
            const double y = m[i].x + a[i] * (x - m[i].y);
            m[i].x = x; m[i].y = y; x = y;
        }
        return x;
    }
    std::vector<double> a;
    std::vector<Memory> up, down;
};

class Oversampler
{
public:
    void prepare (double rate)
    {
        stages = rate < 80000.0 ? 2 : rate < 160000.0 ? 1 : 0;
        first.design (12, 0.03); second.design (5, 0.15);
    }
    void reset() { first.reset(); second.reset(); }
    int factor() const { return 1 << stages; }
    template <class F> double process (double x, F&& f)
    {
        if (stages == 0) return f (x);
        double a[2]; first.rise (x, a[0], a[1]);
        if (stages == 1) { a[0] = f (a[0]); a[1] = f (a[1]); return first.fall (a[0], a[1]); }
        for (double& v : a) { double b0, b1; second.rise (v, b0, b1); b0 = f (b0); b1 = f (b1); v = second.fall (b0, b1); }
        return first.fall (a[0], a[1]);
    }
private:
    HalfBand first, second; int stages = 2;
};

struct LowPass                                                // two poles, no peak
{
    void set (double hz, double rate)
    {
        const double w = std::tan (pi * std::min (hz, rate * 0.45) / rate), n = 1.0 / (1.0 + std::sqrt (2.0) * w + w * w);
        b = w * w * n; a1 = 2.0 * (w * w - 1.0) * n; a2 = (1.0 - std::sqrt (2.0) * w + w * w) * n;
    }
    double process (double x) { const double y = b * x + z1; z1 = 2.0 * b * x - a1 * y + z2; z2 = b * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0.0; }
    double b = 1, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
};

// ---------------------------------------------------------------- the tube
// Koren's formula, fitted to the 6N1P's published working point: 250 V, 600 ohms, 7.5 mA, 4.35 mA/V, amplification 35.
class Triode
{
public:
    static constexpr double supply = 250.0, load = 11600.0, cathodeOhms = 300.0, cathodeSeconds = 0.14;

    static double current (double vg, double vp)              // both halves together, in amps
    {
        constexpr double mu = 63.47, kg = 283.1, kp = 132.64, kvb = 300.0;
        vp = std::max (vp, 1.0e-3);
        const double t = kp * (1.0 / mu + vg / std::sqrt (kvb + vp * vp));
        const double e = vp / kp * (t > 40.0 ? t : std::log1p (std::exp (t)));
        return 2.0 * 2.0 * std::pow (std::max (e, 0.0), 1.4) / kg;
    }

    static const Triode& get() { static const Triode t; return t; }

    // the plate's swing for a grid voltage away from idle: 1 V of a small signal comes out as 1 V
    double plate (double e) const
    {
        const double p = std::clamp ((e - low) / step, 1.0, (double) size - 3.0); const int i = (int) p; const double f = p - i;
        const double a = table[(size_t) i - 1], b = table[(size_t) i], c = table[(size_t) i + 1], d = table[(size_t) i + 2];
        return b + 0.5 * f * (c - a + f * (2.0 * a - 5.0 * b + 4.0 * c - d + f * (3.0 * (b - c) + d - a)));
    }
    double gain() const { return amplification; }
    double idleVolts() const { return bias; }
    // how far the cathode wants to move, in volts, when the plate has swung this far
    double cathodeRise (double y) const { return y * amplification / load * cathodeOhms; }

private:
    Triode()
    {
        double lo = 0.0, hi = 20.0;
        for (int i = 0; i < 60; ++i) { const double m = 0.5 * (lo + hi); (current (-m, supply) * cathodeOhms > m ? lo : hi) = m; }
        bias = 0.5 * (lo + hi); idle = current (-bias, supply);
        amplification = (solve (-1.0e-3) - solve (1.0e-3)) / 2.0e-3;
        table.resize ((size_t) size);
        for (int i = 0; i < size; ++i) table[(size_t) i] = (supply - solve (low + step * i)) / amplification;
    }
    double solve (double e) const
    {
        const double g = e - bias, soft = 0.1;                // the grid starts to draw current near 0 V and will hardly go further
        const double over = (g + 0.2) / soft, vg = g - 0.97 * soft * (over > 40.0 ? over : std::log1p (std::exp (over)));
        double lo = 0.0, hi = 1200.0;
        for (int i = 0; i < 60; ++i) { const double m = 0.5 * (lo + hi); (m - supply + (current (vg, m) - idle) * load < 0.0 ? lo : hi) = m; }
        return 0.5 * (lo + hi);
    }
    static constexpr int size = 6001; static constexpr double low = -30.0, step = 0.01;
    double bias = 4.5, idle = 0.015, amplification = 26.0;
    std::vector<double> table;
};

class TubeVoice
{
public:
    void prepare (double rate) { dt = 1.0 / rate; top.set (60000.0, rate); reset(); }
    void reset() { cathode = flux = 0.0; top.reset(); }
    double process (double grid)
    {
        const auto& t = Triode::get();
        const double y = t.plate (grid - cathode);
        cathode += (t.cathodeRise (y) - cathode) * std::min (1.0, dt / Triode::cathodeSeconds);

        // The transformer. Its core holds the sum of the voltage over time, so low notes fill it the most, and a full core draws current
        // out of the tube: the low end rounds off and grows harmonics while the rest stays clear.
        const double v = y * 6.3096;                          // volts on the output side, 16 dB up
        double x = flux;
        for (int i = 0; i < 3; ++i)
        {
            const double q = x / full, f = x - flux - dt * (v - corner * x * (1.0 + q * q)), d = 1.0 + dt * corner * (1.0 + 3.0 * q * q);
            x -= f / d;
        }
        const double out = (x - flux) / dt; flux = x;
        return top.process (out / 6.3096);
    }
private:
    static constexpr double corner = 2.0 * pi * 4.0, full = 0.03;    // -3 dB at 4 Hz; volt-seconds where the core is well into the bend
    double dt = 1.0 / 192000.0, cathode = 0.0, flux = 0.0;
    LowPass top;
};

// ---------------------------------------------------------------- the clean box
class CleanVoice
{
public:
    void prepare (double rate) { block = std::exp (-2.0 * pi * 4.0 / rate); top.set (30000.0, rate); reset(); }
    void reset() { hx = hy = 0.0; top.reset(); }
    double process (double x)
    {
        const double u = x / limit, u2 = u * u, u4 = u2 * u2;
        const double y = x * std::pow (1.0 + u4 * u4 * u2, -0.1) + 0.00072 * std::min (x * x, 9.0);
        hy = block * (hy + y - hx); hx = y;
        return top.process (hy);
    }
    static constexpr double limit = 2.808;
private:
    double block = 0.9999, hx = 0.0, hy = 0.0;
    LowPass top;
};

// ---------------------------------------------------------------- one channel
struct Target                                                 // what the parameters come to, worked out once for each block
{
    explicit Target (const Params& p)
    {
        const double g = p.gainDb + (p.pad ? padDb : 0.0);
        in = dbToLin (g); out = dbToLin (p.outputDb - (p.match ? g : 0.0)) * (p.flip ? -1.0 : 1.0);
        wet = p.active ? 1.0 : 0.0; mix = p.voice == clean ? 1.0 : 0.0;
    }
    double in, out, wet, mix;
};

class Channel
{
public:
    void prepare (double rate, const Target& t)
    {
        sr = rate; over.prepare (rate); over.reset();
        const double high = rate * over.factor(); a.prepare (high); b.prepare (high);
        glide = 1.0 - std::exp (-1.0 / (0.010 * rate));

        // the delay the filters add in the lows and mids, so that On and Off line up
        double sum = 0.0, moment = 0.0;
        for (int i = 0; i < 2048; ++i) { const double y = over.process (i == 0 ? 1.0 : 0.0, [] (double v) { return v; }); sum += y; moment += y * i; }
        latency = (int) std::lround (moment / sum); over.reset();
        dry.fill (0.0); at = 0;

        in = t.in; out = t.out; wetAt = t.wet; mixAt = t.mix; warm = 0; asleep = false;
    }
    int getLatency() const { return latency; }

    double process (double x, const Target& t, double& push)
    {
        in += (t.in - in) * glide; out += (t.out - out) * glide;
        if (asleep && t.wet > 0.0) { asleep = false; warm = 256; }     // let the filters settle before they are heard
        wetAt = warm > 0 ? wetAt : slide (wetAt, t.wet); if (warm > 0) --warm;
        mixAt = slide (mixAt, t.mix);
        const double wet = ease (wetAt), mix = ease (mixAt);

        dry[(size_t) at] = x; const double was = dry[(size_t) ((at - latency) & 63)]; at = (at + 1) & 63;
        if (wet <= 0.0 && warm == 0) { if (! asleep) { over.reset(); a.reset(); b.reset(); asleep = true; } return was; }

        const double v = x * in, level = std::abs (v);
        push = std::max (push, mix > 0.5 ? level / 2.5 : level * dbToLin (-realRangeDb) / 2.2);   // 1 = as far as the real kind goes
        if (mix >= 1.0) a.reset();
        if (mix <= 0.0) b.reset();
        const double y = over.process (v, [this, mix] (double s)
        {
            double sum = 0.0;
            if (mix < 1.0) sum += (1.0 - mix) * 6.30957344480193 * a.process (s * 0.158489319246111);
            if (mix > 0.0) sum += mix * b.process (s);
            return sum;
        });
        return was + wet * (y * out - was);
    }

private:
    double slide (double v, double to) const { const double s = 1.0 / (0.02 * sr); return v < to ? std::min (to, v + s) : std::max (to, v - s); }

    static double ease (double v) { return v * v * (3.0 - 2.0 * v); }                             // no corner where a fade starts

    Oversampler over; TubeVoice a; CleanVoice b;
    std::array<double, 64> dry {}; int at = 0, latency = 0, warm = 0; bool asleep = false;
    double sr = 48000, glide = 0.01, in = 1, out = 1, wetAt = 1, mixAt = 0;
};

class Engine
{
public:
    void prepare (double rate, const Params& p) { const Target t (p); for (auto& c : ch) c.prepare (rate, t); }
    int getLatency() const { return ch[0].getLatency(); }
    template <class T> void process (T* const* x, int channels, int n, const Params& p)
    {
        push = 0.0; const Target t (p);
        for (int c = 0; c < std::min (channels, 2); ++c)
            for (int i = 0; i < n; ++i)
            {
                const double in = std::isfinite ((double) x[c][i]) ? std::clamp ((double) x[c][i], -64.0, 64.0) : 0.0;
                x[c][i] = (T) ch[(size_t) c].process (in, t, push);
            }
    }
    double lastPush() const { return push; }                  // the hardest the circuit was driven in the last block
private:
    std::array<Channel, 2> ch; double push = 0.0;
};
}
