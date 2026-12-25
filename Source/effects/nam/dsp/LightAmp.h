#pragma once
// LightAmp: a capture written again as our own light code. A bank of tuned filters feeds a few rows of eight small drive stages,
// each stage with its own filter after it, and their outputs are mixed. learn() fits it to any amp model by playing a
// guitar-like test signal through the model and turning every value until the two sound alike.
// Plain C++, no libraries, so the pedal can use it too.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <thread>
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
 #include <emmintrin.h>
 #define LIGHTAMP_SSE 1
#elif defined(__ARM_NEON) || defined(_M_ARM64)
 #include <arm_neon.h>
 #define LIGHTAMP_NEON 1
#endif

namespace lightamp
{
// four numbers at once
struct V
{
   #if LIGHTAMP_SSE
    __m128 v;
    static V load (const float* p) { return { _mm_loadu_ps (p) }; }
    static V all (float x)         { return { _mm_set1_ps (x) }; }
    void store (float* p) const    { _mm_storeu_ps (p, v); }
    friend V operator+ (V a, V b)  { return { _mm_add_ps (a.v, b.v) }; }
    friend V operator- (V a, V b)  { return { _mm_sub_ps (a.v, b.v) }; }
    friend V operator* (V a, V b)  { return { _mm_mul_ps (a.v, b.v) }; }
    friend V operator/ (V a, V b)  { return { _mm_div_ps (a.v, b.v) }; }
    static V low (V a, V b)        { return { _mm_min_ps (a.v, b.v) }; }
    static V high (V a, V b)       { return { _mm_max_ps (a.v, b.v) }; }
   #elif LIGHTAMP_NEON
    float32x4_t v;
    static V load (const float* p) { return { vld1q_f32 (p) }; }
    static V all (float x)         { return { vdupq_n_f32 (x) }; }
    void store (float* p) const    { vst1q_f32 (p, v); }
    friend V operator+ (V a, V b)  { return { vaddq_f32 (a.v, b.v) }; }
    friend V operator- (V a, V b)  { return { vsubq_f32 (a.v, b.v) }; }
    friend V operator* (V a, V b)  { return { vmulq_f32 (a.v, b.v) }; }
    friend V operator/ (V a, V b)  { return { vdivq_f32 (a.v, b.v) }; }
    static V low (V a, V b)        { return { vminq_f32 (a.v, b.v) }; }
    static V high (V a, V b)       { return { vmaxq_f32 (a.v, b.v) }; }
   #else
    float v[4];
    static V load (const float* p) { V r; std::memcpy (r.v, p, 16); return r; }
    static V all (float x)         { return { { x, x, x, x } }; }
    void store (float* p) const    { std::memcpy (p, v, 16); }
    template <typename F> static V each (V a, V b, F f) { V r; for (int i = 0; i < 4; ++i) r.v[i] = f (a.v[i], b.v[i]); return r; }
    friend V operator+ (V a, V b)  { return each (a, b, [] (float x, float y) { return x + y; }); }
    friend V operator- (V a, V b)  { return each (a, b, [] (float x, float y) { return x - y; }); }
    friend V operator* (V a, V b)  { return each (a, b, [] (float x, float y) { return x * y; }); }
    friend V operator/ (V a, V b)  { return each (a, b, [] (float x, float y) { return x / y; }); }
    static V low (V a, V b)        { return each (a, b, [] (float x, float y) { return std::min (x, y); }); }
    static V high (V a, V b)       { return each (a, b, [] (float x, float y) { return std::max (x, y); }); }
   #endif
    float sum() const { float t[4]; store (t); return t[0] + t[1] + t[2] + t[3]; }
};

constexpr int C = 8;                     // stages in a row
inline V drive (V x)                     // a smooth drive curve, flat from 3 on
{
    x = V::high (V::all (-3), V::low (V::all (3), x));
    const V q = x * x;
    return x * (V::all (27) + q) / (V::all (27) + V::all (9) * q);
}
inline V slope (V x)
{
    x = V::high (V::all (-3), V::low (V::all (3), x));
    const V q = x * x, d = V::all (3) + q, n = V::all (9) - q;
    return n * n / (V::all (9) * d * d);
}

// Everything that is learned, in one list of numbers. A row: W (8 x 8, column by column), bias, and per stage a filter:
// pole radius and angle (as p, q), direct, real and imaginary mix. Row 0 is the filter bank: no W, no drive. Then the mix
// of every row's outputs, the straight-through amount and a constant.
struct Shape
{
    int rows = 3;                        // rows with drive
    int taps = 0;                        // length of the last filter, for speaker cabinets (a multiple of 4)
    static constexpr int kFilter = 5 * C, kRow = C * C + C + kFilter;
    int filterAt (int r) const { return r == 0 ? 0 : kFilter + (r - 1) * kRow + C * C + C; }
    int mixAt (int r) const    { return r == 0 ? 0 : kFilter + (r - 1) * kRow; }
    int outAt() const          { return kFilter + rows * kRow; }
    int lastAt() const         { return outAt() + (rows + 1) * C + 2; }
    int size() const           { return lastAt() + taps; }
};

inline float radius (float p) { return std::exp (-std::exp (p)); }
inline float angle (float q)  { return 3.1f / (1.0f + std::exp (-q)); }

// sum of a[i] * b[i]; p += x * a[i]
inline float dot (const float* a, const float* b, int n)
{
    V s = V::all (0), t = s;
    int i = 0;
    for (; i + 8 <= n; i += 8) { s = s + V::load (a + i) * V::load (b + i); t = t + V::load (a + i + 4) * V::load (b + i + 4); }
    for (; i < n; i += 4) s = s + V::load (a + i) * V::load (b + i);
    return (s + t).sum();
}
inline void addTo (float* p, const float* a, float x, int n)
{
    const V v = V::all (x);
    for (int i = 0; i < n; i += 4) (V::load (p + i) + v * V::load (a + i)).store (p + i);
}

struct Filter { alignas (16) float re[C], im[C], g[C], d[C], a[C], b[C]; };
inline Filter filterFrom (const float* w)
{
    Filter f;
    for (int c = 0; c < C; ++c)
    {
        const float r = radius (w[c]), t = angle (w[C + c]);
        f.re[c] = r * std::cos (t); f.im[c] = r * std::sin (t); f.g[c] = 1.0f - r;
        f.d[c] = w[2 * C + c]; f.a[c] = w[3 * C + c]; f.b[c] = w[4 * C + c];
    }
    return f;
}

// ------------------------------------------------------------------------------------------------------------ playing
class Player
{
public:
    Player (Shape s, std::vector<float> weights) : shape (s), w (std::move (weights)), sr ((size_t) (s.rows + 1) * C), si (sr.size()), past ((size_t) s.taps * 2, 0.0f)
    {
        for (int k = 0; k < s.taps; ++k) last.push_back (w[(size_t) (s.lastAt() + s.taps - 1 - k)]);
        for (int r = 0; r <= shape.rows; ++r) filters.push_back (filterFrom (w.data() + shape.filterAt (r)));
        settle();
    }
    void settle()                        // as after a long silence
    {
        std::fill (sr.begin(), sr.end(), 0.0f); std::fill (si.begin(), si.end(), 0.0f); std::fill (past.begin(), past.end(), 0.0f);
        float z[256] = {}, y[256];
        for (int i = 0; i < 190; ++i) process (z, y, 256);
    }
    void process (const float* in, float* out, int n)
    {
        const float* mix = w.data() + shape.outAt();
        const float straight = mix[(shape.rows + 1) * C], offset = mix[(shape.rows + 1) * C + 1];
        for (int i = 0; i < n; ++i)
        {
            const float x = in[i];
            V lo = V::all (x), hi = lo, sum = V::all (0);
            for (int r = 0; r <= shape.rows; ++r)
            {
                if (r > 0)
                {
                    const float* m = w.data() + shape.mixAt (r);
                    float h[C]; lo.store (h); hi.store (h + 4);
                    V a = V::load (m + C * C), b = V::load (m + C * C + 4);
                    for (int k = 0; k < C; ++k) { const V s = V::all (h[k]); a = a + s * V::load (m + k * C); b = b + s * V::load (m + k * C + 4); }
                    lo = drive (a); hi = drive (b);
                }
                float* p = sr.data() + r * C; float* q = si.data() + r * C;
                lo = ring (filters[(size_t) r], 0, lo, p, q);
                hi = ring (filters[(size_t) r], 4, hi, p, q);
                sum = sum + lo * V::load (mix + r * C) + hi * V::load (mix + r * C + 4);
            }
            float y = sum.sum() + straight * x + offset;
            if (const int T = shape.taps; T > 0)
            {   // written twice, so that the last T are always in one piece
                past[(size_t) where] = past[(size_t) (where + T)] = y;
                where = where + 1 == T ? 0 : where + 1;
                y = dot (last.data(), past.data() + where, T);
            }
            out[i] = y;
        }
    }
    const std::vector<float>& weights() const { return w; }
    Shape shape;

private:
    static V ring (const Filter& f, int o, V v, float* p, float* q)
    {
        const V re = V::load (f.re + o), im = V::load (f.im + o), a = V::load (p + o), b = V::load (q + o);
        const V s = re * a - im * b + V::load (f.g + o) * v, t = im * a + re * b + V::all (1.0e-20f);
        s.store (p + o); t.store (q + o);
        return V::load (f.d + o) * v + V::load (f.a + o) * s + V::load (f.b + o) * t;
    }
    std::vector<float> w, sr, si, past, last;
    int where = 0;
    std::vector<Filter> filters;
};

// ----------------------------------------------------------------------------------------------------------- learning
// One stretch of sound: plays it, compares with the target after `lead` samples, and adds how the error changes with each
// value to grad. Returns the error.
class Tape
{
public:
    double run (const Shape& s, const float* w, const float* x, const float* target, int n, int lead, float weight, float* grad)
    {
        const int R = s.rows + 1;
        const size_t need = (size_t) n * R * C;
        if (u.size() < need) { u.resize (need); v.resize (need); y.resize (need); a.resize (need); b.resize (need); }
        err.resize ((size_t) n); gy.resize ((size_t) n * C); gv.resize ((size_t) n * C);
        std::vector<Filter> f; for (int r = 0; r < R; ++r) f.push_back (filterFrom (w + s.filterAt (r)));
        const float* mix = w + s.outAt();
        const float straight = mix[R * C], offset = mix[R * C + 1];

        for (int i = 0; i < n; ++i) err[(size_t) i] = straight * x[i] + offset;
        for (int r = 0; r < R; ++r)
        {
            float* U = u.data() + (size_t) r * n * C; float* T = v.data() + (size_t) r * n * C; float* Y = y.data() + (size_t) r * n * C;
            float* A = a.data() + (size_t) r * n * C; float* B = b.data() + (size_t) r * n * C;
            const float* before = Y - (size_t) n * C; const float* m = w + s.mixAt (r);
            for (int o = 0; o < C; o += 4)
            {
                const V re = V::load (f[r].re + o), im = V::load (f[r].im + o), g = V::load (f[r].g + o), d = V::load (f[r].d + o), ca = V::load (f[r].a + o), cb = V::load (f[r].b + o);
                V p = V::all (0), q = p;
                for (int i = 0; i < n; ++i)
                {
                    V t;
                    if (r == 0) t = V::all (x[i]);
                    else
                    {
                        V e = V::load (m + C * C + o); const float* h = before + i * C;
                        for (int k = 0; k < C; ++k) e = e + V::all (h[k]) * V::load (m + k * C + o);
                        e.store (U + i * C + o); t = drive (e);
                    }
                    const V p2 = re * p - im * q + g * t; q = im * p + re * q + V::all (1.0e-20f); p = p2;
                    t.store (T + i * C + o); p.store (A + i * C + o); q.store (B + i * C + o);
                    (d * t + ca * p + cb * q).store (Y + i * C + o);
                }
            }
            const V l = V::load (mix + r * C), h = V::load (mix + r * C + 4);
            for (int i = 0; i < n; ++i) err[(size_t) i] += (l * V::load (Y + i * C) + h * V::load (Y + i * C + 4)).sum();
        }

        const int K = s.taps;
        if (K > 0)
        {   // the last filter
            rev.resize ((size_t) K); for (int k = 0; k < K; ++k) rev[(size_t) k] = w[s.lastAt() + K - 1 - k];
            dry.assign ((size_t) K - 1, 0.0f); dry.insert (dry.end(), err.begin(), err.end());
            for (int i = 0; i < n; ++i) err[(size_t) i] = dot (rev.data(), dry.data() + i, K);
        }

        // the error: plain, plus once more with the highs lifted, so that the top end counts
        double loss = 0;
        constexpr float k = 0.9f;
        std::vector<float>& e = err; float last = 0;
        for (int i = 0; i < n; ++i) { if (i < lead) e[(size_t) i] = 0; else e[(size_t) i] -= target[i]; }
        grads.assign ((size_t) n + 1, 0.0f);
        for (int i = lead; i < n; ++i)
        {
            const float z = e[(size_t) i], hi = z - k * last; last = z;
            loss += (double) (z * z + kHighs * hi * hi) * weight;
            grads[(size_t) i] += 2 * weight * (z + kHighs * hi);
            if (i > lead) grads[(size_t) i - 1] -= 2 * weight * kHighs * k * hi;
        }
        if (K > 0)
        {
            std::vector<float> gk ((size_t) K, 0.0f); back.assign ((size_t) (n + K), 0.0f);
            for (int i = lead; i < n; ++i) { addTo (gk.data(), dry.data() + i, grads[(size_t) i], K); addTo (back.data() + i, rev.data(), grads[(size_t) i], K); }
            for (int k = 0; k < K; ++k) grad[s.lastAt() + k] += gk[(size_t) (K - 1 - k)];
            std::copy (back.begin() + K - 1, back.begin() + K - 1 + n, grads.begin());
        }
        const float* ge = grads.data();

        double gs = 0, go = 0; for (int i = 0; i < n; ++i) { gs += ge[i] * x[i]; go += ge[i]; }
        grad[s.outAt() + R * C] += (float) gs; grad[s.outAt() + R * C + 1] += (float) go;

        std::fill (gy.begin(), gy.end(), 0.0f);                        // from the row above
        for (int r = R - 1; r >= 0; --r)
        {
            const float* U = u.data() + (size_t) r * n * C; const float* T = v.data() + (size_t) r * n * C; const float* Y = y.data() + (size_t) r * n * C;
            const float* A = a.data() + (size_t) r * n * C; const float* B = b.data() + (size_t) r * n * C;
            float* gf = grad + s.filterAt (r); float* gm = grad + s.outAt() + r * C;
            for (int o = 0; o < C; o += 4)
            {
                const V re = V::load (f[r].re + o), im = V::load (f[r].im + o), g = V::load (f[r].g + o), d = V::load (f[r].d + o), ca = V::load (f[r].a + o), cb = V::load (f[r].b + o), mx = V::load (mix + r * C + o);
                V p = V::all (0), q = p, dd = p, da = p, db = p, dm = p, dre = p, dim = p, dg = p;
                for (int i = n - 1; i >= 0; --i)
                {
                    const V e2 = V::all (ge[i]), G = V::load (gy.data() + i * C + o) + e2 * mx, t = V::load (T + i * C + o);
                    dm = dm + e2 * V::load (Y + i * C + o);
                    const V sA = V::load (A + i * C + o), sB = V::load (B + i * C + o);
                    dd = dd + G * t; da = da + G * sA; db = db + G * sB;
                    const V p2 = ca * G + re * p + im * q; q = cb * G + re * q - im * p; p = p2;
                    if (i > 0)
                    {
                        const V a1 = V::load (A + (i - 1) * C + o), b1 = V::load (B + (i - 1) * C + o);
                        dre = dre + p * a1 + q * b1; dim = dim + q * a1 - p * b1;
                    }
                    dg = dg + p * t;
                    (d * G + g * p).store (gv.data() + i * C + o);
                }
                float t1[4], t2[4], t3[4]; dre.store (t1); dim.store (t2); dg.store (t3);
                for (int c = 0; c < 4; ++c)
                {
                    const float P = w[s.filterAt (r) + o + c], Q = w[s.filterAt (r) + C + o + c];
                    const float rad = radius (P), th = angle (Q), cs = std::cos (th), sn = std::sin (th);
                    gf[o + c]     += (t1[c] * cs + t2[c] * sn - t3[c]) * (-std::exp (P) * rad);
                    gf[C + o + c] += rad * (t2[c] * cs - t1[c] * sn) * th * (1.0f - th / 3.1f);
                }
                add (gf + 2 * C + o, dd); add (gf + 3 * C + o, da); add (gf + 4 * C + o, db); add (gm + o, dm);
            }
            if (r == 0) break;
            const float* m = w + s.mixAt (r); float* gw = grad + s.mixAt (r); const float* before = Y - (size_t) n * C;
            V W[C][2]; for (auto& c : W) c[0] = c[1] = V::all (0);
            V b0 = V::all (0), b1 = b0;
            for (int i = 0; i < n; ++i)
            {
                const V l = V::load (gv.data() + i * C) * slope (V::load (U + i * C)), h = V::load (gv.data() + i * C + 4) * slope (V::load (U + i * C + 4));
                b0 = b0 + l; b1 = b1 + h;
                for (int c = 0; c < C; ++c)
                {
                    const V s1 = V::all (before[i * C + c]);
                    W[c][0] = W[c][0] + l * s1; W[c][1] = W[c][1] + h * s1;
                    gy[(size_t) (i * C + c)] = (l * V::load (m + c * C) + h * V::load (m + c * C + 4)).sum();
                }
            }
            for (int c = 0; c < C; ++c) { add (gw + c * C, W[c][0]); add (gw + c * C + 4, W[c][1]); }
            add (gw + C * C, b0); add (gw + C * C + 4, b1);
        }
        return loss;
    }
    static constexpr float kHighs = 1.0f;

private:
    static void add (float* p, V x) { (V::load (p) + x).store (p); }
    std::vector<float> u, v, y, a, b, err, gy, gv, grads, rev, dry, back;
};

struct Rng { uint32_t s = 1; float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) / 16777216.0f; } float both() { return next() * 2 - 1; } };

