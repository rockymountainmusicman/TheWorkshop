// Checks the amp circuits without a plugin host. Returns 1 if anything is wrong.
#include "../dsp/GoldenBeast.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <vector>
using namespace goldenbeast;
using V = std::vector<double>;
static const char* names[] = { "Hanwell '64", "Bletchley '68", "Milton Keynes '82" };
static int bad = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-72s %.4g\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double db (double r) { return 20.0 * std::log10 (std::max (r, 1.0e-12)); }
static V sine (double sr, double f, double a, double secs) { V x ((size_t) (sr * secs)); for (size_t i = 0; i < x.size(); ++i) x[i] = a * std::sin (2 * goldenbeastamp::pi * f * (double) i / sr); return x; }
static V run (V x, const Params& p, double sr, size_t block = 256) { Engine e; e.prepare (sr, p); for (size_t i = 0; i < x.size(); i += block) { double* c[1] = { x.data() + i }; e.process (c, 1, (int) std::min (block, x.size() - i), p); } return x; }
static double tone (const V& y, double f, double sr) { std::complex<double> s; double w = 0; const size_t n = (size_t) sr / 5, o = y.size() - n; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * goldenbeastamp::pi * (double) i / (double) n); s += h * y[o + i] * std::polar (1.0, -2 * goldenbeastamp::pi * f * (double) i / sr); w += h; } return 2 * std::abs (s) / w; }
static double quiet (const Params& p, double f, double sr = 48000) { return db (tone (run (sine (sr, f, 1.0e-5, 0.5), p, sr), f, sr) / 1.0e-5); }
static double rms (const V& y) { double s = 0; for (double v : y) s += v * v; return std::sqrt (s / (double) y.size()); }

// The tone circuit by itself, solved with complex numbers instead of our time steps: an independent answer to compare with.
using Cx = std::complex<double>;
struct Ac { std::vector<std::vector<Cx>> m; explicit Ac (int n) : m ((size_t) n, std::vector<Cx> ((size_t) n + 1)) {} void y (int a, int b, Cx v) { if (a) m[(size_t) a - 1][(size_t) a - 1] += v; if (b) m[(size_t) b - 1][(size_t) b - 1] += v; if (a && b) { m[(size_t) a - 1][(size_t) b - 1] -= v; m[(size_t) b - 1][(size_t) a - 1] -= v; } }
    Cx solve (int out) { const size_t n = m.size(); for (size_t i = 0; i < n; ++i) { size_t p = i; for (size_t r = i; r < n; ++r) if (std::abs (m[r][i]) > std::abs (m[p][i])) p = r; std::swap (m[i], m[p]); for (size_t r = 0; r < n; ++r) if (r != i) { const Cx f = m[r][i] / m[i][i]; for (size_t j = i; j <= n; ++j) m[r][j] -= f * m[i][j]; } } return m[(size_t) out - 1][n] / m[(size_t) out - 1][(size_t) out - 1]; } };
static double stackDb (double f, double t, double m, double b)            // the '68 tone circuit from a 1k source into 1M
{
    const Cx s (0, 2 * goldenbeastamp::pi * f); auto G = [] (double r) { return Cx (1.0 / r); }; Ac a (8); using goldenbeastamp::audioTaper;   // 1 follower 2 hot 3 out 4 slope 5 low 6 top 7 wiper
    a.y (1, 0, G (1.0e3)); a.m[0][8] = 1.0 / 1.0e3; a.y (1, 2, s * 500.0e-12); a.y (1, 4, G (33.0e3)); a.y (4, 5, s * 0.022e-6); a.y (4, 7, s * 0.022e-6);
    a.y (2, 3, G (250.0e3 * (1 - t) + 20)); a.y (3, 5, G (250.0e3 * t + 20)); a.y (5, 6, G (1.0e6 * audioTaper (b) + 20)); a.y (6, 7, G (25.0e3 * (1 - m) + 20)); a.y (7, 0, G (25.0e3 * m + 20)); a.y (3, 0, G (1.0e6)); a.y (8, 0, G (1));
    return db (std::abs (a.solve (3)));
}

