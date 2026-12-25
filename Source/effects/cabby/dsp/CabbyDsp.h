#pragma once
// JUCE-free engine of Cabby: up to five speaker cabinet impulse responses (IRs), lined up in time, balanced against each other,
// and folded into ONE stereo IR. So five cabinets cost the computer as much as one. See docs/circuit-notes.md.
//
//   setCab (slot, ir)    a cabinet, at any sample rate
//   prepare (rate)       the rate in use
//   line up              happens by itself when a cabinet changes: delay, polarity and "does it fit" for each
//   build (settings)     the finished stereo IR and everything the panel shows
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <string>
#include <vector>

namespace cabby
{
constexpr int numSlots = 5, gridSize = 241;          // curves: 24 points for each octave, 20 Hz to 20.5 kHz
constexpr double pi = 3.14159265358979323846, maxSeconds = 0.5, fitLimit = 0.55;

using cplx = std::complex<double>;
using Spec = std::vector<cplx>;
using Grid = std::array<double, gridSize>;

inline double gridHz (int i)      { return 20.0 * std::pow (2.0, i / 24.0); }
inline double dbOf (double power) { return 10.0 * std::log10 (std::max (power, 1.0e-14)); }
inline double fromDb (double db)  { return std::pow (10.0, db / 20.0); }
inline double clamp01 (double v)  { return std::min (1.0, std::max (0.0, v)); }
inline double smoothStep (double v) { v = clamp01 (v); return v * v * (3.0 - 2.0 * v); }
// 1 inside lo..hi, easing to 0 over 'octaves' outside
inline double window (double hz, double lo, double hi, double octaves)
{
    return smoothStep (1.0 - std::log2 (lo / hz) / octaves) * smoothStep (1.0 - std::log2 (hz / hi) / octaves);
}

struct Ir
{
    std::vector<std::vector<float>> ch;              // one channel, or left and right
    double rate = 48000.0;
    bool empty() const { return ch.empty() || ch[0].size() < 16; }
};

// ---------------------------------------------------------------- FFT (power of two)
class Fft
{
public:
    void setSize (int n)
    {
        if (n == size) return;
        size = n; tw.resize ((size_t) n / 2); rev.resize ((size_t) n);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * pi * i / n);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
    }
    void run (Spec& x, bool inverse) const
    {
        for (int i = 0; i < size; ++i) if (rev[(size_t) i] > i) std::swap (x[(size_t) i], x[(size_t) rev[(size_t) i]]);
        for (int len = 2; len <= size; len <<= 1)
            for (int start = 0, half = len / 2, step = size / len; start < size; start += len)
                for (int k = 0; k < half; ++k)
                {
                    const cplx& t = tw[(size_t) (k * step)];
                    const double tr = t.real(), ti = inverse ? -t.imag() : t.imag();
                    cplx& a = x[(size_t) (start + k)]; cplx& b = x[(size_t) (start + k + half)];
                    const double br = b.real() * tr - b.imag() * ti, bi = b.real() * ti + b.imag() * tr;
                    b = { a.real() - br, a.imag() - bi }; a = { a.real() + br, a.imag() + bi };
                }
        if (inverse) for (auto& v : x) v /= (double) size;
    }
    int size = 0;
private:
    std::vector<cplx> tw; std::vector<int> rev;
};

// ---------------------------------------------------------------- sample rate conversion (windowed sinc)
inline std::vector<float> resample (const std::vector<float>& in, double from, double to)
{
    if (std::abs (from - to) < 0.01) return in;
    const double ratio = to / from, cut = std::min (1.0, ratio) * 0.96, half = 32.0 / cut;
    constexpr int perTap = 256;
    std::vector<double> kernel ((size_t) (half * perTap) + 3, 0.0);
    for (size_t i = 0; i < kernel.size(); ++i)
    {
        const double x = (double) i / perTap; if (x >= half) break;
        const double w = 0.42 + 0.5 * std::cos (pi * x / half) + 0.08 * std::cos (2 * pi * x / half);
        kernel[i] = w * (i == 0 ? cut : std::sin (pi * cut * x) / (pi * x));
    }
    std::vector<float> out ((size_t) std::ceil ((double) in.size() * ratio));
    for (size_t n = 0; n < out.size(); ++n)
    {
        const double at = (double) n / ratio; double sum = 0;
        const int a = std::max (0, (int) std::ceil (at - half)), b = std::min ((int) in.size() - 1, (int) std::floor (at + half));
        for (int k = a; k <= b; ++k)
        {
            const double p = std::abs (at - k) * perTap; const auto q = (size_t) p; const double f = p - (double) q;
            sum += in[(size_t) k] * (kernel[q] * (1 - f) + kernel[q + 1] * f);
        }
        out[n] = (float) (sum / ratio);              // an IR keeps its loudness when its samples get closer together
    }
    return out;
}

