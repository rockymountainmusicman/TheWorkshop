#pragma once
// JUCE-free: spaces made with code instead of a long convolution.
//
//   Space     a reverb: input tone > pre-delay > diffusers > a 16-line feedback delay network whose lines lose level at a
//             different speed in every octave > early taps. One tank per channel, so the left and right of a stereo space stay
//             apart, just as they do in a stereo IR. It costs a small fraction of a convolver.
//   fit()     measures an impulse response (how loud each octave is, how long it rings, where the first echoes are) and
//             tunes a Space until it measures the same.
//   lightHead() the short IR for a "light" space: the real IR's first part, crossing over to the coded tail. The code's
//             own start is subtracted from it, so up to the crossover the sum is exactly the real IR.
//   roomIr()  the built-in rooms, written as recipes and turned into something fit() can measure.
//
// fit(), lightHead() and roomIr() allocate and take a while: message thread only. Space::process allocates nothing.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#if defined (__SSE2__) || defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#elif defined (__ARM_NEON) || defined (_M_ARM64)
 #include <arm_neon.h>
#endif

namespace coded
{
constexpr double pi = 3.14159265358979323846;
constexpr int numLines = 16, numBands = 10, numDiffusers = 3, maxTaps = 40;
using Bands = std::array<double, numBands>;
inline double bandHz (int b) { return 31.25 * (double) (1 << b); }      // 31 Hz to 16 kHz, an octave apart

struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
struct Shelf  { float b0 = 1, b1 = 0, a1 = 0; };                         // first order

inline double magnitudeDb (const Biquad& q, double w)
{
    const double c = std::cos (w), s = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
    const double nr = q.b0 + q.b1 * c + q.b2 * c2, ni = q.b1 * s + q.b2 * s2, dr = 1 + q.a1 * c + q.a2 * c2, di = q.a1 * s + q.a2 * s2;
    return 10.0 * std::log10 ((nr * nr + ni * ni + 1e-30) / (dr * dr + di * di + 1e-30));
}

// one band of the tone: shelves at the ends, bells between them (RBJ cookbook)
inline Biquad toneBand (int band, double db, double sr)
{
    const double f = std::min (bandHz (band), 0.42 * sr), w = 2 * pi * f / sr, A = std::pow (10.0, db / 40.0), c = std::cos (w);
    double b0, b1, b2, a0, a1, a2;
    if (band == 0 || band == numBands - 1)
    {
        const double al = std::sin (w) * 0.7071067811865476, r = 2 * std::sqrt (A) * al, m = band == 0 ? 1.0 : -1.0;
        b0 = A * ((A + 1) - m * (A - 1) * c + r);  b1 = 2 * A * m * ((A - 1) - m * (A + 1) * c);  b2 = A * ((A + 1) - m * (A - 1) * c - r);
        a0 = (A + 1) + m * (A - 1) * c + r;        a1 = -2 * m * ((A - 1) + m * (A + 1) * c);     a2 = (A + 1) + m * (A - 1) * c - r;
    }
    else
    {
        const double al = std::sin (w) / (2 * 1.2);
        b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A;
    }
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

// solves a x = y for a small system (Gauss, partial pivoting)
template <size_t N>
bool solve (std::array<std::array<double, N>, N> a, std::array<double, N> y, std::array<double, N>& x)
{
    for (size_t i = 0; i < N; ++i)
    {
        size_t p = i;
        for (size_t r = i + 1; r < N; ++r) if (std::abs (a[r][i]) > std::abs (a[p][i])) p = r;
        if (std::abs (a[p][i]) < 1e-12) return false;
        std::swap (a[i], a[p]); std::swap (y[i], y[p]);
        for (size_t r = i + 1; r < N; ++r)
        {
            const double m = a[r][i] / a[i][i];
            for (size_t c = i; c < N; ++c) a[r][c] -= m * a[i][c];
            y[r] -= m * y[i];
        }
    }
    for (size_t i = N; i-- > 0;)
    {
        double s = y[i];
        for (size_t c = i + 1; c < N; ++c) s -= a[i][c] * x[c];
        x[i] = s / a[i][i];
    }
    return true;
}

using Tone = std::array<Biquad, numBands>;

// a tone whose octave bands measure 'db'
inline Tone makeTone (const Bands& db, double sr)
{
    std::array<Bands, numBands> m {};
    for (int k = 0; k < numBands; ++k)
    {
        const auto q = toneBand (k, 6.0, sr);
        for (int b = 0; b < numBands; ++b) m[(size_t) b][(size_t) k] = magnitudeDb (q, 2 * pi * std::min (bandHz (b), 0.42 * sr) / sr) / 6.0;
    }
    Bands g {};
    if (! solve<numBands> (m, db, g)) g = db;
    Tone t;
    for (int k = 0; k < numBands; ++k) t[(size_t) k] = toneBand (k, std::min (std::max (g[(size_t) k], -36.0), 36.0), sr);
    return t;
}

// the same, with the part all octaves share as a plain gain, so the filters only make the differences
inline void setTone (const Bands& db, double sr, Tone& tone, float& gain)
{
    const double mid = (db[3] + db[4] + db[5] + db[6]) * 0.25;
    Bands rest = db;
    for (auto& v : rest) v -= mid;
    tone = makeTone (rest, sr);
    gain = (float) std::pow (10.0, mid / 20.0);
}

// everything one channel of a Space needs
struct Design
{
    double sr = 48000;
    float inGain = 0, earlyGain = 0;
    Tone tone {}, earlyTone {};
    int preDelay = 1;
    std::array<int, numDiffusers> diffuser {};
    std::array<int, numLines> delay {};
    std::array<std::array<Shelf, numLines>, 3> loss {};
    std::array<float, numLines> lossGain {};
    int numTaps = 0;
    std::array<int, maxTaps> tapAt {};
    std::array<float, maxTaps> tapGain {};
};

// four floats at a time: SSE2 (every 64-bit PC), NEON (Apple Silicon) or plain code
#if defined (__SSE2__) || defined (_M_X64) || defined (__x86_64__)
struct F4
{
    __m128 v;
    static F4 load (const float* p) { return { _mm_loadu_ps (p) }; }
    static F4 all (float x) { return { _mm_set1_ps (x) }; }
    void store (float* p) const { _mm_storeu_ps (p, v); }
    F4 operator+ (F4 o) const { return { _mm_add_ps (v, o.v) }; }
    F4 operator- (F4 o) const { return { _mm_sub_ps (v, o.v) }; }
    F4 operator* (F4 o) const { return { _mm_mul_ps (v, o.v) }; }
    static void transpose (F4& a, F4& b, F4& c, F4& d) { _MM_TRANSPOSE4_PS (a.v, b.v, c.v, d.v); }
};
#elif defined (__ARM_NEON) || defined (_M_ARM64)
struct F4
{
    float32x4_t v;
    static F4 load (const float* p) { return { vld1q_f32 (p) }; }
    static F4 all (float x) { return { vdupq_n_f32 (x) }; }
    void store (float* p) const { vst1q_f32 (p, v); }
    F4 operator+ (F4 o) const { return { vaddq_f32 (v, o.v) }; }
    F4 operator- (F4 o) const { return { vsubq_f32 (v, o.v) }; }
    F4 operator* (F4 o) const { return { vmulq_f32 (v, o.v) }; }
    static void transpose (F4& a, F4& b, F4& c, F4& d)
    {
        const auto x = vtrnq_f32 (a.v, b.v), y = vtrnq_f32 (c.v, d.v);
        a.v = vcombine_f32 (vget_low_f32 (x.val[0]), vget_low_f32 (y.val[0]));   b.v = vcombine_f32 (vget_low_f32 (x.val[1]), vget_low_f32 (y.val[1]));
        c.v = vcombine_f32 (vget_high_f32 (x.val[0]), vget_high_f32 (y.val[0])); d.v = vcombine_f32 (vget_high_f32 (x.val[1]), vget_high_f32 (y.val[1]));
    }
};
#else
struct F4
{
    float v[4];
    static F4 load (const float* p) { return { { p[0], p[1], p[2], p[3] } }; }
    static F4 all (float x) { return { { x, x, x, x } }; }
    void store (float* p) const { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
    F4 operator+ (F4 o) const { for (int i = 0; i < 4; ++i) o.v[i] = v[i] + o.v[i]; return o; }
    F4 operator- (F4 o) const { for (int i = 0; i < 4; ++i) o.v[i] = v[i] - o.v[i]; return o; }
    F4 operator* (F4 o) const { for (int i = 0; i < 4; ++i) o.v[i] = v[i] * o.v[i]; return o; }
    static void transpose (F4& a, F4& b, F4& c, F4& d)
    {
        F4* r[4] = { &a, &b, &c, &d };
        for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) std::swap (r[i]->v[j], r[j]->v[i]);
    }
};
#endif

// a ring buffer written and read a block at a time
struct Ring
{
    std::vector<float> b; int w = 0;
    void setSize (int n) { b.assign ((size_t) n, 0.0f); w = 0; }
    void clear() { std::fill (b.begin(), b.end(), 0.0f); w = 0; }
    int wrap (int p) const { const int n = (int) b.size(); return p < 0 ? p + n : p >= n ? p - n : p; }
    void write (const float* x, int n)
    {
        const int first = std::min (n, (int) b.size() - w);
        std::copy (x, x + first, b.begin() + w); std::copy (x + first, x + n, b.begin());
        w = wrap (w + n);
    }
    template <typename Fn> void read (int from, int n, Fn&& fn) const   // fn (samples, how many, offset)
    {
        from = wrap (from);
        const int first = std::min (n, (int) b.size() - from);
        fn (b.data() + from, first, 0);
        if (first < n) fn (b.data(), n - first, first);
    }
};

// one or two channels, each with its own design; the two never mix
class Space
{
public:
    static constexpr int block = 32;                                     // shorter than the shortest line

    void setup (const Design* designs, int channels)
    {
        chans = std::min (std::max (channels, 1), 2);
        std::array<std::array<Biquad, numBands>, 4> t {};
        gain = { 0, 0, 0, 0 };
        for (int c = 0; c < chans; ++c)
        {
            auto& s = ch[(size_t) c]; s.d = designs[c];
            const auto& d = s.d;
            t[(size_t) c] = d.tone; t[(size_t) c + 2] = d.earlyTone;
            gain[(size_t) c] = d.inGain; gain[(size_t) c + 2] = d.earlyGain;
            int mx = 0;
            for (int k = 0; k < d.numTaps; ++k) mx = std::max (mx, d.tapAt[(size_t) k]);
            s.pre.setSize (d.preDelay + 2 * block); s.early.setSize (mx + 2 * block);
            for (size_t i = 0; i < (size_t) numDiffusers; ++i) s.ap[i].assign ((size_t) std::max (1, d.diffuser[i]), 0.0f);
            for (size_t i = 0; i < (size_t) numLines; ++i) s.line[i].setSize (std::max (block, d.delay[i]));
            for (size_t k = 0; k < 3; ++k) for (size_t i = 0; i < (size_t) numLines; ++i)
            { s.b0[k][i] = d.loss[k][i].b0; s.b1[k][i] = d.loss[k][i].b1; s.a1[k][i] = d.loss[k][i].a1; }
        }
        for (size_t b = 0; b < (size_t) numBands; ++b) for (size_t l = 0; l < 4; ++l)
        {
            const auto& q = t[l][b];
            tone[b][0][l] = (float) q.b0; tone[b][1][l] = (float) q.b1; tone[b][2][l] = (float) q.b2; tone[b][3][l] = (float) q.a1; tone[b][4][l] = (float) q.a2;
        }
        reset();
    }

    void reset()
    {
        for (auto& s : ch)
        {
            s.pre.clear(); s.early.clear(); s.apPos = {}; s.z = {};
            for (auto& l : s.line) l.clear();
            for (auto& a : s.ap) std::fill (a.begin(), a.end(), 0.0f);
        }
        toneState = {};
    }

    // io: 'channels' pointers, replaced by the reverb
    void process (float* const* io, int n)
    {
        for (int at = 0; at < n; at += block)
        {
            const int len = std::min (block, n - at);
            alignas (16) float in[2][block], er[2][block];
            tones (io, at, len, in, er);
            for (int c = 0; c < chans; ++c) tank (ch[(size_t) c], in[c], er[c], io[c] + at, len);
        }
    }

private:
    struct Channel
    {
        Design d;
        Ring pre, early;
        std::array<std::vector<float>, numDiffusers> ap;
        std::array<int, numDiffusers> apPos {};
        std::array<Ring, numLines> line;
        std::array<std::array<float, numLines>, 3> b0 {}, b1 {}, a1 {}, z {};
    };

    // the tone of the tank and of the first echoes, both channels at once
    void tones (float* const* io, int at, int n, float (&in)[2][block], float (&er)[2][block])
    {
        constexpr float clear = 1.0e-20f;                                // keeps the filters away from denormals
        const float* l = io[0] + at; const float* r = io[chans > 1 ? 1 : 0] + at;
        std::array<std::array<F4, 5>, numBands> q; std::array<std::array<F4, 2>, numBands> m;
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            for (size_t j = 0; j < 5; ++j) q[b][j] = F4::load (tone[b][j].data());
            for (size_t j = 0; j < 2; ++j) m[b][j] = F4::load (toneState[b][j].data());
        }
        const F4 g = F4::load (gain.data());
        for (int k = 0; k < n; ++k)
        {
            const float v[4] = { l[k] + clear, r[k] + clear, l[k] + clear, r[k] + clear };
            F4 x = F4::load (v) * g;
            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                const F4 y = q[b][0] * x + m[b][0];
                m[b][0] = q[b][1] * x - q[b][3] * y + m[b][1];
                m[b][1] = q[b][2] * x - q[b][4] * y;
                x = y;
            }
            float o[4]; x.store (o);
            in[0][k] = o[0]; in[1][k] = o[1]; er[0][k] = o[2]; er[1][k] = o[3];
        }
        for (size_t b = 0; b < (size_t) numBands; ++b) for (size_t j = 0; j < 2; ++j) m[b][j].store (toneState[b][j].data());
    }

