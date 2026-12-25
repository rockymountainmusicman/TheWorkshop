// Checks the amp circuits without a plugin host. Returns 1 if anything is wrong.
#include "../dsp/Inglewood.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>
using namespace inglewood;
using V = std::vector<double>;
static const char* names[] = { "Inglewood '57", "Torrance '59", "Lubbock '58" };
static int bad = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-72s %.4g\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double db (double r) { return 20.0 * std::log10 (std::max (r, 1.0e-12)); }
static V sine (double sr, double f, double a, double secs) { V x ((size_t) (sr * secs)); for (size_t i = 0; i < x.size(); ++i) x[i] = a * std::sin (2 * classicinglewoodamp::pi * f * (double) i / sr); return x; }
static V run (V x, const Params& p, double sr, size_t block = 256, V* right = nullptr)
{
    Engine e; e.prepare (sr, p); V y = x; for (size_t i = 0; i < x.size(); i += block) { double* c[2] = { x.data() + i, y.data() + i }; e.process (c, right ? 2 : 1, (int) std::min (block, x.size() - i), p); }
    if (right) *right = y;
    return x;
}
static double tone (const V& y, double f, double sr) { std::complex<double> s; double w = 0; const size_t n = (size_t) sr / 5, o = y.size() - n; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * classicinglewoodamp::pi * (double) i / (double) n); s += h * y[o + i] * std::polar (1.0, -2 * classicinglewoodamp::pi * f * (double) i / sr); w += h; } return 2 * std::abs (s) / w; }
static double quiet (const Params& p, double f, double sr = 48000) { return db (tone (run (sine (sr, f, 1.0e-5, 0.5), p, sr), f, sr) / 1.0e-5); }
static double rms (const V& y) { double s = 0; for (double v : y) s += v * v; return std::sqrt (s / (double) y.size()); }
static Params still (int m) { Params p; p.model = m; p.knobs.vibrato = false; return p; }

struct Swing { V cents, loud; double most = 0, rate = 0, pulse = 0; };         // how far the pitch goes, how often, and how much the level moves with it
static Swing swing (const V& y, double f, double sr)
{
    Swing s; std::complex<double> a, b, was; const double k = 1 - std::exp (-2 * classicinglewoodamp::pi * 60 / sr); const size_t hop = (size_t) sr / 200; double lo = 1e9, hi = -1e9, q = 1e9, l = 0, mean = 0;
    for (size_t i = 0; i < y.size(); ++i) { a += k * (y[i] * std::polar (1.0, -2 * classicinglewoodamp::pi * f * (double) i / sr) - a); b += k * (a - b); if (i % hop) continue; if (i > (size_t) sr / 2) { s.cents.push_back (1200 * std::log2 (1 + std::arg (b * std::conj (was)) / (2 * classicinglewoodamp::pi * f * (double) hop / sr))); s.loud.push_back (2 * std::abs (b)); } was = b; }
    for (size_t i = 0; i < s.cents.size(); ++i) { lo = std::min (lo, s.cents[i]); hi = std::max (hi, s.cents[i]); q = std::min (q, s.loud[i]); l = std::max (l, s.loud[i]); mean += s.cents[i] / (double) s.cents.size(); }
    int turns = 0; for (size_t i = 1; i < s.cents.size(); ++i) turns += (s.cents[i] > mean) != (s.cents[i - 1] > mean); s.most = 0.5 * (hi - lo); s.rate = turns * 100.0 / (double) s.cents.size(); s.pulse = db (l / q); return s;
}