// ---------------------------------------------------------------- settings and results
enum Flavor { natural, warm, bite, open, numFlavors };
inline double flavorDb (int flavor, double hz)       // broad and gentle: where the group is steered
{
    auto shelfUp = [hz] (double f, double width) { return smoothStep (0.5 + std::log2 (hz / f) / width); };
    switch (flavor)
    {
        case warm: return 1.5 * (1 - shelfUp (260, 3)) - 3.5 * shelfUp (3400, 2.5);
        case bite: return -1.5 * (1 - shelfUp (170, 2)) + 3.5 * window (hz, 1900, 3300, 1.3);
        case open: return -2.5 * window (hz, 280, 520, 1.2) + 3.0 * shelfUp (4500, 2.0);
        default:   return 0.0;
    }
}

struct Slot { double gainDb = 0, balance = 0; bool mute = false, solo = false, flip = false, keep = false; };
struct Settings
{
    std::array<Slot, numSlots> slot;
    bool align = true, fixes = true;                 // fixes: even out, leader and smart EQ together, at matched loudness
    double around = 0, even = 0.6, lead = 0.4, smart = 0.5;   // 0..1
    int leader[3] { 0, 0, 0 };                       // lows, mids, highs: 0 = pick it, 1..5 = that cabinet
    int flavor = natural;
    double lowCutHz = 20, highCutHz = 20000;         // at the ends of their range they are off
};

struct Fit { double delayMs = 0, score = 1; bool loaded = false, turned = false, misfit = false; };
struct Result
{
    std::vector<float> left, right;                  // empty: nothing is loaded, let the sound through
    bool silent = false;
    std::array<Fit, numSlots> fit;
    std::array<bool, numSlots> sounding {};
    std::array<Grid, numSlots> cab {};               // dB, each cabinet as it sits in the blend
    Grid blend {}, before {}, correction {};         // dB, the blend, the blend without the fixes, and what the fixes do to all
    std::array<std::vector<float>, numSlots> wave;   // the first milliseconds, lined up
    int leader[3] { -1, -1, -1 };
    double holdDb = 0, buildUpDb = 0, rate = 48000;
};
constexpr double rangeLo[3] { 70, 300, 2000 }, rangeHi[3] { 300, 2000, 7000 };

// ---------------------------------------------------------------- the rack of five
class Rack
{
public:
    void prepare (double sampleRate) { if (sampleRate != fs) { fs = sampleRate; stale = true; } }
    void setCab (int i, Ir ir)
    {
        const auto most = (size_t) (ir.rate * maxSeconds);
        for (auto& c : ir.ch) if (c.size() > most) { c.resize (most); fadeEnd (c, (size_t) (ir.rate * 0.02)); }
        source[(size_t) i] = std::move (ir); stale = true;
    }
    const Ir& cab (int i) const { return source[(size_t) i]; }
    double rate() const { return fs; }