int main()
{
    {   // idle voltages against the chart printed on the 1964 drawing; the later drawings print none
        Params p; p.model = Lead64; Channel c; c.prepare (192000, p); const auto i = c.idle();
        struct { const char* what; double is, chart; } rows[] = { { "input plate, chart 220 V", i.brightPlate, 220 }, { "input cathode, chart 1.6 V", i.brightCathode, 1.6 }, { "drive plate, chart 190 V", i.drivePlate, 190 }, { "drive cathode, chart 1.1 V", i.driveCathode, 1.1 },
            { "cathode follower, chart 190 V", i.follower, 190 }, { "phase inverter plate, chart 250 V", i.inverterA, 250 }, { "its other plate, chart 250 V", i.inverterB, 250 }, { "its cathodes, chart 40 V", i.tail, 40 } };
        for (auto& r : rows) check (std::abs (r.is / r.chart - 1) < 0.2, r.what, r.is);
    }
    for (int m = 0; m < Models; ++m) { Params p; p.model = m; Channel c; c.prepare (192000, p); double top = 0; for (int k = 0; k < 20000; ++k) top = std::max (top, std::abs (c.process (0))); check (top < 1.0e-4, "silence stays silent from the first sample", top); }
    {   // the tone circuit in the engine's solver against the complex-number answer
        double worst = 0;
        for (double t : { 0.0, 0.5, 1.0 }) for (double m : { 0.0, 0.5, 1.0 }) for (double b : { 0.0, 0.5, 1.0 }) for (double f : { 60.0, 400.0, 2000.0, 8000.0 })
        {
            goldenbeastamp::Net n; n.clear(); const int src = n.node(); n.R (src, 0, 1.0e3); Knobs k; k.treble = t; k.middle = m; k.bass = b; const int o = stack (n, src, k, spec (Lead68).tone); n.R (o, 0, 1.0e6); n.drive = src; n.out = n.tap = n.tapB = o; const double sr = 192000; n.solve (1 / sr); n.startSettling(); V y (38400);
            for (size_t i = 0; i < y.size(); ++i) { const double in = std::sin (2 * goldenbeastamp::pi * f * (double) i / sr) / 1.0e3; n.listen(); y[i] = n.openOut (in); n.finish (in, 0); }
            worst = std::max (worst, std::abs (db (tone (y, f, sr)) - stackDb (f, t, m, b)));
        }
        check (worst < 0.1, "tone circuit against circuit theory, worst of 108 points, dB", worst);
    }
    {   // each knob does what its name says
        auto dif = [] (int m, int plug, double Knobs::* k, double f) { Params p; p.model = m; p.plug = plug; p.knobs.*k = 0.9; const double hi = quiet (p, f); p.knobs.*k = 0.1; return hi - quiet (p, f); };
        for (int m = 0; m < Models; ++m)
        {
            std::printf ("      %s:\n", names[m]); check (dif (m, 0, &Knobs::treble, 5000) > 5, "Treble, 1 to 9, at 5 kHz, dB", dif (m, 0, &Knobs::treble, 5000)); check (dif (m, 0, &Knobs::middle, 600) > 4, "Middle, 1 to 9, at 600 Hz, dB", dif (m, 0, &Knobs::middle, 600));
            check (dif (m, 0, &Knobs::bass, 60) > 6, "Bass, 1 to 9, at 60 Hz, dB", dif (m, 0, &Knobs::bass, 60));
        }
        for (int m : { Lead64, Lead68 }) { check (dif (m, PlugBright, &Knobs::bright, 400) > 10, "Bright Volume works the Bright channel, dB", dif (m, PlugBright, &Knobs::bright, 400)); check (dif (m, PlugNormal, &Knobs::normal, 400) > 25, "Normal Volume works the Normal channel, dB", dif (m, PlugNormal, &Knobs::normal, 400)); }
        check (dif (Master82, 0, &Knobs::gain, 400) > 10, "Gain, dB", dif (Master82, 0, &Knobs::gain, 400)); check (dif (Master82, 0, &Knobs::master, 400) > 25, "Master, dB", dif (Master82, 0, &Knobs::master, 400));
        Params p; const double a = quiet (p, 5000) - quiet (p, 200); p.plug = PlugNormal; const double b = quiet (p, 5000) - quiet (p, 200); check (a - b > 20, "the '68 Bright channel is brighter than Normal, dB", a - b);
        p = {}; p.model = Master82; const double h = quiet (p, 1000); p.lowJack = true; const double l = quiet (p, 1000); check (h - l > 20, "the '82 low jack skips a tube, dB", h - l);
    }
    for (int m = 0; m < Models; ++m)
    {
        double worst = 0; for (double sr : { 44100.0, 96000.0, 192000.0 }) for (double f : { 100.0, 1000.0, 10000.0 }) { Params p; p.model = m; worst = std::max (worst, std::abs (quiet (p, f, sr) - quiet (p, f))); }
        check (worst < 0.35, "same tone at every sample rate, dB off", worst);
    }
    for (int m = 0; m < Models; ++m)
    {   // everything that is not a harmonic of the guitar's highest note, played hard, is aliasing
        Params p; p.model = m; p.knobs.bright = p.knobs.gain = 0.8; const double sr = 48000, f = 1318.5; const V y = run (sine (sr, f, 0.3, 0.6), p, sr); double alias = 0;
        for (int k = 20; k < 160; ++k) { double g = std::fmod (k * f, sr); if (g > sr / 2) g = sr - g; if (g > 60 && g < 20000 && std::abs (g - f * std::round (g / f)) > 40) alias = std::max (alias, tone (y, g, sr)); }
        check (db (alias / tone (y, f, sr)) < -52, "aliasing on a loud top E, Volume at 8, dB", db (alias / tone (y, f, sr)));
    }
    {   // distortion grows with Volume, and Push distorts while Boost only gets louder
        auto dirt = [] (const Params& p) { const V y = run (sine (48000, 220, 0.1, 0.6), p, 48000); double s = 0; for (int k = 2; k < 16; ++k) s += std::pow (tone (y, 220.0 * k, 48000), 2); return 100 * std::sqrt (s) / tone (y, 220, 48000); };
        for (int m = 0; m < Models; ++m)
        {
            Params p; p.model = m; auto vol = [&p] (double v) { p.knobs.bright = p.knobs.gain = v; }; vol (0.2); const double a = dirt (p); vol (1); const double b = dirt (p); vol (0.3); const double c = dirt (p); p.kick = KickBoost; const double d = dirt (p); p.kick = KickPush; const double e = dirt (p);
            std::printf ("      %s: distortion %.1f %% at 2, %.1f at 3, %.1f at 10; Boost %.1f, Push %.1f\n", names[m], a, c, b, d, e);
            check (b > 2 * a, "Volume brings distortion", b); check (std::abs (d - c) < 0.05 && e > 1.5 * c, "Boost stays clean, Push breaks up", e);
        }
    }
    {   // a plucked chord at the starting knobs
        V g (48000 * 2); const double fs[] = { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }; for (int k = 0; k < 6; ++k) for (size_t i = (size_t) k * 2400; i < g.size(); ++i) { const double t = ((double) i - k * 2400.0) / 48000; for (int q = 1; q < 14; ++q) g[i] += 0.07 * std::sin (2 * goldenbeastamp::pi * fs[k] * q * t) * std::sin (q * 0.6) / q * std::exp (-t * (1.5 + 0.5 * q)); }
        for (int m = 0; m < Models; ++m) for (int plug = 0; plug < (m == Master82 ? 1 : 3); ++plug) { Params p; p.model = m; p.plug = plug; const double d = db (rms (run (g, p, 48000)) / rms (g)); std::printf ("      %s, plug %d:\n", names[m], plug); check (std::abs (d) < 6, "a chord at the starting knobs against bypass, dB", d); }
    }
    {   const V x = sine (48000, 330, 0.4, 0.3); double d = 0; for (int m = 0; m < Models; ++m) { Params p; p.model = m; const V a = run (x, p, 48000, 1), b = run (x, p, 48000, 480); for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs (a[i] - b[i])); } check (d < 1e-12, "same sound at any block size", d); }
    {   // stereo: two different sides stay apart, and the same guitar on both sides matches mono
        Params p; const V x = sine (48000, 220, 0.3, 0.5); const V mono = run (x, p, 48000); V l = x, r = x; for (size_t i = 12000; i < r.size(); ++i) r[i] = 0; Engine e; e.prepare (48000, p); double off = 0;
        for (size_t i = 0; i < l.size(); i += 100) { double* c[2] = { l.data() + i, r.data() + i }; e.process (c, 2, 100, p); } for (size_t i = 0; i < l.size(); ++i) off = std::max (off, std::abs (l[i] - mono[i])); for (size_t i = 0; i < 12000; ++i) off = std::max (off, std::abs (r[i] - mono[i]));
        check (off < 1e-12, "left matches mono, before and after the sides part", off); double tail = 0; for (size_t i = 21600; i < r.size(); ++i) tail = std::max (tail, std::abs (r[i])); check (tail < 0.02, "the silent side falls silent", tail);
    }
    for (double amp : { 0.0, 16.0 })
    {   // slam every control: no blow-up, no thump on silence
        Engine e; Params q; e.prepare (48000, q); double top = 0; bool fin = true; unsigned seed = 7; auto die = [&seed] (int n) { seed = seed * 1103515245u + 12345u; return (int) (seed >> 16) % n; };
        for (int i = 0; i < 48000 * 4; ++i) { if (i % 3000 == 0) { q.model = die (Models); q.plug = die (3); q.lowJack = die (2); q.knobs = { die (2) * 1.0, die (2) * 1.0, die (2) * 1.0, die (2) * 1.0, die (2) * 1.0, die (2) * 1.0, die (2) * 1.0 }; if (amp > 0) q.kick = die (3); } double s = amp * std::sin (i * 0.05), *c[1] = { &s }; e.process (c, 1, 1, q); top = std::max (top, std::abs (s)); fin = fin && std::isfinite (s); }
        double most = 0; for (int m = 0; m < Models; ++m) most = std::max (most, 2 * spec (m).rail3 * spec (m).level * std::pow (10.0, q.kickDb / 20));     // neither side of the inverter can swing past its supply
        check (fin && top < (amp > 0 ? most : 0.12), amp > 0 ? "huge input with controls slamming: highest level" : "silence with controls slamming: highest thump", top);
    }
    for (int m = 0; m < Models; ++m) { Params p; p.model = m; p.plug = PlugBoth; p.knobs.bright = p.knobs.gain = 0.8; const V x = sine (48000, 220, 0.5, 2); const auto t = std::chrono::steady_clock::now(); run (x, p, 48000); const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); check (s < 1, "CPU for one channel, % of real time", s * 50); }
    std::printf (bad ? "%d checks failed\n" : "all checks passed\n", bad); return bad ? 1 : 0;
}