inline std::vector<float> firstGuess (const Shape& s, uint32_t seed)
{
    std::vector<float> w ((size_t) s.size(), 0.0f); Rng g; g.s = seed;
    for (int r = 0; r <= s.rows; ++r)
    {
        float* f = w.data() + s.filterAt (r);
        for (int c = 0; c < C; ++c)
        {   // the filters spread over the guitar's range
            const float hz = 40.0f * std::pow (250.0f, ((float) c + 0.5f * g.next()) / (float) C), t = 6.2832f * hz / 48000.0f;
            f[c] = std::log (t); f[C + c] = std::log (std::max (0.002f, t * 0.5f) / 3.1f);
            f[2 * C + c] = g.both() * 0.5f + 0.5f; f[3 * C + c] = g.both(); f[4 * C + c] = g.both();
        }
        if (r > 0)
        {
            float* m = w.data() + s.mixAt (r);
            for (int i = 0; i < C * C; ++i) m[i] = g.both() * 0.6f;
            for (int i = 0; i < C; ++i) m[C * C + i] = g.both() * 0.3f;
        }
        for (int c = 0; c < C; ++c) w[(size_t) (s.outAt() + r * C + c)] = g.both() * 0.1f;
    }
    if (s.taps > 0) w[(size_t) s.lastAt()] = 1.0f;
    return w;
}