    static void tank (Channel& s, float* x, const float* er, float* out, int n)
    {
        const auto& d = s.d;
        std::fill (out, out + n, 0.0f);
        if (d.numTaps > 0)
        {
            const int at = s.early.w; s.early.write (er, n);
            for (int t = 0; t < d.numTaps; ++t)
            {
                const float g = d.tapGain[(size_t) t];
                s.early.read (at - d.tapAt[(size_t) t], n, [&] (const float* p, int m, int o) { float* y = out + o; for (int k = 0; k < m; ++k) y[k] += g * p[k]; });
            }
        }
        const int at = s.pre.w; s.pre.write (x, n);
        s.pre.read (at - d.preDelay, n, [&] (const float* p, int m, int o) { std::copy (p, p + m, x + o); });
        for (size_t i = 0; i < (size_t) numDiffusers; ++i)
        {
            auto& a = s.ap[i]; int p = s.apPos[i]; const int size = (int) a.size();
            for (int k = 0; k < n; ++k)
            {
                float& cell = a[(size_t) p];
                const float v = cell, u = x[k] + 0.62f * v;
                cell = u; x[k] = v - 0.62f * u;
                if (++p == size) p = 0;
            }
            s.apPos[i] = p;
        }

        // the lines, turned so that one row holds one moment of four neighbouring lines
        alignas (16) float m[4][block * 4], tmp[4][block];
        const int whole = (n + 3) & ~3;
        for (size_t g = 0; g < 4; ++g)
        {
            for (size_t i = 0; i < 4; ++i)
            {
                auto& ln = s.line[g * 4 + i];
                ln.read (ln.w, n, [&] (const float* p, int c, int o) { std::copy (p, p + c, tmp[i] + o); });
                for (int k = n; k < whole; ++k) tmp[i][k] = 0;
            }
            for (int k = 0; k < whole; k += 4) turn (tmp, m[g], k);
        }
        std::array<std::array<F4, 4>, 3> b0, b1, a1, z; std::array<F4, 4> lg, fin, fout;
        for (size_t j = 0; j < 3; ++j) for (size_t g = 0; g < 4; ++g)
        { b0[j][g] = F4::load (&s.b0[j][g * 4]); b1[j][g] = F4::load (&s.b1[j][g * 4]); a1[j][g] = F4::load (&s.a1[j][g * 4]); z[j][g] = F4::load (&s.z[j][g * 4]); }
        // in and out signs that are not rows of the mixing matrix, so no line is favoured
        static const float inSign[numLines]  = { -.25f, .25f, .25f, -.25f, .25f, -.25f, .25f, .25f, -.25f, .25f, -.25f, -.25f, -.25f, -.25f, .25f, .25f };
        static const float outSign[numLines] = { 1, 1, -1, 1, -1, -1, 1, -1, 1, -1, -1, -1, 1, 1, -1, 1 };
        for (size_t g = 0; g < 4; ++g) { lg[g] = F4::load (&d.lossGain[g * 4]); fin[g] = F4::load (&inSign[g * 4]); fout[g] = F4::load (&outSign[g * 4]); }
        const F4 quarter = F4::all (0.25f);

        for (int k = 0; k < n; ++k)
        {
            F4 v[4]; F4 sum = F4::all (0.0f);
            for (size_t g = 0; g < 4; ++g)
            {
                F4 y = F4::load (m[g] + 4 * k);
                for (size_t j = 0; j < 3; ++j)                           // what the lines lose: one shelf per range
                {
                    const F4 o = b0[j][g] * y + z[j][g];
                    z[j][g] = b1[j][g] * y - a1[j][g] * o;
                    y = o;
                }
                v[g] = y * lg[g];
                sum = sum + v[g] * fout[g];
            }
            float o[4]; sum.store (o);
            out[k] += o[0] + o[1] + o[2] + o[3];
            // every line feeds every other, with the energy unchanged (a 16 x 16 Hadamard matrix)
            mix (v); F4::transpose (v[0], v[1], v[2], v[3]); mix (v);
            const F4 xs = F4::all (x[k]);
            for (size_t g = 0; g < 4; ++g) (v[g] * quarter + xs * fin[g]).store (m[g] + 4 * k);
        }
        for (size_t j = 0; j < 3; ++j) for (size_t g = 0; g < 4; ++g) z[j][g].store (&s.z[j][g * 4]);

        for (size_t g = 0; g < 4; ++g)
        {
            for (int k = 0; k < whole; k += 4)
            {
                F4 a = F4::load (m[g] + 4 * k), b = F4::load (m[g] + 4 * k + 4), c = F4::load (m[g] + 4 * k + 8), e = F4::load (m[g] + 4 * k + 12);
                F4::transpose (a, b, c, e);
                a.store (tmp[0] + k); b.store (tmp[1] + k); c.store (tmp[2] + k); e.store (tmp[3] + k);
            }
            for (size_t i = 0; i < 4; ++i) s.line[g * 4 + i].write (tmp[i], n);
        }
    }