    Result build (const Settings& s)
    {
        if (stale) { load(); lineUp(); stale = false; }
        Result r; r.rate = fs;
        bool anySolo = false, any = false;
        std::array<bool, numSlots> on {};
        for (int i = 0; i < numSlots; ++i)
        {
            const auto& q = cabs[(size_t) i]; const auto& p = s.slot[(size_t) i];
            r.fit[(size_t) i] = fits[(size_t) i];
            any = any || q.loaded;
            on[(size_t) i] = q.loaded && ! p.mute && (! fits[(size_t) i].misfit || p.keep);
            anySolo = anySolo || (q.loaded && p.solo);
        }
        for (int i = 0; i < numSlots; ++i)           // solo is a listening aid: it plays a benched or muted cabinet too
            r.sounding[(size_t) i] = anySolo ? cabs[(size_t) i].loaded && s.slot[(size_t) i].solo : on[(size_t) i];
        if (! any) return r;

        // 1. each cabinet: the same loudness, its gain, its place in time, its polarity
        const int bins = size / 2 + 1;
        std::array<Spec, numSlots> moved[2]; std::array<Spec, numSlots> mono;
        double shift[numSlots];
        shifts (s.align, shift);
        std::array<Grid, numSlots> power {};
        for (size_t i = 0; i < numSlots; ++i)
        {
            const auto& q = cabs[i]; if (! q.loaded) continue;
            const auto& p = s.slot[i];
            const double g = q.level * fromDb (p.gainDb) * ((s.align && fits[i].turned) != p.flip ? -1.0 : 1.0);
            const cplx step = std::polar (1.0, -2.0 * pi * shift[i] / size); cplx turn (g, 0);
            for (int c = 0; c < 2; ++c) moved[c][i].resize ((size_t) bins);
            mono[i].resize ((size_t) bins);
            for (size_t k = 0; k < (size_t) bins; ++k)
            {
                if (k % 256 == 0) turn = std::polar (1.0, -2.0 * pi * shift[i] * (double) k / size) * g;
                for (int c = 0; c < 2; ++c) moved[c][i][k] = q.x[(size_t) std::min (c, q.channels - 1)][k] * turn;
                mono[i][k] = 0.5 * (moved[0][i][k] + moved[1][i][k]);
                turn *= step;
            }
            power[i] = smooth (mono[i], 1.0 / 6.0);
            r.wave[i] = firstMs (mono[i]);
            for (size_t k = 0; k < gridSize; ++k) r.cab[i][k] = dbOf (power[i][k]);
        }

        // the group is what is switched on. With solo the group's own corrections stay as they are.
        int count = 0; for (bool b : on) count += b;
        std::array<Grid, numSlots> make {};
        const Grid summed = sumPower (mono, on);
        Grid pile {}; double pileMean = 0, pileWeight = 0;
        if (count > 0)
        {
            for (size_t k = 0; k < gridSize; ++k)    // how much more the cabinets add up to than their energies: 0 .. 7 dB for five
            {
                double apart = 0; for (size_t i = 0; i < numSlots; ++i) if (on[i]) apart += power[i][k];
                pile[k] = dbOf (summed[k]) - dbOf (apart);
                const double w = window (gridHz ((int) k), 80, 6000, 0.5); pileMean += w * pile[k]; pileWeight += w;
            }
            pileMean /= pileWeight;
            r.buildUpDb = pileMean;
        }

        // 2. the leader of each range; the others make room where they only repeat it
        const double full = count > 1 ? 10.0 * std::log10 ((double) count) : 1.0;
        for (int z = 0; z < 3; ++z)
        {
            int lead = s.leader[z] - 1;
            if (lead < 0 || ! on[(size_t) lead]) lead = count > 1 ? sweetest (z, on, power) : -1;
            r.leader[z] = lead;
            if (lead < 0 || ! s.fixes || s.lead <= 0) continue;
            for (size_t k = 0; k < gridSize; ++k)
            {
                const double hz = gridHz ((int) k);  // the three ranges cross over and always add up to one
                const double lowMid = smoothStep (0.5 + std::log2 (hz / 300.0) / 1.2), midHigh = smoothStep (0.5 + std::log2 (hz / 2000.0) / 1.2);
                const double zone = z == 0 ? 1 - lowMid : z == 1 ? lowMid * (1 - midHigh) : midHigh;
                const double cut = -8.0 * s.lead * zone * clamp01 (pile[k] / full);
                for (size_t i = 0; i < numSlots; ++i) if (on[i] && (int) i != lead) make[i][k] += cut;
            }
        }
        for (size_t i = 0; i < numSlots; ++i)
            if (on[i] && anyOf (make[i]))
            {
                const Spec h = minimumPhase (toBins (make[i]));
                for (size_t k = 0; k < (size_t) bins; ++k) { moved[0][i][k] *= h[k]; moved[1][i][k] *= h[k]; mono[i][k] *= h[k]; }
                for (size_t k = 0; k < gridSize; ++k) r.cab[i][k] += make[i][k];
            }

        // 3. even out what piles up more than the rest, then the smart EQ on the group as a whole
        if (s.fixes && count > 0)
        {
            const Grid now = sumPower (mono, on);
            Grid cut {};
            if (count > 1)
            {
                double mean = 0; Grid over {};
                for (size_t k = 0; k < gridSize; ++k)
                {
                    double apart = 0; for (size_t i = 0; i < numSlots; ++i) if (on[i]) apart += std::pow (10.0, r.cab[i][k] / 10.0);
                    over[k] = dbOf (now[k]) - dbOf (apart); mean += over[k] * window (gridHz ((int) k), 80, 6000, 0.5);
                }
                mean /= pileWeight;
                for (size_t k = 0; k < gridSize; ++k) cut[k] = -s.even * std::max (0.0, over[k] - mean) * window (gridHz ((int) k), 60, 8000, 0.7);
            }
            Grid flat {}; for (size_t k = 0; k < gridSize; ++k) flat[k] = dbOf (now[k]) + cut[k];
            const Grid trend = average (flat, 24);   // the broad shape, two octaves wide: that is the cabinet, and it stays
            for (size_t k = 0; k < gridSize; ++k)
            {
                const double hz = gridHz ((int) k), harsh = window (hz, 2200, 4800, 0.4);
                const double peak = std::max (0.0, flat[k] - trend[k] - (1.0 - 0.5 * harsh)) * (1.0 + 0.3 * harsh) * window (hz, 70, 7500, 0.5);
                cut[k] += s.smart * (flavorDb (s.flavor, hz) - std::min (9.0, peak));
            }
            r.correction = average (cut, 2);
        }

        // 4. everything into one left and one right
        static constexpr double seat[numSlots] { 0.0, -0.75, 0.75, -1.0, 1.0 }, late[numSlots] { 0.0, 2.9, 4.7, 9.1, 12.7 };   // ms
        Spec total[2]; for (auto& t : total) t.assign ((size_t) bins, {});
        for (size_t i = 0; i < numSlots; ++i)
        {
            if (! r.sounding[i]) continue;
            const double bal = std::min (1.0, std::max (-1.0, s.slot[i].balance + s.around * seat[i]));
            const double g[2] { std::min (1.0, 1.0 - bal), std::min (1.0, 1.0 + bal) };
            const double wait = s.around * late[i] * 0.001 * fs;
            const cplx step = std::polar (1.0, -2.0 * pi * wait / size); cplx turn (1, 0);
            for (size_t k = 0; k < (size_t) bins; ++k)
            {
                if (k % 256 == 0) turn = std::polar (1.0, -2.0 * pi * wait * (double) k / size);
                for (int c = 0; c < 2; ++c) total[c][k] += moved[c][i][k] * turn * g[c];
                turn *= step;
            }
        }
        const Grid sides[2] { smooth (total[0], 1.0 / 6.0), smooth (total[1], 1.0 / 6.0) };
        Grid heard {}; for (size_t k = 0; k < gridSize; ++k) heard[k] = 0.5 * (sides[0][k] + sides[1][k]) * std::pow (10.0, r.correction[k] / 10.0);
        const double loud = loudness (heard);
        r.silent = loud < 1.0e-12;
        const double hold = r.silent ? 0.0 : 1.0 / std::sqrt (loud);     // the blend is always as loud as one cabinet
        r.holdDb = r.silent ? 0.0 : 20.0 * std::log10 (hold);

        auto bin = toBins (r.correction);
        for (int k = 0; k < bins; ++k) bin[(size_t) k] += cutsDb (s, k * fs / size);
        const Spec h = minimumPhase (bin);
        for (auto& t : total) for (size_t k = 0; k < (size_t) bins; ++k) t[k] *= h[k] * hold;
        r.left = finish (total[0]); r.right = finish (total[1]);
        const size_t need = std::max (tailEnd (r.left), tailEnd (r.right));
        for (auto* v : { &r.left, &r.right }) { v->resize (need); fadeEnd (*v, need / 16); }

        // what the panel draws, all from the same zero line
        const double raw = loudness (summed);
        for (size_t k = 0; k < gridSize; ++k)
        {
            const double cuts = cutsDb (s, gridHz ((int) k));
            r.blend[k]  = dbOf (heard[k]) + r.holdDb + cuts;
            r.before[k] = dbOf (summed[k]) - dbOf (raw) + cuts;
        }
        return r;
    }

