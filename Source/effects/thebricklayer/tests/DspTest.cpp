// The wall's promises, measured with an independent, finer true-peak meter (32x, 256 taps per phase).
#include "WallLimiter.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>

static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); ++fails; } } while (0)
using Signal = std::vector<std::array<double, 2>>;

static double samplePeak (const Signal& s, size_t from = 0) { double p = 0; for (size_t i = from; i < s.size(); ++i) for (double v : s[i]) p = std::max (p, std::abs (v)); return p; }

static double truePeak (const Signal& s)
{
    const int over = 32, half = 128;
    static std::vector<std::vector<double>> h;
    if (h.empty())
        for (int p = 0; p < over; ++p)
        {
            std::vector<double> c;
            for (int k = -half + 1; k <= half; ++k)
            {
                const double t = k - (double) p / over, w = std::pow (std::cos (0.5 * wall::pi * t / (half + 1)), 2);
                c.push_back (std::abs (t) < 1e-12 ? 1.0 : std::sin (wall::pi * t) / (wall::pi * t) * w);
            }
            h.push_back (c);
        }
    const double near = samplePeak (s) * 0.6; double best = samplePeak (s);
    for (int c = 0; c < 2; ++c)
        for (int i = half; i + half < (int) s.size(); ++i)
        {
            // a top between samples has something fairly high beside it
            if (std::max (std::abs (s[(size_t) i][(size_t) c]), std::abs (s[(size_t) i + 1][(size_t) c])) < near) continue;
            for (int p = 1; p < over; ++p)
            {
                double y = 0; for (int k = 0; k < 2 * half; ++k) y += h[(size_t) p][(size_t) k] * s[(size_t) (i + k - half + 1)][(size_t) c];
                best = std::max (best, std::abs (y));
            }
        }
    return best;
}

static Signal make (double fs, double seconds, const std::function<std::array<double, 2> (int, double)>& f)
{ Signal s ((size_t) (fs * seconds)); for (size_t i = 0; i < s.size(); ++i) s[i] = f ((int) i, (double) i / fs); return s; }

static Signal run (const Signal& in, double fs, const wall::Params& p, double* maxGr = nullptr)
{
    wall::Limiter l; l.prepare (fs); l.setParams (p); Signal out = in; double gr = 0;
    for (auto& f : out) { l.processFrame (f.data(), 2); gr = std::max (gr, l.getReductionDb()); for (auto& v : f) v = (float) v; }
    if (maxGr) *maxGr = gr;
    return out;
}

// music as it comes off a converter: nothing above 20 kHz
static Signal below20k (const Signal& in, double fs)
{
    const int half = 200; const double fc = 20000.0 / fs; std::vector<double> h;
    for (int k = -half; k <= half; ++k) { const double w = std::pow (std::cos (0.5 * wall::pi * k / (half + 1)), 2); h.push_back ((k == 0 ? 2 * fc : std::sin (2 * wall::pi * fc * k) / (wall::pi * k)) * w); }
    Signal out (in.size());
    for (int i = half; i + half < (int) in.size(); ++i) for (int k = 0; k <= 2 * half; ++k) for (size_t c = 0; c < 2; ++c) out[(size_t) i][c] += h[(size_t) k] * in[(size_t) (i + k - half)][c];
    return out;
}