    static void turn (const float (&from)[4][block], float* to, int k)
    {
        F4 a = F4::load (from[0] + k), b = F4::load (from[1] + k), c = F4::load (from[2] + k), e = F4::load (from[3] + k);
        F4::transpose (a, b, c, e);
        a.store (to + 4 * k); b.store (to + 4 * k + 4); c.store (to + 4 * k + 8); e.store (to + 4 * k + 12);
    }
    static void mix (F4 (&v)[4])
    {
        const F4 a = v[0] + v[1], b = v[0] - v[1], c = v[2] + v[3], e = v[2] - v[3];
        v[0] = a + c; v[1] = b + e; v[2] = a - c; v[3] = b - e;
    }

    int chans = 1;
    std::array<Channel, 2> ch;
    std::array<float, 4> gain {};
    std::array<std::array<std::array<float, 4>, 5>, numBands> tone {};
    std::array<std::array<std::array<float, 4>, 2>, numBands> toneState {};
};

//==============================================================================
// Measuring. Everything is taken from the level of each octave in short steps.
constexpr double stepSeconds = 0.01;

struct Measured
{
    std::array<std::vector<double>, numBands> level;      // energy per step, per octave
    int bands = numBands;                                 // octaves below the top of this sample rate
};

inline Measured measure (const std::vector<float>& h, double sr)
{
    Measured m;
    const int step = std::max (1, (int) (stepSeconds * sr)), steps = (int) h.size() / step + 1;
    while (m.bands > 1 && bandHz (m.bands - 1) > 0.42 * sr) --m.bands;
    for (int b = 0; b < m.bands; ++b) m.level[(size_t) b].assign ((size_t) steps, 0.0);
    for (int b = 0; b < m.bands; b += 4)                                 // four octaves at a time, two band-pass filters in a row
    {
        float c0[4] {}, c1[4] {}, c2[4] {};
        for (int l = 0; l < 4 && b + l < m.bands; ++l)
        {
            const double w = 2 * pi * bandHz (b + l) / sr, al = std::sin (w) / (2 * 1.2), a0 = 1 + al;
            c0[l] = (float) (al / a0); c1[l] = (float) (2 * std::cos (w) / a0); c2[l] = (float) ((al - 1) / a0);
        }
        const F4 b0 = F4::load (c0), a1 = F4::load (c1), a2 = F4::load (c2);
        F4 p1 = F4::all (0), p2 = p1, q1 = p1, q2 = p1;
        size_t i = 0;
        for (int st = 0; st < steps; ++st)
        {
            F4 sum = F4::all (0);
            for (const size_t end = std::min (h.size(), i + (size_t) step); i < end; ++i)
            {
                const F4 x = F4::all (h[i] + 1.0e-18f);
                const F4 y = b0 * x + p1; p1 = a1 * y + p2; p2 = a2 * y - b0 * x;
                const F4 u = b0 * y + q1; q1 = a1 * u + q2; q2 = a2 * u - b0 * y;
                sum = sum + u * u;
            }
            float o[4]; sum.store (o);
            for (int l = 0; l < 4 && b + l < m.bands; ++l) m.level[(size_t) (b + l)][(size_t) st] = o[l];
        }
    }
    return m;
}