int main()
{
    for (int m = 0; m < Models; ++m) { Channel c; c.prepare (192000, still (m)); double top = 0; for (int k = 0; k < 20000; ++k) top = std::max (top, std::abs (c.process (0))); check (top < 1.0e-3, "silence stays silent from the first sample", top); }
    {   // each knob does what its name says
        auto dif = [] (int m, double Knobs::* k, double f) { Params p = still (m); p.knobs.*k = 0.9; const double hi = quiet (p, f); p.knobs.*k = 0.1; return hi - quiet (p, f); };
        for (int m = 0; m < Models; ++m)
        {
            std::printf ("      %s:\n", names[m]); check (dif (m, &Knobs::treble, 5000) > 8, "Treble or Tone, 1 to 9, at 5 kHz, dB", dif (m, &Knobs::treble, 5000)); check (dif (m, &Knobs::volume, 400) > 12, "Volume, 1 to 9, dB", dif (m, &Knobs::volume, 400));
            if (m == Inglewood57) continue;
            check (dif (m, &Knobs::bass, 80) > 8, "Bass, 1 to 9, at 80 Hz, dB", dif (m, &Knobs::bass, 80)); Params p = still (m); const double a = quiet (p, 6000); p.knobs.mellow = true; check (quiet (p, 6000) - a < -2, "Mellow takes highs away, at 6 kHz, dB", quiet (p, 6000) - a);
        }
    }
    for (int m = 0; m < Models; ++m)
    {   // the vibrato: real pitch, at the speeds of the real thing, and nothing left of it when it is off
        std::printf ("      %s:\n", names[m]); Params p; p.model = m; const V x = sine (48000, 1000, 0.02, 3); auto at = [&] (double speed, double depth) { p.knobs.speed = speed; p.knobs.depth = depth; return swing (run (x, p, 48000), 1000, 48000); };
        const auto slow = at (0, 0.7), fast = at (1, 0.7), deep = at (0.5, 1), light = at (0.5, 0.2); check (slow.rate > 3 && slow.rate < 5.5, "slowest vibrato, swings a second", slow.rate); check (fast.rate > slow.rate + 1.5 && fast.rate < 9, "fastest vibrato, swings a second", fast.rate);
        check (deep.most > 20 && deep.most < 90, "deepest vibrato, cents either way", deep.most); check (light.most < 0.5 * deep.most, "Depth at 2, cents either way", light.most); check (deep.pulse < 6, "level change along with it, dB", deep.pulse);
        p.knobs.vibrato = false; const auto off = swing (run (x, p, 48000), 1000, 48000); check (off.most < 0.5, "vibrato off, cents left over", off.most);
        p = {}; p.model = m; double worst = 0; const double want = swing (run (x, p, 48000), 1000, 48000).most; for (double sr : { 44100.0, 96000.0, 192000.0 }) worst = std::max (worst, std::abs (swing (run (sine (sr, 1000, 0.02, 3), p, sr), 1000, sr).most / want - 1)); check (worst < 0.05, "same swing at every sample rate, part off", worst);
    }
    {   // the stereo amp's two sides lean opposite ways; with Stereo off, or on the other amps, both sides are the same
        Params p; const V x = sine (48000, 1000, 0.02, 3); V r; const V l = run (x, p, 48000, 256, &r); const auto a = swing (l, 1000, 48000), b = swing (r, 1000, 48000); double ab = 0, aa = 0, bb = 0; for (size_t i = 0; i < a.cents.size(); ++i) { ab += a.cents[i] * b.cents[i]; aa += a.cents[i] * a.cents[i]; bb += b.cents[i] * b.cents[i]; }
        check (ab / std::sqrt (aa * bb) < -0.8, "Stereo: right goes up while left goes down, likeness", ab / std::sqrt (aa * bb)); check (std::abs (a.most / b.most - 1) < 0.35, "Stereo: both sides swing about as far, part off", a.most / b.most - 1);
        p.knobs.stereo = false; const V l2 = run (x, p, 48000, 256, &r); double d = 0; for (size_t i = 0; i < r.size(); ++i) d = std::max (d, std::abs (l2[i] - r[i])); check (d < 1.0e-12, "Stereo off: both sides the same", d);
    }
    for (int m = 0; m < Models; ++m)
    {
        double worst = 0; for (double sr : { 44100.0, 96000.0, 192000.0 }) for (double f : { 100.0, 1000.0, 10000.0 }) worst = std::max (worst, std::abs (quiet (still (m), f, sr) - quiet (still (m), f))); check (worst < 0.35, "same tone at every sample rate, dB off", worst);
        Params p = still (m); p.knobs.volume = 0.8; const double sr = 48000, f = 1318.5; const V y = run (sine (sr, f, 0.3, 0.6), p, sr); double alias = 0;
        for (int k = 20; k < 160; ++k) { double g = std::fmod (k * f, sr); if (g > sr / 2) g = sr - g; if (g > 60 && g < 20000 && std::abs (g - f * std::round (g / f)) > 40) alias = std::max (alias, tone (y, g, sr)); }
        check (db (alias / tone (y, f, sr)) < -52, "aliasing on a loud top E, Volume at 8, dB", db (alias / tone (y, f, sr)));
    }
    {   // distortion grows with Volume, and Push distorts while Boost only gets louder
        auto dirt = [] (const Params& p) { const V y = run (sine (48000, 220, 0.2, 0.6), p, 48000); double s = 0; for (int k = 2; k < 16; ++k) s += std::pow (tone (y, 220.0 * k, 48000), 2); return 100 * std::sqrt (s) / tone (y, 220, 48000); };
        for (int m = 0; m < Models; ++m)
        {
            Params p = still (m); auto vol = [&p] (double v) { p.knobs.volume = v; }; vol (0.2); const double a = dirt (p); vol (1); const double b = dirt (p); vol (0.4); const double c = dirt (p); p.kick = KickBoost; const double d = dirt (p); p.kick = KickPush; const double e = dirt (p);
            std::printf ("      %s: distortion %.1f %% at 2, %.1f at 4, %.1f at 10; Boost %.1f, Push %.1f\n", names[m], a, c, b, d, e);
            check (b > (m == Torrance59 ? 1.5 : 2.0) * a, "Volume brings distortion", b); check (std::abs (d - c) < 0.05 && e > 1.5 * c, "Boost stays clean, Push breaks up", e);
        }
    }
    {   // a plucked chord at the starting knobs
        V g (48000 * 2); const double fs[] = { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }; for (int k = 0; k < 6; ++k) for (size_t i = (size_t) k * 2400; i < g.size(); ++i) { const double t = ((double) i - k * 2400.0) / 48000; for (int q = 1; q < 14; ++q) g[i] += 0.07 * std::sin (2 * classicinglewoodamp::pi * fs[k] * q * t) * std::sin (q * 0.6) / q * std::exp (-t * (1.5 + 0.5 * q)); }
        for (int m = 0; m < Models; ++m) { Params p; p.model = m; const double d = db (rms (run (g, p, 48000)) / rms (g)); std::printf ("      %s:\n", names[m]); check (std::abs (d) < 2, "a chord at the starting knobs against bypass, dB", d); }
    }
    {   const V x = sine (48000, 330, 0.4, 0.3); double d = 0; for (int m = 0; m < Models; ++m) { Params p; p.model = m; const V a = run (x, p, 48000, 1), b = run (x, p, 48000, 480); for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs (a[i] - b[i])); } check (d < 1e-12, "same sound at any block size", d); }
    for (double amp : { 0.0, 16.0 })
    {   // slam every control, in stereo: no blow-up, no thump on silence
        Engine e; Params q; e.prepare (48000, q); double top = 0; bool fin = true; unsigned seed = 7; auto die = [&seed] (int n) { seed = seed * 1103515245u + 12345u; return (int) (seed >> 16) % n; };
        for (int i = 0; i < 48000 * 4; ++i) { if (i % 3000 == 0) { q.model = die (Models); q.knobs = { die (2) * 1.0, die (2) * 1.0, die (2) * 1.0, die (2) * 1.0, die (2) * 1.0, die (2) > 0, die (2) > 0, die (2) > 0 }; if (amp > 0) q.kick = die (3); } double s = amp * std::sin (i * 0.05), t = s, *c[2] = { &s, &t }; e.process (c, 2, 1, q); for (double v : { s, t }) { top = std::max (top, std::abs (v)); fin = fin && std::isfinite (v); } }
        double most = 0; for (int m = 0; m < Models; ++m) most = std::max (most, 2 * Channel::rail[m] * Channel::level[m] * std::pow (10.0, q.kickDb / 20)); check (fin && top < (amp > 0 ? most : 0.12), amp > 0 ? "huge input with controls slamming: highest level" : "silence with controls slamming: highest thump", top);
    }
    for (int m = 0; m < Models; ++m) { Params p; p.model = m; p.knobs.volume = 0.8; V r; const V x = sine (48000, 220, 0.5, 2); const auto t = std::chrono::steady_clock::now(); run (x, p, 48000, 256, &r); const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); check (s < 1.6, "CPU for a stereo track, % of real time", s * 50); }
    std::printf (bad ? "%d checks failed\n" : "all checks passed\n", bad); return bad ? 1 : 0;
}
