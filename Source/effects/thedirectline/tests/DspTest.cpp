// Measures both voices against the published figures they follow. No framework needed.
#include "DirectBox.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <random>

using namespace dl;
static int fails = 0;
#define CHECK(c, m) do { if (! (c)) { std::printf ("FAIL: %s (line %d)\n", m, __LINE__); ++fails; } } while (0)

static std::vector<double> run (const std::vector<double>& x, double fs, const Params& p)
{
    auto y = x; Engine e; e.prepare (fs, p); double* d[1] = { y.data() };
    for (size_t i = 0; i < y.size(); i += 256) { double* q[1] = { d[0] + i }; e.process (q, 1, (int) std::min<size_t> (256, y.size() - i), p); }
    return y;
}
static std::vector<double> sine (double f, double a, double fs, double seconds)
{
    std::vector<double> x ((size_t) (fs * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = a * std::sin (2 * pi * f * (double) i / fs);
    return x;
}
static std::complex<double> bin (const std::vector<double>& y, double f, double fs)      // the last second, windowed
{
    const size_t n = (size_t) fs, from = y.size() - n; std::complex<double> s;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = 2 * pi * (double) i / (double) n, w = 1 - 1.9382 * std::cos (t) + 1.2857 * std::cos (2 * t) - 0.3875 * std::cos (3 * t) + 0.0322 * std::cos (4 * t);
        s += w * y[from + i] * std::polar (1.0, -2 * pi * f * (double) i / fs);
    }
    return 2.0 * s / (double) n;
}
static double harmonic (const std::vector<double>& y, double f, double fs, int k) { return 100 * std::abs (bin (y, f * k, fs)) / std::abs (bin (y, f, fs)); }
static double thd (const std::vector<double>& y, double f, double fs)
{
    double s = 0; for (int k = 2; k < 10 && f * k < fs * 0.45; ++k) s += std::pow (harmonic (y, f, fs, k), 2); return std::sqrt (s);
}

int main()
{
    Params c; c.voice = clean; c.gainDb = 0; c.match = false; Params t = c; t.voice = tube;

    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Engine e; e.prepare (fs, c); std::printf ("%6.0f Hz: latency %d;", fs, e.getLatency());
        for (int v = 0; v < 2; ++v)
        {
            Params p = v ? c : t; std::printf (v ? "  clean" : "  tube");
            for (double f : { 20.0, 41.0, 1000.0, 10000.0, 16000.0, 20000.0 })
            {
                const double db = linToDb (std::abs (bin (run (sine (f, 0.05, fs, 3), fs, p), f, fs)) / 0.05); std::printf (" %.2f", db);
                CHECK (std::abs (db) < (f > 19000 ? 1.0 : 0.6), "flat within the published 1 dB, 20 Hz to 20 kHz");
            }
        }
        std::printf ("\n");
    }

    const double fs = 48000;
    const double c1 = thd (run (sine (1000, 0.5, fs, 2), fs, c), 1000, fs), c5 = thd (run (sine (1000, 2.5, fs, 2), fs, c), 1000, fs);
    std::printf ("clean: %.4f %% at 1 V p-p (published 0.018), %.2f %% at 5 V p-p (published 1)\n", c1, c5);
    CHECK (std::abs (c1 - 0.018) < 0.002 && std::abs (c5 - 1.0) < 0.1, "the clean box meets its data sheet");

    std::printf ("tube, second / third harmonic at 1 kHz with 0.3 V in:\n");
    double last = 0;
    for (double g : { 0.0, 8.0, 16.0, 22.0, 28.0 })
    {
        Params p = t; p.gainDb = g; const auto y = run (sine (1000, 0.3, fs, 2), fs, p); const double h = harmonic (y, 1000, fs, 2);
        std::printf ("   gain %2.0f: %.2f %% / %.3f %%, level %+.2f dB\n", g, h, harmonic (y, 1000, fs, 3), linToDb (std::abs (bin (y, 1000, fs)) / 0.3));
        CHECK (h > last, "more gain, more warmth"); last = h;
    }
    std::printf ("tube at gain 16 with 0.5 V: ");
    double low = 0, mid = 0;
    for (double f : { 41.0, 82.0, 200.0, 1000.0 })
    {
        Params p = t; p.gainDb = 16; const double h = harmonic (run (sine (f, 0.5, fs, 3), fs, p), f, fs, 3); std::printf (" %.0f Hz third %.2f %%;", f, h);
        if (f < 50) low = h;
        if (f > 900) mid = h;
    }
    std::printf ("\n"); CHECK (low > 3 * mid, "the transformer thickens the lows");

    // aliasing: what comes back below a loud high note
    for (int v = 0; v < 2; ++v)
    {
        Params p = v ? c : t; p.gainDb = v ? 0 : 16; const double f = 7001;
        const auto y = run (sine (f, v ? 2.5 : 1.5, 44100, 2), 44100, p); double worst = 0;
        for (int k = 4; k < 24; ++k) { double q = std::fmod (k * f, 44100.0); if (q > 22050) q = 44100 - q; if (q > 100 && q < 20000) worst = std::max (worst, std::abs (bin (y, q, 44100)) / std::abs (bin (y, f, 44100))); }
        std::printf ("%s aliasing under a loud 7 kHz: %.0f dB\n", v ? "clean" : "tube ", linToDb (worst)); CHECK (linToDb (worst) < -75, "aliasing is out of the way");
    }

    // Off is exact
    {
        std::mt19937 r (1); std::normal_distribution<double> n; std::vector<double> x (48000); double s = 0; for (auto& v : x) { s = 0.9 * s + 0.02 * n (r); v = s; }
        Params off = t; off.active = false; Engine e; e.prepare (fs, off); const int d = e.getLatency();
        const auto a = run (x, fs, off); double wrong = 0;
        for (size_t i = 100; i < x.size(); ++i) wrong = std::max (wrong, std::abs (a[i] - x[i - (size_t) d]));
        CHECK (wrong == 0, "Off is the input, only later");
    }
    // matched loudness, pad, polarity
    for (int v = 0; v < 2; ++v)
    {
        Params p; p.voice = v; p.gainDb = 12; p.pad = true; p.flip = true; const auto y = run (sine (1000, 0.1, fs, 2), fs, p);
        const auto g = bin (y, 1000, fs) / bin (run (sine (1000, 0.1, fs, 2), fs, [] { Params q; q.active = false; return q; }()), 1000, fs);
        CHECK (std::abs (linToDb (std::abs (g))) < 0.1 && g.real() < -0.9, "Match Loudness and Flip Polarity");
    }
    // switching while it plays leaves no click; silence stays silent; wild input stays finite
    {
        Params p = t; p.gainDb = 10; p.match = true; Engine e; e.prepare (fs, p); auto x = sine (110, 0.3, fs, 2), y = x; double jump = 0;
        for (size_t i = 0; i + 240 <= y.size(); i += 240) { if (i / 240 % 40 == 20) p.voice = 1 - p.voice; if (i / 240 % 90 == 45) p.active = ! p.active; double* q[1] = { y.data() + i }; e.process (q, 1, 240, p); }
        for (size_t i = 500; i < y.size(); ++i) jump = std::max (jump, std::abs (y[i] - 2 * y[i - 1] + y[i - 2]));
        std::printf ("sharpest corner while switching %.6f, in the note itself %.6f\n", jump, 0.3 * std::pow (2 * pi * 110 / fs, 2)); CHECK (jump < 0.00012, "no clicks");
        for (int v = 0; v < 2; ++v)
        {
            Params q; q.voice = v; q.gainDb = 28; for (double o : run (std::vector<double> (48000, 0.0), fs, q)) if (std::abs (o) > 1e-9) { CHECK (false, "silence stays silent"); break; }
            std::vector<double> w (48000); std::mt19937 r (2); std::uniform_real_distribution<double> u (-50, 50); for (auto& o : w) o = u (r); w[100] = NAN; w[200] = INFINITY;
            double top = 0; for (double o : run (w, fs, q)) { if (! std::isfinite (o)) { CHECK (false, "finite"); break; } top = std::max (top, std::abs (o)); } CHECK (top < 200, "bounded");
        }
    }
    for (int v = 0; v < 2; ++v)
    {
        Params p; p.voice = v; const auto x = sine (220, 0.3, fs, 10); const auto from = std::chrono::steady_clock::now(); run (x, fs, p);
        std::printf ("%s: %.2f %% of one core per channel\n", v ? "clean" : "tube", 10 * std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count());
    }
    std::printf (fails ? "%d FAILURES\n" : "All DSP tests passed\n", fails); return fails ? 1 : 0;
}