struct Decay { double t60 = 0, level = -200; bool ok = false; };        // level: dB per step at 'from', on the fitted line

// a straight line through the level in dB, from 'from' seconds until it reaches the noise floor or has fallen 45 dB
inline Decay decayOf (const std::vector<double>& e, double from, double until = 1e9)
{
    Decay d;
    const int n = (int) e.size(), a = std::min (n, (int) std::ceil (from / stepSeconds));
    if (n - a < 6) return d;
    double tail = 0; int tn = 0;                                         // the quietest part near the end is the floor
    for (int i = std::max (a, n - 1 - std::max (4, n / 12)); i < n - 1; ++i) { tail += e[(size_t) i]; ++tn; }
    const double floorDb = 10 * std::log10 (tail / std::max (1, tn) + 1e-30) + 8.0;
    // the level at the start: the mean of the first 40 ms
    double first = 0; for (int i = a; i < a + 4; ++i) first += e[(size_t) i];
    const double top = 10 * std::log10 (first / 4 + 1e-30), stop = std::max (top - 45.0, floorDb);
    double sx = 0, sy = 0, sxx = 0, sxy = 0; int c = 0;
    for (int i = a; i + 2 < n && i * stepSeconds < until; ++i)
    {
        const double sm = (e[(size_t) std::max (a, i - 2)] + e[(size_t) std::max (a, i - 1)] + e[(size_t) i] + e[(size_t) i + 1] + e[(size_t) i + 2]) / 5;
        const double y = 10 * std::log10 (sm + 1e-30), x = (i + 0.5) * stepSeconds - from;
        if (y < stop && i > a + 5) break;
        sx += x; sy += y; sxx += x * x; sxy += x * y; ++c;
    }
    const double den = c * sxx - sx * sx;
    if (c < 5 || den <= 0) return d;
    const double slope = (c * sxy - sx * sy) / den;
    d.level = (sy - slope * sx) / c;
    d.t60 = slope < -1.0 ? std::min (-60.0 / slope, 30.0) : 30.0;
    d.ok = top > floorDb - 4.0;
    return d;
}