    // How well another IR would sit with the cabinets that fit, without the one it would replace: 0..1. (Call build first.)
    double fitOf (const Ir& candidate, int replacing)
    {
        if (candidate.empty() || stale) return 0;
        Ir ir = candidate; for (auto& c : ir.ch) c.resize (std::min (c.size(), (size_t) (ir.rate * 0.12)));
        Cab q; loadOne (q, ir);
        Spec others; if (! groupWithout (replacing, others)) return 0;
        double at; bool turned; return match (q.u, others, at, turned);
    }

    // From a curve in dB to an impulse response, minimum phase (also used for the house cabinets and by the tests)
    static std::vector<float> fromCurve (const Grid& db, double rate, int length)
    {
        Rack t; t.fs = rate; t.size = 16384; t.fft.setSize (t.size);
        auto h = t.minimumPhase (t.toBins (db)); auto x = t.finish (h); x.resize ((size_t) length); fadeEnd (x, (size_t) length / 4);
        return x;
    }

private:
    struct Cab { bool loaded = false; int channels = 1; Spec x[2], u; double level = 1, onset = 0; };

    static void fadeEnd (std::vector<float>& v, size_t n)
    {
        n = std::min (n, v.size());
        for (size_t i = 0; i < n; ++i) v[v.size() - 1 - i] *= (float) smoothStep ((double) i / (double) n);
    }
    static bool anyOf (const Grid& g) { for (double v : g) if (std::abs (v) > 0.01) return true; return false; }

