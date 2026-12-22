#pragma once

// Second-order sections designed as analogue responses and fitted to the sample rate, so a band near or above Nyquist
// keeps its shape at 44.1 kHz without oversampling or latency. The same method and code as RaQ's bands.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

namespace preamble
{
constexpr double kPi = 3.14159265358979323846;
inline double dbToGain (double db) { return std::pow (10.0, db * 0.05); }
inline double gainToDb (double g)  { return g <= 1.0e-9 ? -180.0 : 20.0 * std::log10 (g); }

// an analogue section with s normalised to its own frequency:  (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0)
struct Proto { double n2, n1, n0, d2, d1, d0, hz; bool operator== (const Proto&) const = default; };

inline double protoMag2 (const Proto& p, double hz)
{
    const double w = hz / p.hz, w2 = w * w;
    const double nr = p.n0 - p.n2 * w2, ni = p.n1 * w, dr = p.d0 - p.d2 * w2, di = p.d1 * w;
    return (nr * nr + ni * ni) / (dr * dr + di * di);
}

struct Coef
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    bool active = false;
    double mag2 (double w) const
    {
        const std::complex<double> z = std::polar (1.0, -w);
        return std::norm ((b0 + z * (b1 + z * b2)) / (1.0 + z * (a1 + z * a2)));
    }
};

// Bands in the top two octaves, where three matched points are not enough: a least-squares fit of the whole magnitude
// (relative error, 16 frequencies up to Nyquist, reweighted a few times), kept only if it beats the starting one.
inline Coef refine (const Proto& p, double sr, const Coef& start)
{
    constexpr int kPts = 16;
    std::array<double, kPts> f0, f1, f2, h, ws, q;
    for (int i = 0; i < kPts; ++i)
    {
        const double wc = 2 * kPi * p.hz / sr, grid = kPi * (i + 1) / kPts;
        const double w = std::abs (wc - grid) <= 0.5 * kPi / kPts && wc < 0.97 * kPi ? wc : grid, s2 = std::sin (w * 0.5) * std::sin (w * 0.5);
        const auto k = (size_t) i;
        ws[k] = w; f0[k] = 1 - s2; f1[k] = s2; f2[k] = 4 * f0[k] * f1[k];
        h[k] = std::max (1e-6, protoMag2 (p, w / (2 * kPi) * sr));
    }
    auto error = [&] (const Coef& c)
    {
        double e = 0;
        for (size_t i = 0; i + 1 < kPts; ++i) e = std::max (e, std::abs (std::log (std::max (c.mag2 (ws[i]), 1e-12) / h[i])));
        return e;
    };
    Coef best = start; double bestErr = error (start);
    // |N|^2 = P0 f0 + P1 f1 + P2 f2 and |D|^2 likewise with Q; Q0 = 1 and P0 = |H(0)|^2 hold DC exactly
    const double P0 = protoMag2 (p, 0);
    for (size_t i = 0; i < kPts; ++i)                                      // the first weights: the analogue denominator
    {
        const double w = ws[i] / (2 * kPi) * sr / p.hz, re = p.d0 - p.d2 * w * w, im = p.d1 * w;
        q[i] = (re * re + im * im) / (p.d0 * p.d0);
    }
    for (int it = 0; it < 8; ++it)
    {
        double M[4][5] = {};
        for (size_t i = 0; i < kPts; ++i)
        {
            const double w = 1 / (h[i] * q[i]);
            const double row[5] = { f1[i] * w, f2[i] * w, -h[i] * f1[i] * w, -h[i] * f2[i] * w, (h[i] - P0) * f0[i] * w };
            for (int a = 0; a < 4; ++a) for (int b = 0; b < 5; ++b) M[a][b] += row[a] * row[b];
        }
        for (int a = 0; a < 4; ++a) M[a][a] *= 1 + 1e-12;
        for (int a = 0; a < 4; ++a)                                        // Gauss-Jordan with row pivots
        {
            int piv = a; for (int r = a + 1; r < 4; ++r) if (std::abs (M[r][a]) > std::abs (M[piv][a])) piv = r;
            if (std::abs (M[piv][a]) < 1e-14) return best;
            for (int b = 0; b < 5; ++b) std::swap (M[a][b], M[piv][b]);
            for (int r = 0; r < 4; ++r) if (r != a) { const double k = M[r][a] / M[a][a]; for (int b = a; b < 5; ++b) M[r][b] -= k * M[a][b]; }
        }
        const double P1 = M[0][4] / M[0][0], P2 = M[1][4] / M[1][1];
        const double Q1 = M[2][4] / M[2][2], Q2 = M[3][4] / M[3][3];
        for (size_t i = 0; i < kPts; ++i) q[i] = std::max (1e-3 * q[i], f0[i] + Q1 * f1[i] + Q2 * f2[i]);
        if (! (P1 > 0 && Q1 > 0)) continue;
        // back to coefficients (minimum phase, stable)
        const double wp = 0.5 * (std::sqrt (P0) + std::sqrt (P1)), wq = 0.5 * (1 + std::sqrt (Q1));
        if (wp * wp + P2 < 0 || wq * wq + Q2 < 0) continue;
        const double b0 = 0.5 * (wp + std::sqrt (wp * wp + P2)), a0 = 0.5 * (wq + std::sqrt (wq * wq + Q2));
        if (b0 < 1e-9 || a0 < 1e-9) continue;
        Coef c { b0 / a0, 0.5 * (std::sqrt (P0) - std::sqrt (P1)) / a0, -P2 / (4 * b0) / a0, 0.5 * (1 - std::sqrt (Q1)) / a0, -Q2 / (4 * a0) / a0, true };
        if (! (std::abs (c.a2) < 0.9999 && std::abs (c.a1) < 0.9999 * (1 + c.a2))) continue;
        if (const double e = error (c); e < bestErr) { bestErr = e; best = c; }
    }
    return best;
}