struct Lesson { int steps = 6000, batch = 4, length = 4096, lead = 2048, threads = 1; float rate = 0.02f; uint32_t seed = 7; };

// How far a copy is off, as a share of the sound's power: the middle one of many one second stretches.
inline float distance (const std::vector<float>& copy, const std::vector<float>& real)
{
    std::vector<double> parts;
    for (size_t at = 0; at + 48000 <= real.size(); at += 48000)
    {
        double e = 0, p = 0;
        for (size_t i = at; i < at + 48000; ++i) { const double d = copy[i] - real[i]; e += d * d; p += (double) real[i] * real[i]; }
        if (p > 1e-9) parts.push_back (e / p);
    }
    if (parts.empty()) return 1.0f;
    std::sort (parts.begin(), parts.end());
    return (float) parts[parts.size() / 2];
}

// x, y: the test signal and what the model made of it, at 48 kHz. progress (0 to 1) returns false to stop.
inline std::vector<float> learn (const Shape& s, const std::vector<float>& x, const std::vector<float>& yIn, const Lesson& l,
                                 std::vector<float> w = {}, const std::function<bool (float, double)>& progress = {})
{
    double pw = 0; for (float q : yIn) pw += (double) q * q;
    const float scale = (float) std::sqrt (pw / (double) yIn.size()) + 1e-9f;
    std::vector<float> y (yIn); for (auto& q : y) q /= scale;
    if (w.empty()) w = firstGuess (s, l.seed);
    else for (int i = s.outAt(); i < s.lastAt(); ++i) w[(size_t) i] /= scale;
    const size_t P = w.size();
    std::vector<double> m (P, 0), v (P, 0); std::vector<float> avg (w);
    std::vector<Tape> tapes ((size_t) l.threads); std::vector<std::vector<float>> g ((size_t) l.threads);
    std::vector<double> part ((size_t) l.threads);
    Rng rng; rng.s = l.seed * 77 + 5;
    double shown = 0;
    for (int step = 0; step < l.steps; ++step)
    {
        std::vector<size_t> at ((size_t) l.batch); for (auto& q : at) q = (size_t) (rng.next() * (float) ((x.size() - (size_t) (l.length + l.lead)) / 16)) * 16;
        auto work = [&] (int t)
        {
            g[(size_t) t].assign (P, 0.0f); part[(size_t) t] = 0;
            for (int b = t; b < l.batch; b += l.threads)
            {
                const float* Y = y.data() + at[(size_t) b]; double e = 0, last = 0;
                for (int i = l.lead; i < l.lead + l.length; ++i) { const double z = Y[i], h = z - 0.9 * last; last = z; e += z * z + Tape::kHighs * h * h; }
                const float weight = (float) (1.0 / (e + 0.003 * l.length) / l.batch);
                part[(size_t) t] += tapes[(size_t) t].run (s, w.data(), x.data() + at[(size_t) b], Y, l.length + l.lead, l.lead, weight, g[(size_t) t].data());
            }
        };
        std::vector<std::thread> th; for (int t = 1; t < l.threads; ++t) th.emplace_back (work, t);
        work (0); for (auto& t : th) t.join();
        double loss = 0, n2 = 0; for (double p : part) loss += p;
        for (size_t t = 1; t < g.size(); ++t) for (size_t i = 0; i < P; ++i) g[0][i] += g[t][i];
        for (float q : g[0]) n2 += (double) q * q;
        const double clip = std::isfinite (n2) ? std::min (1.0, 1.0 / (std::sqrt (n2) + 1e-12)) : 0.0;
        const double f = (double) step / l.steps, rate = l.rate * std::min (1.0, (step + 1) / 100.0) * (0.02 + 0.98 * 0.5 * (1 + std::cos (3.14159265 * f)));
        if (clip > 0) for (size_t i = 0; i < P; ++i)
        {
            const double q = g[0][i] * clip;
            m[i] = 0.9 * m[i] + 0.1 * q; v[i] = 0.999 * v[i] + 0.001 * q * q;
            const int tap = (int) i - s.lastAt();                      // the far end of the last filter moves in smaller steps
            const double pace = tap < 0 ? 1.0 : 0.4 / (1.0 + tap / 32.0);
            w[i] -= (float) (pace * rate * (m[i] / (1 - std::pow (0.9, step + 1))) / (std::sqrt (v[i] / (1 - std::pow (0.999, step + 1))) + 1e-8));
        }
        shown = step == 0 ? loss : 0.98 * shown + 0.02 * loss;
        if (progress && step % 4 == 0 && ! progress ((float) step / (float) l.steps, shown)) return {};
    }
    for (int i = s.outAt(); i < s.lastAt(); ++i) w[(size_t) i] *= scale;
    return w;
}