inline uint32_t nextRandom (uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

// The three shelves per line that lose level at the speed 't60' asks for in every octave
inline void setLosses (Design& d, const Bands& t60)
{
    auto shelf = [&] (int kind, double fc, double db)                    // kind 0: low shelf, 1 and 2: high shelves
    {
        const double g = std::pow (10.0, db / 40.0), w = std::tan (pi * std::min (fc, 0.45 * d.sr) / d.sr);
        double n1, n0, m1, m0;                                           // (n1 s + n0) / (m1 s + m0), bilinear
        if (kind == 0) { n1 = 1; n0 = w * g; m1 = 1; m0 = w / g; } else { n1 = g; n0 = w; m1 = 1 / g; m0 = w; }
        const double a0 = m1 + m0;
        return Shelf { (float) ((n1 + n0) / a0), (float) ((n0 - n1) / a0), (float) ((m0 - m1) / a0) };
    };
    auto shape = [&] (int kind, double fc, double f)                     // dB at f for a 1 dB shelf
    {
        const auto s = shelf (kind, fc, -1.0);
        const double w = 2 * pi * std::min (f, 0.45 * d.sr) / d.sr, c = std::cos (w), n = std::sin (w);
        const double num = (s.b0 + s.b1 * c) * (s.b0 + s.b1 * c) + s.b1 * n * s.b1 * n, den = (1 + s.a1 * c) * (1 + s.a1 * c) + s.a1 * n * s.a1 * n;
        return -10 * std::log10 (num / den);
    };
    Bands want {};                                                       // dB per second
    for (size_t b = 0; b < (size_t) numBands; ++b) want[b] = -60.0 / std::min (std::max (t60[b], 0.03), 30.0);

    double best = 1e30; std::array<double, 4> gain {}; std::array<double, 3> corner { 200, 3000, 9000 };
    for (double f0 : { 60.0, 120.0, 250.0, 500.0, 1000.0 }) for (double f1 : { 1000.0, 2000.0, 3500.0, 5500.0 }) for (double f2 : { 7000.0, 11000.0, 16000.0 })
    {
        std::array<std::array<double, 4>, 4> m {}; std::array<double, 4> y {}, x {};
        std::array<std::array<double, 4>, numBands> basis {};
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            const double f = bandHz ((int) b), wt = 1.0 / (want[b] * want[b]);
            basis[b] = { 1.0, shape (0, f0, f), shape (1, f1, f), shape (2, f2, f) };
            for (size_t i = 0; i < 4; ++i) { y[i] += wt * basis[b][i] * want[b]; for (size_t j = 0; j < 4; ++j) m[i][j] += wt * basis[b][i] * basis[b][j]; }
        }
        for (size_t i = 0; i < 4; ++i) m[i][i] += 1e-6 * m[i][i] + 1e-12;
        if (! solve<4> (m, y, x)) continue;
        double err = 0;
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            double v = 0; for (size_t i = 0; i < 4; ++i) v += x[i] * basis[b][i];
            err += (v / want[b] - 1) * (v / want[b] - 1);
        }
        if (err < best) { best = err; gain = x; corner = { f0, f1, f2 }; }
    }
    // never let any frequency ring longer than 40 seconds, whatever the fit says
    double worst = -1e9;
    for (int i = 0; i <= 200; ++i)
    {
        const double f = i == 0 ? 0.01 : 10.0 * std::pow (0.449 * d.sr / 10.0, i / 200.0);
        worst = std::max (worst, gain[0] + gain[1] * shape (0, corner[0], f) + gain[2] * shape (1, corner[1], f) + gain[3] * shape (2, corner[2], f));
    }
    if (worst > -1.5) gain[0] -= worst + 1.5;

    for (size_t i = 0; i < (size_t) numLines; ++i)
    {
        const double sec = d.delay[i] / d.sr;
        double peak = 0;
        for (size_t s = 0; s < 3; ++s) d.loss[s][i] = shelf ((int) s, corner[s], gain[s + 1] * sec);
        d.lossGain[i] = (float) std::pow (10.0, gain[0] * sec / 20.0);
        // the three shelves together must stay below 1 for long lines too
        for (int k = 0; k <= 60; ++k)
        {
            const double w = pi * (k == 0 ? 0.0 : std::pow (10.0, -3.0 + 3.0 * k / 60.0)), c = std::cos (w), n = std::sin (w);
            double g2 = (double) d.lossGain[i] * d.lossGain[i];
            for (size_t s = 0; s < 3; ++s)
            {
                const auto& q = d.loss[s][i];
                g2 *= ((q.b0 + q.b1 * c) * (q.b0 + q.b1 * c) + q.b1 * n * q.b1 * n) / ((1 + q.a1 * c) * (1 + q.a1 * c) + q.a1 * n * q.a1 * n);
            }
            peak = std::max (peak, g2);
        }
        if (peak > 0.99999) d.lossGain[i] *= (float) std::sqrt (0.99999 / peak);
    }
}

struct Report
{
    double decayError = 0;      // mean difference in ring time, 125 Hz to 8 kHz (0.05 = 5 %)
    double toneError = 0;       // mean difference in octave level, dB
    double shapeError = 0;      // difference of the whole decay curve, dB
    double t60 = 0;             // ring time in the middle, seconds
    double longest = 0;         // ring time of the octave that rings longest
};