    static size_t tailEnd (const std::vector<float>& v)      // where less than -90 dB of the energy is left
    {
        double all = 0; for (float x : v) all += (double) x * x;
        double left = 0; size_t n = v.size();
        while (n > 64 && (left += (double) v[n - 1] * v[n - 1]) < all * 1.0e-9) --n;
        return n;
    }

    void load()
    {
        double seconds = 0.02;
        for (const auto& s : source) if (! s.empty()) seconds = std::max (seconds, (double) s.ch[0].size() / s.rate);
        const int need = (int) ((seconds + 0.06) * fs);
        size = 8192; while (size < need) size *= 2;
        fft.setSize (size);
        for (size_t i = 0; i < numSlots; ++i) { cabs[i] = {}; if (! source[i].empty()) loadOne (cabs[i], source[i]); }
    }

    void loadOne (Cab& q, const Ir& ir)
    {
        q.loaded = true; q.channels = (int) std::min<size_t> (2, ir.ch.size());
        const auto bins = (size_t) size / 2 + 1;
        std::vector<double> sum ((size_t) size, 0.0);
        for (int c = 0; c < q.channels; ++c)
        {
            const auto y = resample (ir.ch[(size_t) c], ir.rate, fs);
            Spec x ((size_t) size);
            for (size_t n = 0; n < std::min (y.size(), x.size()); ++n) { const double v = std::isfinite (y[n]) ? y[n] : 0.0; x[n] = v; sum[n] += v / q.channels; }
            fft.run (x, false); x.resize (bins); q.x[c] = std::move (x);
        }
        double top = 0; for (double v : sum) top = std::max (top, std::abs (v));
        size_t first = 0; while (first + 1 < sum.size() && std::abs (sum[first]) < 0.01 * top) ++first;
        q.onset = (double) first;

        Spec m = q.x[0]; if (q.channels == 2) for (size_t k = 0; k < bins; ++k) m[k] = 0.5 * (m[k] + q.x[1][k]);
        const double loud = loudness (smooth (m, 1.0 / 6.0));
        if (top < 1.0e-9 || loud <= 0) { q = {}; return; }                 // an empty file
        q.level = 1.0 / std::sqrt (loud);

        // for lining up: every octave from 100 Hz to 5 kHz counts the same, whatever the cabinet's tone
        const auto broad = toBins ([&] { auto g = smooth (m, 1.0); for (auto& v : g) v = dbOf (v); return g; }());
        double energy = 0;
        for (size_t k = 0; k < bins; ++k)
        {
            const double hz = std::max (1.0, (double) k * fs / size);
            m[k] *= std::pow (10.0, -broad[k] / 20.0) * std::sqrt (window (hz, 110, 4500, 0.5) / hz);
            energy += std::norm (m[k]);
        }
        for (auto& v : m) v /= std::sqrt (energy);
        q.u = std::move (m);
    }

    // Where a sits best against b: the shift (samples a is late), the polarity, and how alike they are (0..1)
    double match (const Spec& a, const Spec& b, double& late, bool& turned) const
    {
        Spec x ((size_t) size);
        double nb = 0;
        for (size_t k = 0; k < a.size(); ++k) { x[k] = a[k] * std::conj (b[k]); nb += std::norm (b[k]); }
        fft.run (x, true);                                                 // one-sided, so the real part is half the correlation
        const double scale = (double) size / std::sqrt (std::max (nb, 1.0e-30));
        const int reach = std::min (size / 2 - 2, (int) (0.08 * fs));
        double best[2] { -1, -1 }; int at[2] { 0, 0 };
        for (int t = -reach; t <= reach; ++t)
        {
            const double v = x[(size_t) ((t + size) % size)].real() * scale;
            if (v > best[0])  { best[0] = v;  at[0] = t; }
            if (-v > best[1]) { best[1] = -v; at[1] = t; }
        }
        turned = best[1] > best[0] * 1.08;                                 // only when it is clearly the other way round
        const int w = turned ? 1 : 0; const double sign = turned ? -1 : 1;
        auto v = [&] (int t) { return sign * x[(size_t) ((t + size) % size)].real(); };
        const double l = v (at[w] - 1), c = v (at[w]), r = v (at[w] + 1), d = l - 2 * c + r;
        late = at[w] + (std::abs (d) > 1.0e-20 ? 0.5 * (l - r) / d : 0.0);
        return clamp01 (best[w]);
    }

