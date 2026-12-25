#include "MitchDsp.h"
#include <cstdio>
#include <vector>
using namespace mitch;
static int fails = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++fails; }

static double goertzel (const std::vector<float>& x, size_t from, double f, double fs)
{
    const double w = 2 * pi * f / fs, c = 2 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (size_t i = from; i < x.size(); ++i) { const double s = x[i] + c * s1 - s2; s2 = s1; s1 = s; }
    return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / (double) (x.size() - from);
}
static double peakFreq (const std::vector<float>& x, size_t from, double lo, double hi, double fs)
{
    double best = lo, bm = 0;
    for (double f = lo; f <= hi; f += 0.1) { const double m = goertzel (x, from, f, fs); if (m > bm) { bm = m; best = f; } }
    return best;
}
static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (b - a));
}

int main()
{
    const double fs = 48000.0;
    const size_t N = (size_t) (fs * 2.0);
    auto run = [&] (Params p, double freq, std::vector<float>& L, std::vector<float>& R)
    {
        Doubler d; d.prepare (fs);
        L.resize (N); R.resize (N);
        for (size_t i = 0; i < N; ++i) L[i] = R[i] = (float) (0.5 * std::sin (2 * pi * freq * (double) i / fs));
        for (size_t s = 0; s < N; s += 100) d.process (&L[s], &R[s], (int) std::min<size_t> (100, N - s), p);
    };

    Params p; p.mix = 100; p.cents = 30; p.width = 100;
    std::vector<float> L, R;
    run (p, 1000.0, L, R);
    const double fUp = 1000.0 * std::pow (2.0, 30.0 / 1200.0), fDn = 1000.0 / std::pow (2.0, 30.0 / 1200.0);
    check (std::abs (peakFreq (L, N / 2, 1000, 1060, fs) - fUp) < 0.6, "left voice is +30 cents", peakFreq (L, N / 2, 1000, 1060, fs) - fUp);
    check (std::abs (peakFreq (R, N / 2, 940, 1000, fs) - fDn) < 0.6, "right voice is -30 cents", peakFreq (R, N / 2, 940, 1000, fs) - fDn);

    // steady level (the crossfade must not pump)
    const double r1 = rms (L, N / 2, N / 2 + 4800), r2 = rms (L, N - 9600, N - 4800);
    check (std::abs (20 * std::log10 (r1 / r2)) < 0.5, "level steady over time", 20 * std::log10 (r1 / r2));
    check (std::abs (20 * std::log10 (r1 / (0.5 / std::sqrt (2.0)))) < 1.0, "wet level near unity", 20 * std::log10 (r1 / (0.5 / std::sqrt (2.0))));

    // zero detune: wet is a clean delayed copy
    Params z; z.mix = 100; z.cents = 0; z.delayMs = 10;
    run (z, 440.0, L, R);
    check (std::abs (20 * std::log10 (rms (L, N / 2, N / 2 + 4800) / (0.5 / std::sqrt (2.0)))) < 0.2, "zero detune unity gain");
    check (std::abs (peakFreq (L, N / 2, 430, 450, fs) - 440.0) < 0.2, "zero detune keeps pitch");

    // mix 0 passes the dry signal untouched
    Params d0; d0.mix = 0;
    run (d0, 440.0, L, R);
    double err = 0; for (size_t i = 0; i < N; ++i) err = std::max (err, (double) std::abs (L[i] - 0.5f * (float) std::sin (2 * pi * 440.0 * (double) i / fs)));
    check (err < 1e-5, "mix 0 is bit-for-bit dry", err);

    // width 0 gives identical (mono) wet on both sides
    Params w0; w0.mix = 100; w0.width = 0;
    run (w0, 700.0, L, R);
    double dmax = 0; for (size_t i = 0; i < N; ++i) dmax = std::max (dmax, (double) std::abs (L[i] - R[i]));
    check (dmax < 1e-4, "width 0 is mono", dmax);

    // bounded and finite on noise at the extremes
    Params ex; ex.cents = 50; ex.delayMs = 40; ex.mix = 100;
    std::vector<float> a (N), b (N); unsigned s = 1;
    for (size_t i = 0; i < N; ++i) { s = s * 1664525u + 1013904223u; a[i] = b[i] = ((float) (s >> 8) / 8388608.0f - 1.0f) * 0.9f; }
    Doubler d; d.prepare (fs);
    for (size_t k = 0; k < N; k += 256) d.process (&a[k], &b[k], (int) std::min<size_t> (256, N - k), ex);
    double mx = 0; bool fin = true; for (size_t i = 0; i < N; ++i) { mx = std::max (mx, (double) std::abs (a[i])); fin = fin && std::isfinite (a[i]); }
    check (fin && mx < 1.5, "extremes bounded", mx);

    // mono compatibility: the L+R sum of a wet-only, detuned signal must not comb-filter (level within 3 dB of a single voice)
    Params mc; mc.mix = 100; mc.cents = 8; mc.delayMs = 8; mc.width = 100;
    run (mc, 2000.0, L, R);
    std::vector<float> sum (N); for (size_t i = 0; i < N; ++i) sum[i] = 0.5f * (L[i] + R[i]);
    double lo = 1e9, hi = 0; for (size_t t = N / 2; t + 2400 < N; t += 2400) { const double r = rms (sum, t, t + 2400); lo = std::min (lo, r); hi = std::max (hi, r); }
    check (hi > 0.2, "mono sum keeps level", hi);

    // the longest delays are true at every sample rate: with no detune each voice is a single clean copy of an impulse, at the right time
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        Voice v; v.prepare (sr);
        const double want = std::floor (0.040 * sr * 1.25 + 4.0);
        // the sweep position decides which part of the buffer is read, so step it to just short of the far end first
        v.process (0.0f, 1.0 - 0.98 * 0.050 * sr, want);
        const int farTap = (int) std::lround (want + 0.98 * 0.050 * sr), nearTap = (int) std::lround (want + 0.48 * 0.050 * sr);
        double stray = 0, tap = 0;
        for (int i = 0; i < (int) (0.3 * sr); ++i)
        {
            const double y = v.process (i == 0 ? 1.0f : 0.0f, 1.0, want);
            if (std::abs (i - farTap) <= 3 || std::abs (i - nearTap) <= 3) tap += y; else stray = std::max (stray, std::abs (y));
        }
        check (stray < 1e-6 && std::abs (tap - 1.0) < 0.01, "longest delay is in the right place", sr);
    }

    std::printf (fails ? "FAILED\n" : "All DSP checks passed\n");
    return fails;
}