inline std::vector<float> render (const Design& d, size_t length)
{
    Space t; t.setup (&d, 1);
    std::vector<float> h (length, 0.0f);
    if (length > 0) h[0] = 1.0f;
    float* p = h.data();
    t.process (&p, (int) length);
    return h;
}

inline size_t onsetOf (const std::vector<float>& h)
{
    float peak = 0; for (float v : h) peak = std::max (peak, std::abs (v));
    for (size_t i = 0; i < h.size(); ++i) if (std::abs (h[i]) > 0.01f * peak) return i;
    return 0;
}

// Tunes one channel of a Space to the impulse response 'h' (at its own sample rate).
//   crossover: seconds from the start of h where the tank takes over from a real head, or 0 for a space that is all code.
//   side: 0 left, 1 right (each has its own set of lines, so the two are as unrelated as in a room)
inline Design fit (const std::vector<float>& h, double sr, double crossover, int side, Report* report = nullptr)
{
    Design d; d.sr = sr;
    const bool allCode = crossover <= 0;
    const double on = (double) onsetOf (h) / sr;
    const auto want = measure (h, sr);

    // ring time in the middle first: it sets how big the tank is
    double tm = 0; int tc = 0;
    for (int b = 4; b <= 6 && b < want.bands; ++b) { const auto k = decayOf (want.level[(size_t) b], on + 0.02); if (k.ok) { tm += k.t60; ++tc; } }
    tm = tc > 0 ? tm / tc : 0.5;
    const double scale = std::min (std::max (std::sqrt (tm / 1.6), 0.45), 1.15);
    // where the body of the sound begins: many halls have a gap after their first few echoes
    double body = on;
    if (allCode)
    {
        const size_t w = (size_t) (0.01 * sr); std::vector<double> e; double top = 0;
        for (size_t a = 0; a + w <= h.size() && a < (size_t) (0.5 * sr); a += w)
        { double v = 0; for (size_t i = a; i < a + w; ++i) v += (double) h[i] * h[i]; e.push_back (v); }
        for (size_t i = 0; i + 2 < e.size(); ++i) top = std::max (top, e[i] + e[i + 1] + e[i + 2]);
        for (size_t i = 0; i + 2 < e.size(); ++i)
            if (e[i] + e[i + 1] + e[i + 2] > 0.25 * top && e[i] > 0.04 * top && e[i + 1] > 0.04 * top) { body = std::max (on, (double) i * 0.01); break; }
        body = std::max (on, body - 0.012 * scale);
    }
    const double from = allCode ? body + std::min (0.08, 0.1 * tm + 0.02) : crossover;

    // the lines: spread evenly on a log scale with a little irregularity, all odd and different
    uint32_t rnd = (side & 1) == 0 ? 0x9E3779B9u : 0x7F4A7C15u;
    for (size_t i = 0; i < (size_t) numLines; ++i)
    {
        const double jitter = (double) (nextRandom (rnd) % 1000) / 1000.0 - 0.5;
        const double ms = 17.0 * std::pow (71.0 / 17.0, ((double) i + 0.45 * jitter + 0.25) / (double) numLines) * scale;
        d.delay[i] = std::max (32, (int) (ms * 0.001 * sr)) | 1;
        if (i > 0 && d.delay[i] <= d.delay[i - 1]) d.delay[i] = d.delay[i - 1] + 2;
    }
    const double apMs[2][numDiffusers] = { { 1.63, 3.91, 7.37 }, { 1.87, 4.33, 6.71 } };
    for (size_t i = 0; i < (size_t) numDiffusers; ++i) d.diffuser[i] = std::max (3, (int) (apMs[side & 1][i] * scale * 0.001 * sr)) | 1;
    d.preDelay = std::max (1, (int) (body * sr));

    Bands t60Want {}, levelWant {}, t60 {}, tone {};
    std::array<bool, numBands> good {};
    for (size_t b = 0; b < (size_t) want.bands; ++b)
    {
        const auto k = decayOf (want.level[b], from);
        good[b] = k.ok; t60Want[b] = std::max (k.t60, 0.04); levelWant[b] = k.level;
    }
    // octaves with nothing to measure take their neighbour's ring time
    for (size_t b = 0; b < (size_t) numBands; ++b) if (! good[b])
    {
        size_t from2 = 5; double dist = 99;
        for (size_t o = 0; o < (size_t) numBands; ++o) if (good[o] && std::abs ((double) o - (double) b) < dist) { dist = std::abs ((double) o - (double) b); from2 = o; }
        t60Want[b] = good[from2] ? t60Want[from2] : tm;
    }
    t60 = t60Want;
    const size_t length = (size_t) (std::min (from + 0.75 * std::max (tm, *std::max_element (t60Want.begin(), t60Want.end())) + 0.1, 5.0) * sr);

    std::vector<float> r;
    Bands t60Got {}, levelErr {};
    for (int pass = 0; pass < 5; ++pass)
    {
        setLosses (d, t60);
        setTone (tone, sr, d.tone, d.inGain);
        d.numTaps = 0;
        r = render (d, length);
        const auto got = measure (r, sr);
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            if (b >= (size_t) want.bands || ! good[b]) { levelErr[b] = 0; t60Got[b] = t60Want[b]; continue; }
            const auto k = decayOf (got.level[b], from);
            t60Got[b] = k.t60; levelErr[b] = levelWant[b] - k.level;
        }
        if (pass == 4) break;
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            if (b >= (size_t) want.bands || ! good[b]) { tone[b] = b > 0 ? tone[b - 1] : 0; continue; }
            tone[b] += levelErr[b] * (pass == 0 ? 1.0 : 0.8);
            t60[b] = std::min (std::max (t60[b] * std::pow (t60Want[b] / t60Got[b], 0.8), 0.04), 30.0);
        }
    }

    // all code: the first echoes. Take the real ones where the tank is still too quiet, with their own tone.
    Bands earlyDb {};
    if (allCode)
    {
        const int step = (int) (0.004 * sr), start = (int) (on * sr), end = std::min ((int) h.size(), (int) ((from + 0.01) * sr));
        std::vector<std::pair<int, float>> taps;
        for (int a = start; a + step <= end && (int) taps.size() < maxTaps; a += step)
        {
            double eh = 0, et = 0;
            for (int i = a; i < a + step; ++i) { eh += (double) h[(size_t) i] * h[(size_t) i]; if (i < (int) r.size()) et += (double) r[(size_t) i] * r[(size_t) i]; }
            const double missing = eh - et;
            if (missing < 0.1 * eh || eh < 1e-14) continue;
            // the two strongest peaks of this step, at least 0.4 ms apart
            int p1 = a; for (int i = a; i < a + step; ++i) if (std::abs (h[(size_t) i]) > std::abs (h[(size_t) p1])) p1 = i;
            int p2 = -1; const int gap = (int) (0.0004 * sr);
            for (int i = a; i < a + step; ++i) if (std::abs (i - p1) > gap && (p2 < 0 || std::abs (h[(size_t) i]) > std::abs (h[(size_t) p2]))) p2 = i;
            const double e1 = (double) h[(size_t) p1] * h[(size_t) p1], e2 = p2 < 0 ? 0 : (double) h[(size_t) p2] * h[(size_t) p2];
            const double g = std::sqrt (missing / (e1 + e2 + 1e-30));
            taps.push_back ({ p1, (float) (g * h[(size_t) p1]) });
            if (p2 >= 0 && e2 > 0.05 * e1 && (int) taps.size() < maxTaps) taps.push_back ({ p2, (float) (g * h[(size_t) p2]) });
        }
        // tone of the missing part, relative to a flat echo
        const size_t head = (size_t) std::min ((double) h.size(), (from + 0.02) * sr);
        std::vector<float> flat (head, 0.0f);
        for (auto& t : taps) if ((size_t) t.first < head) flat[(size_t) t.first] += t.second;
        if (! taps.empty())
        {
            const auto mh = measure (std::vector<float> (h.begin(), h.begin() + (std::ptrdiff_t) std::min (head, h.size())), sr);
            const auto mt = measure (std::vector<float> (r.begin(), r.begin() + (std::ptrdiff_t) std::min (head, r.size())), sr), mf = measure (flat, sr);
            Bands& et = earlyDb;
            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                if (b >= (size_t) want.bands) { et[b] = et[b - 1]; continue; }
                double sh = 0, st = 0, sf = 0;
                for (double v : mh.level[b]) sh += v;
                for (double v : mt.level[b]) st += v;
                for (double v : mf.level[b]) sf += v;
                et[b] = std::min (std::max (10 * std::log10 (std::max (sh - st, 0.03 * sh) / (sf + 1e-30) + 1e-30), -40.0), 12.0);
            }
            setTone (et, sr, d.earlyTone, d.earlyGain);
            d.numTaps = (int) taps.size();
            for (size_t i = 0; i < taps.size(); ++i) { d.tapAt[i] = taps[i].first; d.tapGain[i] = taps[i].second; }
        }
    }

    // the echoes and the tank overlap: set the loudness of every octave of the whole once more
    if (allCode)
        for (int pass = 0; pass < 3; ++pass)
        {
            const auto got = measure (render (d, h.size()), sr);
            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                double err = 0;
                if (b < (size_t) want.bands)
                {
                    double sh = 0, sg = 0;
                    for (double v : want.level[b]) sh += v;
                    for (double v : got.level[b]) sg += v;
                    if (sh > 1e-14) err = std::min (std::max (10 * std::log10 (sh / (sg + 1e-30)), -3.0), 3.0);
                }
                tone[b] += err; earlyDb[b] += err;
            }
            setTone (tone, sr, d.tone, d.inGain);
            if (d.numTaps > 0) setTone (earlyDb, sr, d.earlyTone, d.earlyGain);
        }

    if (report != nullptr)
    {
        Report q; int c = 0;
        for (size_t b = 2; b <= 8 && b < (size_t) want.bands; ++b) if (good[b])
        { q.decayError += std::abs (t60Got[b] / t60Want[b] - 1); q.toneError += std::abs (levelErr[b]); ++c; }
        if (c > 0) { q.decayError /= c; q.toneError /= c; }
        q.t60 = tm; q.longest = *std::max_element (t60Want.begin(), t60Want.end());
        // the whole curve, 20 ms at a time, down to -40 dB, from where the code takes over
        r = render (d, std::min (length, h.size()));
        const size_t w = (size_t) (0.02 * sr); double top = 0, sum = 0; int m = 0;
        for (size_t a = allCode ? (size_t) (on * sr) : (size_t) (crossover * sr); a + w <= r.size(); a += w)
        {
            double eh = 1e-20, er = 1e-20;
            for (size_t i = a; i < a + w; ++i) { eh += (double) h[i] * h[i]; er += (double) r[i] * r[i]; }
            top = std::max (top, eh);
            if (eh < top * 1e-4) break;
            const double e = 10 * std::log10 (er / eh); sum += e * e; ++m;
        }
        q.shapeError = m > 0 ? std::sqrt (sum / m) : 0;
        *report = q;
    }
    return d;
}