    void addAligned (Spec& to, size_t i, double sign = 1) const
    {
        const double a = lateBy[i]; const cplx step = std::polar (1.0, 2.0 * pi * a / size); cplx turn;
        const double g = (fits[i].turned ? -1.0 : 1.0) * sign;
        for (size_t k = 0; k < to.size(); ++k)
        {
            if (k % 256 == 0) turn = std::polar (1.0, 2.0 * pi * a * (double) k / size);
            to[k] += cabs[i].u[k] * turn * g; turn *= step;
        }
    }
    bool groupWithout (int without, Spec& sum) const
    {
        sum.assign ((size_t) size / 2 + 1, {}); int n = 0;
        for (size_t i = 0; i < numSlots; ++i) if (cabs[i].loaded && ! fits[i].misfit && (int) i != without) { addAligned (sum, i); ++n; }
        return n > 0;
    }

    void lineUp()
    {
        std::vector<size_t> in;
        for (size_t i = 0; i < numSlots; ++i) { fits[i] = {}; lateBy[i] = 0; fits[i].loaded = cabs[i].loaded; if (cabs[i].loaded) in.push_back (i); }
        if (in.size() < 2) return;

        // start from the cabinet that is most like all the others
        double pair[numSlots][numSlots] {}, late[numSlots][numSlots] {}; bool turned[numSlots][numSlots] {};
        for (size_t a : in) for (size_t b : in) if (a < b)
        {
            pair[a][b] = pair[b][a] = match (cabs[a].u, cabs[b].u, late[a][b], turned[a][b]);
            late[b][a] = -late[a][b]; turned[b][a] = turned[a][b];
        }
        while (true)
        {
            size_t centre = in[0]; double most = -1;
            for (size_t a : in) { double t = 0; for (size_t b : in) t += pair[a][b]; if (t > most + 1.0e-9) { most = t; centre = a; } }
            for (size_t a : in) { lateBy[a] = late[a][centre]; fits[a].turned = turned[a][centre]; }
            size_t worst = in[0]; double low = 2;
            for (int pass = 0; pass < 3; ++pass)                           // then each against the sum of the rest
            {
                low = 2;
                for (size_t a : in)
                {
                    Spec rest ((size_t) size / 2 + 1); for (size_t b : in) if (b != a) addAligned (rest, b);
                    double at; bool t; const double score = match (cabs[a].u, rest, at, t);
                    fits[a].score = score;
                    if (a != centre) { lateBy[a] = at; fits[a].turned = t; }
                    if (score < low && (in.size() > 2 || a != centre)) { low = score; worst = a; }
                }
            }
            if (low >= fitLimit) break;
            fits[worst].misfit = true;                                     // the worst one leaves, and the rest are lined up again
            in.erase (std::find (in.begin(), in.end(), worst));
            if (in.size() == 1) { lateBy[in[0]] = 0; fits[in[0]].turned = false; fits[in[0]].score = 1; break; }
        }
        for (size_t i = 0; i < numSlots; ++i)                              // the misfits get their best place too, if they are kept
            if (fits[i].misfit)
            {
                Spec rest; groupWithout ((int) i, rest); double at; bool t; fits[i].score = match (cabs[i].u, rest, at, t);
                lateBy[i] = at; fits[i].turned = t;
            }
        // the front one is "0 ms", the others say how much later they were
        double first = 1.0e9; for (size_t i = 0; i < numSlots; ++i) if (cabs[i].loaded && ! fits[i].misfit) first = std::min (first, lateBy[i]);
        for (size_t i = 0; i < numSlots; ++i) if (cabs[i].loaded) fits[i].delayMs = (lateBy[i] - first) / fs * 1000.0;
    }

    // samples each cabinet is moved. The first sound of the group comes a third of a millisecond in, so nothing is cut off
    void shifts (bool align, double* out) const
    {
        double first = 1.0e9;
        for (size_t i = 0; i < numSlots; ++i)
        {
            out[i] = align ? -lateBy[i] : 0.0;
            if (cabs[i].loaded && ! fits[i].misfit) first = std::min (first, cabs[i].onset + out[i]);
        }
        const double common = fs * 0.00033 - first;
        for (size_t i = 0; i < numSlots; ++i) { out[i] += common; if (cabs[i].loaded) out[i] = std::max (out[i], -cabs[i].onset); }
    }