inline Coef fit (const Proto& p, double sr)
{
    Coef c; c.active = true;
    double w = 2.0 * kPi * p.hz / sr;
    const double w0 = w;
    // the poles, by impulse invariance (held just inside Nyquist when the band is above it)
    if (p.d2 == 0.0) { c.a1 = -std::exp (-w * p.d0 / p.d1); c.a2 = 0; }
    else
    {
        const double h = 0.5 * p.d1 / p.d2, disc = h * h - p.d0 / p.d2;
        if (disc >= 0)
        {
            const double r = std::sqrt (disc), z1 = std::exp (-w * (h - r)), z2 = std::exp (-w * (h + r));
            c.a1 = -(z1 + z2); c.a2 = z1 * z2;
        }
        else
        {
            const double im = std::sqrt (-disc);
            if (im * w > 0.93 * kPi) w = 0.93 * kPi / im;
            c.a1 = -2.0 * std::exp (-w * h) * std::cos (w * im); c.a2 = std::exp (-2.0 * w * h);
        }
    }
    // the zeros, so that the magnitude is right at DC, at Nyquist and at the band's own frequency
    const double sp = 1 + c.a1 + c.a2, sm = 1 - c.a1 + c.a2;
    const double A0 = sp * sp, A1 = sm * sm, A2 = -4.0 * c.a2;
    const double wr = w0 < 0.9 * kPi ? w0 : 0.6 * kPi, s2 = std::sin (wr * 0.5) * std::sin (wr * 0.5);
    const double f0 = 1 - s2, f1 = s2, f2 = 4 * f0 * f1;
    const double B0 = A0 * protoMag2 (p, 0), B1 = A1 * protoMag2 (p, sr * 0.5);
    const double target = protoMag2 (p, wr / (2 * kPi) * sr) * (A0 * f0 + A1 * f1 + A2 * f2);
    const double B2 = (target - B0 * f0 - B1 * f1) / f2;
    const double r0 = std::sqrt (B0), r1 = std::sqrt (B1), W = 0.5 * (r0 + r1);
    c.b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
    c.b1 = 0.5 * (r0 - r1);
    c.b2 = c.b0 > 1e-12 ? -B2 / (4 * c.b0) : 0;
    return w0 > 0.2 * kPi && p.n0 > 0 && (p.n1 > 0 || p.n2 == 0) && protoMag2 (p, p.hz) < 1000 ? refine (p, sr, c) : c;
}

// A cut is fitted as the boost it mirrors and turned upside down (the sections are minimum phase, so the inverse is
// stable): the sharp part of the curve is then always made by poles, where the fit is close.
inline Coef match (const Proto& p, double sr)
{
    const bool invertible = p.n0 > 0 && p.n1 > 0 && (p.n2 > 0) == (p.d2 > 0);
    if (! invertible || protoMag2 (p, p.hz) >= 1.0 || (protoMag2 (p, p.hz) < 1.0e-5 && p.hz < 0.02 * sr)) return fit (p, sr);
    const Coef c = fit ({ p.d2, p.d1, p.d0, p.n2, p.n1, p.n0, p.hz }, sr);
    return { 1 / c.b0, c.a1 / c.b0, c.a2 / c.b0, c.b1 / c.b0, c.b2 / c.b0, true };
}

inline Proto bell (double hz, double db, double q)      { const double A = std::pow (10.0, db / 40.0); return { 1, A / q, 1, 1, 1 / (A * q), 1, hz }; }
// the graphics' constant-Q bell: the same width at every setting, and a cut that mirrors the boost
inline Proto bellConstQ (double hz, double db, double q)
{
    const double g = dbToGain (std::abs (db));
    return db >= 0 ? Proto { 1, g / q, 1, 1, 1 / q, 1, hz } : Proto { 1, 1 / q, 1, 1, g / q, 1, hz };
}
inline Proto lowShelf (double hz, double db, double q)  { const double A = std::pow (10.0, db / 40.0), k = std::sqrt (A) / q; return { A, A * k, A * A, A, k, 1, hz }; }
inline Proto highShelf (double hz, double db, double q) { const double A = std::pow (10.0, db / 40.0), k = std::sqrt (A) / q; return { A * A, A * k, A, 1, k, A, hz }; }
// one-pole shelves, half the gain (dB) at hz
inline Proto lowShelf1 (double hz, double db)           { const double r = std::sqrt (dbToGain (db)); return { 0, 1, r, 0, 1, 1 / r, hz }; }
inline Proto highShelf1 (double hz, double db)          { const double r = std::sqrt (dbToGain (db)); return { 0, r, 1, 0, 1 / r, 1, hz }; }
inline Proto highPass (double hz, double q = 0.70710678){ return { 1, 0, 0, 1, 1 / q, 1, hz }; }
inline Proto lowPass (double hz, double q = 0.70710678) { return { 0, 0, 1, 1, 1 / q, 1, hz }; }
inline Proto notch (double hz, double q)                { return { 1, 0.0003 / q, 1, 1, 1 / q, 1, hz }; }   // 70 dB deep
inline double octavesToQ (double o)                     { return 1.0 / (2.0 * std::sinh (0.34657359 * o)); }
// one-pole cuts, 6 dB per octave
inline Proto highPass1 (double hz)                      { return { 0, 1, 0, 0, 1, 1, hz }; }
inline Proto lowPass1 (double hz)                       { return { 0, 0, 1, 0, 1, 1, hz }; }
}