// The short IR of a light space. fadeSeconds long crossover, ending at 'crossover + fadeSeconds'.
inline std::vector<float> lightHead (const std::vector<float>& h, const Design& d, double sr, double crossover, double fadeSeconds)
{
    const size_t a = std::min ((size_t) (crossover * sr), h.size()), f = std::max<size_t> (1, (size_t) (fadeSeconds * sr)), n = std::min (a + f, h.size());
    const auto t = render (d, n);
    std::vector<float> y (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double x = i < a ? 0.0 : 0.5 * pi * (double) (i - a) / (double) f;
        y[i] = (float) (std::cos (x) * h[i] - (1.0 - std::sin (x)) * t[i]);
    }
    return y;
}

//==============================================================================
// The built-in rooms: how long each octave rings, how loud it is, and how the first echoes arrive.
struct Room
{
    const char* name;
    double preMs, buildMs;      // silence before the first echo, and how long the sound takes to fill the room
    int echoes; double echoMs, echoLevel;   // separate first echoes within echoMs, level against the tail
    Bands t60, level;           // 31 Hz ... 16 kHz: seconds, and dB
};

inline const std::array<Room, 8>& rooms()
{
    static const std::array<Room, 8> r { {
        { "Radio Studio",    1,  3, 14, 28, 1.6, { 0.60, 0.55, 0.50, 0.46, 0.43, 0.40, 0.37, 0.32, 0.26, 0.18 }, { -14, -8, -3, -1, 0, 0, -1, -3, -6, -11 } },
        { "Echo Chamber",    4,  8, 12, 40, 1.0, { 1.30, 1.60, 1.90, 2.00, 1.95, 1.80, 1.50, 1.10, 0.70, 0.40 }, { -24, -14, -6, -2, 0, 0, -1, -4, -9, -17 } },
        { "Steel Plate",     0,  2,  0,  0, 0.0, { 3.20, 3.60, 3.40, 3.00, 2.60, 2.30, 2.00, 1.60, 1.10, 0.70 }, { -26, -16, -8, -4, -2, 0, 1, 1, -1, -6 } },
        { "Dance Hall",      8, 14, 14, 60, 1.2, { 1.80, 1.70, 1.55, 1.45, 1.40, 1.30, 1.15, 0.90, 0.60, 0.35 }, { -12, -6, -2, 0, 0, 0, -2, -5, -9, -16 } },
        { "Ballroom",       14, 22, 14, 80, 0.9, { 2.80, 2.70, 2.50, 2.35, 2.25, 2.10, 1.80, 1.35, 0.85, 0.45 }, { -11, -5, -1, 0, 0, -1, -3, -6, -11, -19 } },
        { "Picture Palace", 22, 34, 16, 95, 0.8, { 3.60, 3.50, 3.30, 3.10, 2.90, 2.60, 2.10, 1.50, 0.90, 0.45 }, { -9, -3, 0, 0, 0, -2, -4, -8, -14, -23 } },
        { "Train Station",  30, 45, 14, 99, 0.7, { 3.90, 4.20, 4.50, 4.60, 4.40, 3.90, 3.00, 2.00, 1.10, 0.50 }, { -15, -8, -3, 0, 0, 0, -2, -6, -12, -21 } },
        { "Cathedral",      35, 70, 10, 99, 0.5, { 7.00, 7.20, 7.00, 6.60, 6.00, 5.00, 3.60, 2.20, 1.20, 0.55 }, { -9, -3, 0, 0, -1, -2, -5, -10, -17, -27 } },
    } };
    return r;
}