    // average power in a band around each point of the grid
    Grid smooth (const Spec& x, double octaves) const
    {
        const size_t bins = x.size();
        sums.resize (bins + 1); sums[0] = 0; for (size_t k = 0; k < bins; ++k) sums[k + 1] = sums[k] + std::norm (x[k]);
        auto upTo = [&] (double b) { b = std::min (std::max (b + 0.5, 0.0), (double) bins - 0.001); const auto q = (size_t) b; return sums[q] + (b - (double) q) * (sums[q + 1] - sums[q]); };
        Grid g; const double half = std::pow (2.0, octaves * 0.5), perHz = size / fs;
        for (int i = 0; i < gridSize; ++i)
        {
            const double c = std::min (gridHz (i) * perHz, (double) bins - 2.0), a = std::min (c / half, c - 0.5), b = std::max (c * half, c + 0.5);
            const double top = std::min (b, (double) bins - 1.0);
            g[(size_t) i] = (upTo (top) - upTo (a)) / (top - a);
        }
        return g;
    }
    static Grid average (const Grid& in, int half)
    {
        Grid out {};
        for (int i = 0; i < gridSize; ++i)
        {
            const int h = std::min (half, std::min (i, gridSize - 1 - i)); double t = 0, w = 0;   // Hann-weighted
            for (int k = -h; k <= h; ++k) { const double v = 0.5 + 0.5 * std::cos (pi * k / (h + 1)); t += v * in[(size_t) (i + k)]; w += v; }
            out[(size_t) i] = t / w;
        }
        return out;
    }
    static double loudness (const Grid& power)       // every octave from 80 Hz to 6 kHz counts the same
    {
        double t = 0, w = 0; for (int i = 0; i < gridSize; ++i) { const double v = window (gridHz (i), 80, 6000, 0.5); t += v * power[(size_t) i]; w += v; }
        return t / w;
    }
    Grid sumPower (const std::array<Spec, numSlots>& x, const std::array<bool, numSlots>& on) const
    {
        Spec t ((size_t) size / 2 + 1);
        for (size_t i = 0; i < numSlots; ++i) if (on[i]) for (size_t k = 0; k < t.size(); ++k) t[k] += x[i][k];
        return smooth (t, 1.0 / 6.0);
    }

    // the cabinet with the smoothest, strongest stretch in a range
    static int sweetest (int zone, const std::array<bool, numSlots>& on, const std::array<Grid, numSlots>& power)
    {
        int best = -1; double top = -1.0e9, loudest = -1.0e9; double level[numSlots] {}, rough[numSlots] {};
        for (size_t i = 0; i < numSlots; ++i)
        {
            if (! on[i]) continue;
            Grid db; for (size_t k = 0; k < gridSize; ++k) db[k] = dbOf (power[i][k]);
            const Grid broad = average (db, 18); double p = 0, q = 0, n = 0;
            for (int k = 0; k < gridSize; ++k) if (gridHz (k) >= rangeLo[zone] && gridHz (k) < rangeHi[zone])
            { const double d = db[(size_t) k] - broad[(size_t) k]; q += d * d; p += db[(size_t) k]; n += 1; }
            level[i] = p / n; rough[i] = std::sqrt (q / n); loudest = std::max (loudest, level[i]);
        }
        for (size_t i = 0; i < numSlots; ++i)
            if (on[i] && level[i] > loudest - 12.0) { const double v = 0.25 * (level[i] - loudest) - rough[i]; if (v > top) { top = v; best = (int) i; } }
        return best;
    }

    static double cutsDb (const Settings& s, double hz)                    // 12 dB for each octave
    {
        double p = 1; hz = std::max (hz, 1.0);
        if (s.lowCutHz > 20.5)    p *= 1.0 / (1.0 + std::pow (s.lowCutHz / hz, 4.0));
        if (s.highCutHz < 19900)  p *= 1.0 / (1.0 + std::pow (hz / s.highCutHz, 4.0));
        return std::max (-90.0, dbOf (p));
    }
    std::vector<double> toBins (const Grid& db) const
    {
        std::vector<double> out ((size_t) size / 2 + 1);
        for (size_t k = 0; k < out.size(); ++k)
        {
            const double at = std::min ((double) gridSize - 1.001, std::max (0.0, 24.0 * std::log2 (std::max (1.0, (double) k * fs / size) / 20.0)));
            const auto q = (size_t) at; out[k] = db[q] + (at - (double) q) * (db[q + 1] - db[q]);
        }
        return out;
    }
    Spec minimumPhase (const std::vector<double>& db) const                // no delay and no pre-echo
    {
        Spec x ((size_t) size); const auto half = (size_t) size / 2;
        for (size_t k = 0; k <= half; ++k) x[k] = db[k] * std::log (10.0) / 20.0;
        for (size_t k = 1; k < half; ++k) x[(size_t) size - k] = x[k];
        fft.run (x, true);
        for (size_t k = 1; k < half; ++k) x[k] = 2.0 * x[k].real();
        x[0] = x[0].real(); x[half] = x[half].real();
        for (size_t k = half + 1; k < (size_t) size; ++k) x[k] = 0;
        fft.run (x, false); x.resize (half + 1);
        for (auto& v : x) v = std::exp (v);
        return x;
    }
    std::vector<float> finish (const Spec& half) const
    {
        Spec x ((size_t) size); const auto h = (size_t) size / 2;
        for (size_t k = 0; k <= h; ++k) x[k] = half[k];
        x[0] = x[0].real(); x[h] = x[h].real();
        for (size_t k = 1; k < h; ++k) x[(size_t) size - k] = std::conj (x[k]);
        fft.run (x, true);
        std::vector<float> out ((size_t) size - (size_t) (0.004 * fs));     // the last few ms are what comes before the start
        for (size_t n = 0; n < out.size(); ++n) out[n] = (float) x[n].real();
        return out;
    }
    std::vector<float> firstMs (const Spec& x) const { auto w = finish (x); w.resize ((size_t) (0.004 * fs)); return w; }