int main()
{
    using namespace wall;
    const double tau = 2 * pi;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::mt19937 rng (7); std::normal_distribution<double> nd; 
        std::vector<std::pair<const char*, Signal>> tests;
        // drums, bass and hiss, far too loud
        tests.push_back ({ "band", make (fs, 0.6, [&] (int, double t) { const double b = std::fmod (t, 0.15); const double d = 3.0 * std::exp (-b * 40) * std::sin (tau * (60 + 300 * std::exp (-b * 60)) * t) + 1.5 * std::exp (-b * 90) * nd (rng);
                                   return std::array<double, 2> { d + 0.6 * std::sin (tau * 55 * t), 0.7 * d + 0.5 * std::sin (tau * 82 * t + 1) }; }) });
        tests.push_back ({ "fs/4 at 45 degrees", make (fs, 0.2, [&] (int i, double) { const double v = 1.2 * std::sin (pi / 2 * i + pi / 4); return std::array<double, 2> { v, -v }; }) });
        // clipped guitar-like square with inter-sample overshoot
        tests.push_back ({ "clipped square", make (fs, 0.3, [&] (int, double t) { const double v = std::clamp (6 * std::sin (tau * 997 * t) + 2 * std::sin (tau * 3301 * t), -1.0, 1.0); return std::array<double, 2> { v, 0.8 * v }; }) });
        tests.push_back ({ "white noise", make (fs, 0.3, [&] (int, double) { return std::array<double, 2> { nd (rng), nd (rng) }; }) });
        tests.push_back ({ "single clicks", make (fs, 0.3, [&] (int i, double) { return std::array<double, 2> { i % 1501 == 700 ? 8.0 : 0.0, i % 1999 == 900 ? -5.0 : 0.0 }; }) });
        for (size_t k : { (size_t) 0, (size_t) 2, (size_t) 3 }) tests[k].second = below20k (tests[k].second, fs);
        tests.push_back ({ "harsh digital noise", make (fs, 0.3, [&] (int, double) { return std::array<double, 2> { nd (rng), nd (rng) }; }) });
        for (auto& t : tests)
            for (int ch = 0; ch < numCharacters; ++ch)
            {
                Params p; p.character = ch; p.inputDb = 6; p.releaseMs = ch == punch ? 10 : 120; p.link = ch != thick;
                double gr = 0; const auto out = run (t.second, fs, p, &gr);
                const double sp = linToDb (samplePeak (out)), tp = linToDb (truePeak (out));
                std::printf ("%6.0f %-20s %d  sample %+7.3f  true %+7.3f dB  (most reduction %4.1f)\n", fs, t.first, ch, sp, tp, gr);
                CHECK (sp <= -1.0 + 1e-6, "%s: a sample went over the ceiling", t.first);
                // noise right up to half the sample rate is no recording, and no meter agrees on it: allow half a dB there
                CHECK (tp <= -1.0 + (&t == &tests.back() ? 0.5 : 0.05), "%s: true peak went over the ceiling by %.3f dB", t.first, tp + 1.0);
            }
    }

    const double fs = 48000;
    const auto tone = [&] (double a, double hz, double sec) { return make (fs, sec, [=] (int, double t) { const double v = a * std::sin (tau * hz * t); return std::array<double, 2> { v, 0.5 * v }; }); };
    {   // below the ceiling: a pure delay, exactly as long as reported
        Limiter l; l.prepare (fs); const size_t lat = (size_t) l.getLatency();
        const auto in = tone (0.8, 440, 0.5), out = run (in, fs, {});
        double err = 0; for (size_t i = lat; i < in.size(); ++i) err = std::max (err, std::abs (out[i][0] - in[i - lat][0]));
        std::printf ("latency %d samples (%.2f ms), quiet signal changes by %.1f dB\n", (int) lat, 1000.0 * (double) lat / fs, linToDb (err));
        CHECK (err < 1e-6, "quiet music is left alone");
        Params off; off.active = false; off.inputDb = 12;
        const auto hot = tone (3, 440, 0.2), by = run (hot, fs, off);
        err = 0; for (size_t i = lat; i < hot.size(); ++i) err = std::max (err, std::abs (by[i][1] - hot[i - lat][1]));
        CHECK (err < 1e-6, "off is a pure delay with the same latency");
    }
    {   // distortion of a steady bass note, limited by 6 dB
        for (int ch = 0; ch < numCharacters; ++ch)
        {
            Params p; p.character = ch; p.ceilingDb = 0; p.inputDb = 6;
            const auto out = run (tone (1.0, 50, 3), fs, p); double s = 0, c = 0, e = 0; const int a = 96000, n = 48000;
            for (int i = 0; i < n; ++i) { const double w = tau * 50 * i / fs; s += out[(size_t) (a + i)][0] * std::sin (w); c += out[(size_t) (a + i)][0] * std::cos (w); }
            s *= 2.0 / n; c *= 2.0 / n;
            for (int i = 0; i < n; ++i) { const double w = tau * 50 * i / fs; const double d = out[(size_t) (a + i)][0] - s * std::sin (w) - c * std::cos (w); e += d * d; }
            const double thd = 100 * std::sqrt (2 * e / n) / std::hypot (s, c);
            std::printf ("50 Hz, 6 dB limited, character %d: %.2f%% distortion, level %+.2f dB\n", ch, thd, linToDb (std::hypot (s, c)));
            CHECK (thd < (ch == punch ? 5.0 : 2.0), "bass stays clean (%d)", ch);
        }
    }
    {   // knobs and switches moved while limiting hard: never over the highest ceiling set, never a click
        Limiter l; l.prepare (fs); Params p; p.ceilingDb = -3; l.setParams (p); double worst = 0, jump = 0, last = 0;
        for (int i = 0; i < 48000 * 6; ++i)
        {
            if (i % 4800 == 0) { const int k = i / 4800; p.character = k % 3; p.inputDb = (k * 7) % 20; p.ceilingDb = -3 - (k % 4); p.link = k % 5 < 3; p.match = k % 6 == 1; p.truePeak = k % 7 != 2; l.setParams (p); }
            double f[2] = { std::sin (tau * 220 * i / fs), 0.4 * std::sin (tau * 220 * i / fs) }; l.processFrame (f, 2);
            worst = std::max (worst, std::abs (f[0])); jump = std::max (jump, std::abs (f[0] - last)); last = f[0];
        }
        std::printf ("while turning everything: highest %.3f dB, biggest step %.4f\n", linToDb (worst), jump);
        CHECK (worst <= dbToLin (-3) + 1e-9, "ceiling holds while the knobs move");
        CHECK (jump < 0.045, "no clicks when switching");
    }
    {   // hear the rest + result = the louder input; match undoes the input gain
        Params p; p.inputDb = 8; const auto in = tone (0.5, 330, 0.5), a = run (in, fs, p); p.hearRest = true; const auto b = run (in, fs, p);
        Limiter l; l.prepare (fs); const size_t lat = (size_t) l.getLatency(); double err = 0;
        for (size_t i = lat; i < in.size(); ++i) err = std::max (err, std::abs (a[i][0] + b[i][0] - in[i - lat][0] * dbToLin (8)));
        CHECK (err < 1e-5, "the rest is exactly what was taken off (%g)", err);
        p.hearRest = false; p.match = true; const auto m = run (tone (0.1, 330, 0.5), fs, p);
        CHECK (std::abs (samplePeak (m, 4800) - 0.1) < 1e-4, "match brings it back to the level it came in");
    }
    {   // broken input must not stick
        Limiter l; l.prepare (fs); l.setParams ({}); double f[2]; bool ok = true;
        for (int i = 0; i < 20000; ++i) { f[0] = i == 100 ? NAN : i == 200 ? INFINITY : i == 300 ? 1e30 : 0.2; f[1] = 0.2; l.processFrame (f, 2); ok = ok && std::isfinite (f[0]) && std::abs (f[0]) <= dbToLin (-1); }
        CHECK (ok, "NaN and infinity are stopped");
    }
    {   // the foreman's advice
        auto ask = [&] (double gr) { Foreman f; f.prepare (fs); for (int i = 0; i < 48000 * 8; ++i) f.process (gr, 0.5); return std::make_pair (f.state(), f.comeDownDb()); };
        CHECK (ask (0).first == Foreman::easy, "easy"); CHECK (ask (3).first == Foreman::working, "working");
        CHECK (ask (10).first == Foreman::hot && ask (10).second == 7, "10 dB of limiting: come down 7");
    }
    {   // how long ten seconds of loud stereo take
        Limiter l; l.prepare (fs); Params p; p.inputDb = 6; l.setParams (p); const auto in = make (fs, 10, [&] (int, double t) { const double v = std::exp (-std::fmod (t, 0.5) * 6) * std::sin (tau * 110 * t) + 0.2 * std::sin (tau * 3000 * t); return std::array<double, 2> { v, 0.8 * v }; });
        const auto start = std::chrono::steady_clock::now(); double top = 0;
        for (auto f : in) { l.setOutputFloor (top); l.processFrame (f.data(), 2); top = std::max (top, l.getOutputTruePeak()); }
        std::printf ("processor load: %.2f%% of one core (highest out %.2f dB)\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() * 10.0, linToDb (top));
    }
    std::printf (fails ? "%d FAILURES\n" : "All tests passed\n", fails);
    return fails ? 1 : 0;
}