// size: 2 = twice as big (everything takes twice as long)
inline std::vector<float> roomIr (Room r, double sr, int side, double size = 1.0)
{
    r.preMs *= size; r.buildMs *= size; r.echoMs *= size;
    for (auto& t : r.t60) t *= size;
    double longest = 0; for (double t : r.t60) longest = std::max (longest, t);
    const size_t n = (size_t) ((r.preMs * 0.001 + std::min (0.9 * longest, 8.0)) * sr), pre = (size_t) (r.preMs * 0.001 * sr);
    std::vector<float> y (n, 0.0f);
    uint32_t rnd = side == 0 ? 0x1935u * 2654435761u : 0x1941u * 2654435761u;
    std::vector<float> noise (n - pre);
    for (auto& v : noise) v = (float) ((double) nextRandom (rnd) / 2147483648.0 - 1.0);
    const double build = std::max (1.0, r.buildMs * 0.001 * sr);
    for (int b = 0; b < numBands; ++b)
    {
        if (bandHz (b) > 0.42 * sr) break;
        const double w = 2 * pi * bandHz (b) / sr, al = std::sin (w) / (2 * 1.2), a0 = 1 + al;
        const double b0 = al / a0, a1 = -2 * std::cos (w) / a0, a2 = (1 - al) / a0;
        const double g = std::pow (10.0, r.level[(size_t) b] / 20.0) / std::sqrt (al), k = std::pow (10.0, -3.0 / (r.t60[(size_t) b] * sr));
        double p1 = 0, p2 = 0, env = g;
        for (size_t i = 0; i < noise.size(); ++i)
        {
            const double x = noise[i], v = b0 * x + p1; p1 = -a1 * v + p2; p2 = -b0 * x - a2 * v;
            y[pre + i] += (float) (v * env); env *= k;
        }
    }
    for (size_t i = pre; i < n && (double) (i - pre) < 8 * build; ++i) y[i] *= (float) (1.0 - 0.9 * std::exp (-(double) (i - pre) / build));
    double rms = 0; const size_t win = std::min (n - pre, (size_t) (0.1 * sr));
    for (size_t i = pre; i < pre + win; ++i) rms += (double) y[i] * y[i];
    rms = std::sqrt (rms / (double) win);
    for (int e = 0; e < r.echoes; ++e)                                   // echoes get closer together and softer
    {
        const double at = r.echoMs * std::pow ((e + 0.6 * (double) (nextRandom (rnd) % 1000) / 1000.0) / r.echoes, 0.8);
        const size_t i = pre + (size_t) (at * 0.001 * sr);
        const double g = r.echoLevel * rms * 9.0 * (1.0 - 0.75 * at / (r.echoMs + 1)) * ((nextRandom (rnd) & 4) ? 1 : -1);
        double lp = 0;                                                   // a wall softens the highs a little
        for (size_t k = 0; k < 24 && i + k < n; ++k) { const double x = k == 0 ? 1.0 : 0.0; lp += 0.55 * (x - lp); y[i + k] += (float) (g * lp); }
    }
    return y;
}
}