    double fs = 48000; int size = 0; bool stale = true;
    Fft fft; mutable std::vector<double> sums;
    std::array<Ir, numSlots> source; std::array<Cab, numSlots> cabs; std::array<Fit, numSlots> fits; std::array<double, numSlots> lateBy {};
};

// ---------------------------------------------------------------- the house cabinets
// Three cabinets with five microphone places each, computed here from curves. They are not captures of any real cabinet.
struct House { const char* name; double lowHz, bump, box, boxDb, bark, barkDb, topHz; };
inline const std::array<House, 3>& houses()
{
    static const std::array<House, 3> h {{ { "House 1x12 open back", 95, 3.0, 420, -3.0, 2500, 5.0, 4900 },
                                           { "House 2x12",           82, 4.0, 380, -4.0, 2900, 6.0, 5400 },
                                           { "House 4x12 closed",    72, 6.0, 450, -5.0, 3300, 7.0, 5000 } }};
    return h;
}
constexpr int numHouse = 15;
inline std::string houseName (int i)
{
    static const char* place[] { "centre", "halfway", "edge", "off to the side", "one step back" };
    return std::string (houses()[(size_t) (i / 5)].name) + " - " + place[i % 5];
}
inline Ir houseIr (int index)
{
    const auto& h = houses()[(size_t) (index / 5)]; const int place = index % 5;
    static constexpr double topDb[] { 3.0, 0.0, -4.0, -6.5, -2.0 }, close[] { 1, 1, 1, 0.8, 0.1 }, later[] { 0, 0.03, 0.07, 0.16, 1.15 }, floorAt[] { 0, 0, 0, 0.12, 0.34 };
    Grid g; uint32_t seed = 77u + (uint32_t) index * 7919u;
    struct Bump { double hz, db, width; }; std::array<Bump, 14> ripple;    // the cone breaking up: different at every place
    for (auto& b : ripple)
    {
        auto next = [&seed] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; };
        b.hz = 500 * std::pow (2.0, next() * 3.7); b.db = (next() * 2 - 1) * 4.0; b.width = 0.10 + 0.22 * next();
    }
    for (int i = 0; i < gridSize; ++i)
    {
        const double hz = gridHz (i); auto bell = [hz] (double f, double w) { const double d = std::log2 (hz / f) / w; return std::exp (-d * d); };
        double db = -dbOf (1 + std::pow (h.lowHz * 0.85 / hz, 5.0)) + h.bump * bell (h.lowHz * 1.25, 0.55) + h.boxDb * bell (h.box, 0.8)
                  + h.barkDb * bell (h.bark, 0.75) - dbOf (1 + std::pow (hz / h.topHz, 9.0)) + topDb[place] * smoothStep (0.5 + std::log2 (hz / 2200) / 3.0)
                  + 2.5 * close[place] * bell (110, 1.2);
        for (const auto& b : ripple) db += b.db * bell (b.hz, b.width);
        g[(size_t) i] = std::max (-70.0, db);
    }
    const auto dry = Rack::fromCurve (g, 48000, 3600);
    const auto wait = (size_t) (later[place] * 48.0), bounce = wait + (size_t) (48.0 * (2.3 + 0.35 * place));
    Ir ir; ir.rate = 48000; ir.ch.assign (1, std::vector<float> (4800, 0.0f)); auto& y = ir.ch[0]; double dull = 0;
    for (size_t n = 0; n < dry.size(); ++n)
    {
        y[n + wait] += dry[n];
        dull += 0.35 * (dry[n] - dull); y[n + bounce] += (float) (floorAt[place] * dull);
    }
    return ir;
}
}