// A test signal like somebody playing: plucked notes and chords at every loudness, with some noise and sweeps. 48 kHz.
inline std::vector<float> testSignal (double seconds, uint32_t seed = 11)
{
    const int n = (int) (seconds * 48000); std::vector<float> out ((size_t) n, 0.0f); Rng g; g.s = seed;
    int at = 0;
    while (at < n)
    {
        const int len = (int) (48000 * (0.12 + 0.9 * g.next() * g.next())), end = std::min (n, at + len);
        const float level = std::pow (10.0f, -(g.next() * 40.0f + 1.0f) / 20.0f), kind = g.next();
        std::vector<float> part ((size_t) (end - at), 0.0f);
        if (kind < 0.8f)
        {
            const int notes = g.next() < 0.45f ? 1 : 2 + (int) (g.next() * 4.99f); float root = 40.0f + std::floor (g.next() * 30.0f);
            static const int steps[] = { 0, 7, 12, 16, 19, 24, 3, 5, 10, 15 };
            for (int k = 0; k < notes; ++k)
            {
                const float midi = root + (k == 0 ? 0.0f : (float) steps[g.next() < 0.7f ? std::min (k, 5) : (int) (g.next() * 9.99f)]) + g.both() * 0.1f;
                const float period = 48000.0f / (440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f));
                const int size = (int) period + 2; std::vector<float> d ((size_t) size, 0.0f);
                const float bright = 0.15f + 0.8f * g.next(), pick = 0.06f + 0.3f * g.next(), damp = g.next() < 0.2f ? 0.97f : 0.994f + 0.0055f * g.next();
                float lp = 0; std::vector<float> burst ((size_t) size); for (auto& q : burst) { lp += bright * (g.both() - lp); q = lp; }
                for (int i = 0; i < size; ++i) d[(size_t) i] = burst[(size_t) i] - burst[(size_t) ((i + (int) (pick * size)) % size)];
                const int late = (int) (g.next() * 0.012f * 48000.0f * (float) k); float f1 = 0, f2 = 0, tone = 0.25f + 0.7f * g.next(); int w = 0;
                for (int i = late; i < (int) part.size(); ++i)
                {
                    float rd = (float) w - period; while (rd < 0) rd += (float) size;
                    const int r0 = (int) rd; const float fr = rd - (float) r0, val = d[(size_t) r0] * (1 - fr) + d[(size_t) ((r0 + 1) % size)] * fr;
                    const float q = damp * (0.5f * val + 0.5f * f1); f1 = val; d[(size_t) w] = q; w = (w + 1) % size;
                    f2 += tone * (q - f2); part[(size_t) i] += f2;
                }
            }
        }
        else if (kind < 0.92f)
        {
            float lp = 0; const float c = 0.03f + 0.9f * g.next() * g.next();
            for (size_t i = 0; i < part.size(); ++i) { lp += c * (g.both() - lp); part[i] = lp * (float) std::exp (-(double) i / 9000.0); }
        }
        else
        {
            const double f0 = 40 * std::pow (200.0, g.next()), f1 = 40 * std::pow (200.0, g.next()); double ph = 0;
            for (size_t i = 0; i < part.size(); ++i) { ph += 6.283185307 * f0 * std::pow (f1 / f0, (double) i / (double) part.size()) / 48000; part[i] = (float) std::sin (ph); }
        }
        float peak = 1e-6f; for (float q : part) peak = std::max (peak, std::abs (q));
        const int fade = std::min (240, (int) part.size() / 3);
        for (int i = 0; i < (int) part.size(); ++i)
        {
            const float e = i < 24 ? (float) i / 24 : (int) part.size() - i < fade ? (float) ((int) part.size() - i) / (float) fade : 1.0f;
            out[(size_t) (at + i)] = part[(size_t) i] * level / peak * e;
        }
        at = end + (g.next() < 0.15f ? (int) (g.next() * 9600.0f) : 0);
    }
    return out;
}
}
