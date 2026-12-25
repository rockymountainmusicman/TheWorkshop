// Checks the amp circuits without a plugin host. Returns 1 if anything is wrong.
#include "../dsp/Bumblebee.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>
using namespace bumblebee;
using V = std::vector<double>;
static const char* names[] = { "Hive '84 clean", "Hive '84 drive", "Hive '97 clean", "Hive '97 drive", "Meadow '76" };
static int bad = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-72s %.4g\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double db (double r) { return 20.0 * std::log10 (std::max (r, 1.0e-12)); }
static V sine (double sr, double f, double a, double secs) { V x ((size_t) (sr * secs)); for (size_t i = 0; i < x.size(); ++i) x[i] = a * std::sin (2 * thebumblebeeamp::pi * f * (double) i / sr); return x; }
static V run (V x, const Params& p, double sr, size_t block = 256) { Engine e; e.prepare (sr, p); for (size_t i = 0; i < x.size(); i += block) { double* c[1] = { x.data() + i }; e.process (c, 1, (int) std::min (block, x.size() - i), p); } return x; }
static double tone (const V& y, double f, double sr) { std::complex<double> s; double w = 0; const size_t n = (size_t) sr / 5, o = y.size() - n; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * thebumblebeeamp::pi * (double) i / (double) n); s += h * y[o + i] * std::polar (1.0, -2 * thebumblebeeamp::pi * f * (double) i / sr); w += h; } return 2 * std::abs (s) / w; }
static double quiet (const Params& p, double f, double sr = 48000) { return db (tone (run (sine (sr, f, 1.0e-5, 0.5), p, sr), f, sr) / 1.0e-5); }
static double rms (const V& y) { double s = 0; for (double v : y) s += v * v; return std::sqrt (s / (double) y.size()); }

// The tone circuit by itself, solved with complex numbers instead of our time steps: an independent answer to compare with.
using Cx = std::complex<double>;
struct Ac { std::vector<std::vector<Cx>> m; explicit Ac (int n) : m ((size_t) n, std::vector<Cx> ((size_t) n + 1)) {} void y (int a, int b, Cx v) { if (a) m[(size_t) a - 1][(size_t) a - 1] += v; if (b) m[(size_t) b - 1][(size_t) b - 1] += v; if (a && b) { m[(size_t) a - 1][(size_t) b - 1] -= v; m[(size_t) b - 1][(size_t) a - 1] -= v; } }
    Cx solve (int out) { const size_t n = m.size(); for (size_t i = 0; i < n; ++i) { size_t p = i; for (size_t r = i; r < n; ++r) if (std::abs (m[r][i]) > std::abs (m[p][i])) p = r; std::swap (m[i], m[p]); for (size_t r = 0; r < n; ++r) if (r != i) { const Cx f = m[r][i] / m[i][i]; for (size_t j = i; j <= n; ++j) m[r][j] -= f * m[i][j]; } } return m[(size_t) out - 1][n] / m[(size_t) out - 1][(size_t) out - 1]; } };
static Params with (int m, int power = PreampOnly) { Params p; p.model = m; p.power = power; return p; }
// every tone circuit, drawn a second time straight from the schematics, from a 1k source into 1M
static double toneDb (int kind, double f, const Knobs& k)
{
    using thebumblebeeamp::audioTaper; const Cx s (0, 2 * thebumblebeeamp::pi * f); auto G = [] (double r) { return Cx (1.0 / r); }; Ac a (10);   // 1 plate 2 treble top 3 treble wiper 4 treble foot 5 slope 6 bass top 7 bass wiper 8 bass foot 9 middle 10 first capacitor
    a.y (1, 0, G (1.0e3)); a.m[0][10] = 1.0 / 1.0e3; a.y (3, 0, G (1.0e6)); for (int i = 2; i <= 10; ++i) a.y (i, 0, 1.0e-13);
    if (kind == 0)
    {
        const double far = k.lift ? 22.0e6 : 0.0; a.y (1, 10, s * 0.002e-6); a.y (10, 0, G (4.7e6)); a.y (10, 2, k.deep ? G (100) : s * 300.0e-12); a.y (2, 3, G (250.0e3 * (1 - k.treble) + 20)); a.y (3, 4, G (250.0e3 * k.treble + 20)); a.y (1, 5, G (150.0e3));
        a.y (5, 6, s * 0.1e-6); a.y (5, 9, s * 0.01e-6); a.y (9, 0, G (250.0e3 * audioTaper (k.mid) + 20)); a.y (6, 7, G (500.0e3 * (1 - audioTaper (k.bass)) + 20)); a.y (7, 8, G (500.0e3 * audioTaper (k.bass) + 20)); a.y (6, 8, s * 0.001e-6); a.y (8, 0, G (10.0e3));
        if (k.jazz) { a.y (4, 0, s * 0.005e-6); a.y (7, 3, G (100.0e3 + far)); } else { a.y (4, 6, G (far + 20)); a.y (7, 6, G (far + 20)); }
    }
    else if (kind == 1) { a.y (1, 2, s * 330.0e-12); a.y (2, 3, G (250.0e3 * (1 - k.treble) + 20)); a.y (3, 6, G (250.0e3 * k.treble + 20)); a.y (1, 5, G (150.0e3)); a.y (5, 6, s * 0.1e-6); a.y (5, 9, s * 0.01e-6); a.y (9, 0, G (250.0e3 * audioTaper (k.mid) + 20)); a.y (6, 8, G (500.0e3 * audioTaper (k.bass) + 20) + s * 0.001e-6); a.y (8, 0, G (9800.0)); }
    else if (kind == 2) { a.y (1, 2, s * 330.0e-12); a.y (2, 3, G (250.0e3 * (1 - k.treble2) + 20)); a.y (3, 6, G (250.0e3 * k.treble2 + 20)); a.y (1, 5, G (33.0e3)); a.y (5, 6, s * 0.022e-6); a.y (5, 9, s * 0.022e-6); a.y (6, 9, G (1.0e6 * k.bass2 + 20)); a.y (9, 0, G (20.0e3 * k.mid2 + 20)); }
    else
    {
        a.y (1, 2, s * 360.0e-12); a.y (2, 3, G (250.0e3 * (1 - audioTaper (k.treble)) + 20)); a.y (3, 4, G (250.0e3 * audioTaper (k.treble) + 20)); a.y (1, 5, G (100.0e3)); a.y (5, 6, s * 0.1e-6); a.y (5, 9, s * 0.047e-6); a.y (9, 0, G (100.0e3 * k.mid + 20)); a.y (6, 7, G (250.0e3 * (1 - audioTaper (k.bass)) + 20)); a.y (7, 0, G (250.0e3 * audioTaper (k.bass) + 1820));
        if (k.jazz) { a.y (4, 0, s * 0.0047e-6); a.y (7, 3, G (100.0e3)); } else a.y (4, 7, G (20));
    }
    return db (std::abs (a.solve (3)));
}

int main()
{
    {   // idle voltages: measured in the '84 and '97 amps, worked out by the circuit simulator for the Meadow
        struct Row { int voice, stage; double plate, cathode; }; const Row chart[] = { { Clean84, 0, 190, 0 }, { Clean84, 1, 190, 0 }, { Drive84, 2, 200, 0 }, { Drive84, 3, 200, 0 }, { Clean97, 0, 209.6, 1.716 }, { Clean97, 1, 206, 1.788 }, { Drive97, 2, 227.5, 2.03 }, { Drive97, 3, 229, 2.03 }, { Meadow, 0, 208.8, 0 }, { Meadow, 1, 208.8, 0 }, { Meadow, 2, 207, 0 } };
        for (const auto& r : chart) { Channel c; c.prepare (192000, with (r.voice)); const auto i = c.idle (r.stage); check (std::abs (i.plate / r.plate - 1) < 0.1, (std::string (names[r.voice]) + " stage " + std::to_string (r.stage + 1) + " plate, chart " + std::to_string ((int) r.plate) + " V").c_str(), i.plate); if (r.cathode > 0) check (std::abs (i.cathode - r.cathode) < 0.4, "      its cathode, V", i.cathode); }
        const double inv[3][2] = { { 290, 280 }, { 303, 317 }, { 286, 283 } }; const int who[3] = { Clean84, Clean97, Meadow }; for (int k = 0; k < 3; ++k) { Channel c; c.prepare (192000, with (who[k])); const double a = c.inverter (false).plate, b = c.inverter (true).plate; check (std::abs (a / inv[k][0] - 1) < 0.06 && std::abs (b / inv[k][1] - 1) < 0.06, (std::string (names[who[k]]) + " inverter plates within 6 % of the chart, V").c_str(), a); }
    }
    for (int m = 0; m < Voices; ++m) for (int w = 0; w < 3; ++w) { Channel c; c.prepare (192000, with (m, w)); double top = 0; for (int k = 0; k < 20000; ++k) top = std::max (top, std::abs (c.process (0))); check (top < 1.0e-4, "silence stays silent from the first sample", top); }
    for (int kind = 0; kind < 4; ++kind)
    {   // the tone controls against circuit theory
        double worst = 0; int count = 0; const double sr = 192000; static const char* what[] = { "Hive '84 tone controls", "Hive '97 tone controls", "Hive '97 tone controls after the drive", "Meadow tone controls" };
        for (int sw = 0; sw < (kind == 0 ? 8 : kind == 3 ? 2 : 1); ++sw) for (double t : { 0.0, 0.5, 1.0 }) for (double b : { 0.0, 1.0 }) for (double m : { 0.0, 1.0 }) for (double f : { 60.0, 400.0, 2000.0, 8000.0 })
        {
            Knobs k; k.treble = k.treble2 = t; k.bass = k.bass2 = b; k.mid = k.mid2 = m; k.jazz = sw & 1; k.deep = sw & 2; k.lift = sw & 4; thebumblebeeamp::Net n; n.clear(); const int src = n.node(); n.R (src, 0, 1.0e3); int bw = 0;
            const int o = kind == 0 ? hiveTone (n, src, k) : kind == 1 ? laterTone (n, src, k) : kind == 2 ? secondTone (n, src, k) : meadowTone (n, src, k, bw); n.R (o, 0, 1.0e6); n.drive = src; n.out = n.tap = n.tapB = n.tapC = o; n.solve (1 / sr); n.startSettling(); V y (76800);
            for (size_t i = 0; i < y.size(); ++i) { const double in = std::sin (2 * thebumblebeeamp::pi * f * (double) i / sr) / 1.0e3; n.listen(); y[i] = n.openOut (in); n.finish (in, 0); } worst = std::max (worst, std::abs (db (tone (y, f, sr)) - toneDb (kind, f, k))); ++count;
        }
        check (worst < 0.1, (std::string (what[kind]) + " against circuit theory, worst of " + std::to_string (count) + " points, dB").c_str(), worst);
    }
    {   // each knob does what its name says
        auto dif = [] (int m, double Knobs::* k, double f) { Params p = with (m); p.knobs.*k = 0.9; const double hi = quiet (p, f); p.knobs.*k = 0.1; return hi - quiet (p, f); };
        auto flip = [] (int m, bool Knobs::* k, double f) { Params p = with (m); const double a = quiet (p, f); p.knobs.*k = true; return quiet (p, f) - a; };
        for (int m = 0; m < Voices; ++m)
        {
            std::printf ("      %s:\n", names[m]); check (dif (m, &Knobs::volume, 700) > 12, "Volume, 1 to 9, dB", dif (m, &Knobs::volume, 700)); check (dif (m, &Knobs::master, 700) > 12, "Master, 1 to 9, dB", dif (m, &Knobs::master, 700));
            check (dif (m, &Knobs::treble, 4000) > 4, "Treble, 1 to 9, at 4 kHz, dB", dif (m, &Knobs::treble, 4000)); check (dif (m, &Knobs::mid, 500) > 2.5, "Middle, 1 to 9, at 500 Hz, dB", dif (m, &Knobs::mid, 500)); check (dif (m, &Knobs::bass, 80) > 4, "Bass, 1 to 9, at 80 Hz, dB", dif (m, &Knobs::bass, 80));
            check (flip (m, &Knobs::bright, 4000) > 0.8, "Bright at 4 kHz, dB", flip (m, &Knobs::bright, 4000));
            if (isDrive (m)) { check (dif (m, &Knobs::trim, 700) > 12, "Trim, 1 to 9, dB", dif (m, &Knobs::trim, 700)); check (dif (m, &Knobs::drive, 700) > 12, "Drive, 1 to 9, dB", dif (m, &Knobs::drive, 700)); }
            if (is84 (m)) { check (flip (m, &Knobs::deep, 400) > 1.5, "Deep fills in at 400 Hz, dB", flip (m, &Knobs::deep, 400)); check (flip (m, &Knobs::lift, 500) > 6, "Lift at 500 Hz, dB", flip (m, &Knobs::lift, 500)); check (std::abs (flip (m, &Knobs::jazz, 200) - flip (m, &Knobs::jazz, 4000)) > 1.5, "Jazz changes the balance, dB", flip (m, &Knobs::jazz, 200) - flip (m, &Knobs::jazz, 4000)); }
            Params p = with (m, Watts100); if (m != Meadow) { p.knobs.presence = 0; const double lo = quiet (p, 5000), low = quiet (p, 80); p.knobs.presence = 1; const double up = quiet (p, 5000) - lo; check (up > 2 && up > quiet (p, 80) - low + 1.5, "Presence, 0 to 10, at 5 kHz, dB", up); }
        }
        check (dif (Drive84, &Knobs::ratio, 700) > 12, "Ratio, 1 to 9, dB", dif (Drive84, &Knobs::ratio, 700)); check (dif (Drive97, &Knobs::treble2, 4000) > 3, "second Treble, dB", dif (Drive97, &Knobs::treble2, 4000)); check (dif (Drive97, &Knobs::mid2, 500) > 2.5, "second Middle, dB", dif (Drive97, &Knobs::mid2, 500)); check (dif (Drive97, &Knobs::bass2, 80) > 2, "second Bass, dB", dif (Drive97, &Knobs::bass2, 80));
        check (flip (Meadow, &Knobs::deep, 80) > 0.5, "Meadow Deep at 80 Hz, dB", flip (Meadow, &Knobs::deep, 80));
        Params p = with (Meadow); double least = 99; for (int s = 0; s < 6; ++s) { p.knobs.low = s; const double a = quiet (p, 80); p.knobs.low = s + 1; least = std::min (least, quiet (p, 80) - a); } check (least > 0.3, "each Low step adds bass, the smallest, dB", least); least = 99; for (int s = 0; s < 6; ++s) { p.knobs.high = s; const double a = quiet (p, 1500); p.knobs.high = s + 1; least = std::min (least, quiet (p, 1500) - a); } check (least > 0.3, "each High step adds upper tones, the smallest, dB", least);
    }
    for (int w = 1; w < 3; ++w)
    {   // the power tubes give what the amp was known for
        PowerPair h; h.prepare (1 / 192000.0, false, w, 0.5); double e = 0; const int n = 96000; for (int i = 0; i < n; ++i) { const double q = 60 * std::sin (2 * thebumblebeeamp::pi * 400 * i / 192000), v = h.volts (q, -q); h.finish (v); if (i >= n / 2) e += v * v; } const double watts = e / (n / 2) / 4; check (w == 2 ? watts > 90 && watts < 130 : watts > 28 && watts < 60, w == 2 ? "four tubes, watts into 4 ohms, driven hard" : "two tubes, watts into 4 ohms, driven hard", watts);
    }
    for (int m = 0; m < Voices; ++m) for (int w = 0; w < 3; ++w)
    {
        if (m == Meadow && w == 1) continue;
        std::printf ("      %s%s:\n", names[m], w == 0 ? "" : w == 1 ? ", 50 W" : ", 100 W");
        double worst = 0; for (double sr : { 44100.0, 96000.0, 192000.0 }) for (double f : { 100.0, 1000.0, 10000.0 }) worst = std::max (worst, std::abs (quiet (with (m, w), f, sr) - quiet (with (m, w), f))); check (worst < 0.35, "same tone at every sample rate, dB off", worst);
        Params p = with (m, w); p.knobs.volume = 0.7; p.knobs.drive = 0.7; const double sr = 48000, f = 1318.5; const V y = run (sine (sr, f, 0.3, 0.6), p, sr); double alias = 0;
        for (int k = 20; k < 160; ++k) { double g = std::fmod (k * f, sr); if (g > sr / 2) g = sr - g; if (g > 60 && g < 20000 && std::abs (g - f * std::round (g / f)) > 40) alias = std::max (alias, tone (y, g, sr)); }
        check (db (alias / tone (y, f, sr)) < -50, "aliasing on a loud top E, Volume and Drive at 7, dB", db (alias / tone (y, f, sr)));
    }
    {   // distortion grows with Volume, and Push distorts while Boost only gets louder
        auto dirt = [] (const Params& p) { const V y = run (sine (48000, 220, 0.1, 0.6), p, 48000); double s = 0; for (int k = 2; k < 16; ++k) s += std::pow (tone (y, 220.0 * k, 48000), 2); return 100 * std::sqrt (s) / tone (y, 220, 48000); };
        for (int m = 0; m < Voices; ++m)
        {
            Params p = with (m); auto at = [&] (double v) { p.knobs.volume = v; return dirt (p); }; const double a = at (0.2), b = at (1), c = at (0.35); p.kick = KickBoost; const double d = dirt (p); p.kick = KickPush; const double e = dirt (p);
            std::printf ("      %s: distortion %.2f %% at 2, %.2f at 3.5, %.2f at 10; Boost %.2f, Push %.2f\n", names[m], a, c, b, d, e); check (b > 2 * a, "Volume brings distortion", b); check (std::abs (d - c) < 0.05 && e > 1.4 * c, "Boost stays clean, Push breaks up", e);
        }
    }
    {   // a plucked chord at the starting knobs
        V g (48000 * 2); const double fs[] = { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }; for (int k = 0; k < 6; ++k) for (size_t i = (size_t) k * 2400; i < g.size(); ++i) { const double t = ((double) i - k * 2400.0) / 48000; for (int q = 1; q < 14; ++q) g[i] += 0.07 * std::sin (2 * thebumblebeeamp::pi * fs[k] * q * t) * std::sin (q * 0.6) / q * std::exp (-t * (1.5 + 0.5 * q)); }
        for (int m = 0; m < Voices; ++m) for (int w = 0; w < 3; ++w) { Params p = with (m, w); if (m == Meadow) { p.knobs.volume = 0.65; p.knobs.master = 0.7; } const double d = db (rms (run (g, p, 48000)) / rms (g)); check (std::abs (d) < 1, (std::string (names[m]) + (w ? w == 1 ? ", 50 W" : ", 100 W" : "") + ": a chord at the starting knobs against bypass, dB").c_str(), d); }
    }
    {   const V x = sine (48000, 330, 0.4, 0.3); double d = 0; for (int m = 0; m < Voices; ++m) { const Params p = with (m, m % 3); const V a = run (x, p, 48000, 1), b = run (x, p, 48000, 480); for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs (a[i] - b[i])); } check (d < 1e-12, "same sound at any block size", d); }
    for (double amp : { 0.0, 16.0 })
    {   // slam every control: no blow-up, no thump on silence
        Engine e; Params q; e.prepare (48000, q); double top = 0; bool fin = true; unsigned seed = 7; auto die = [&seed] (int n) { seed = seed * 1103515245u + 12345u; return (int) (seed >> 16) % n; };
        for (int i = 0; i < 48000 * 6; ++i) { if (i % 3000 == 0) { q.model = die (Voices); q.power = die (3); auto& k = q.knobs; for (double* v : { &k.volume, &k.treble, &k.mid, &k.bass, &k.trim, &k.drive, &k.ratio, &k.master, &k.presence, &k.treble2, &k.mid2, &k.bass2 }) *v = die (2); k.low = die (7); k.high = die (7); k.bright = die (2); k.deep = die (2); k.jazz = die (2); k.lift = die (2); if (amp > 0) q.kick = die (3); } double s = amp * std::sin (i * 0.05), *c[1] = { &s }; e.process (c, 1, 1, q); top = std::max (top, std::abs (s)); fin = fin && std::isfinite (s); }
        check (fin && top < (amp > 0 ? 8.0 : 0.12), amp > 0 ? "huge input with controls slamming, 10 dB of Boost on top: highest level" : "silence with controls slamming: highest thump", top);
    }
    for (int m = 0; m < Voices; ++m) for (int w = 0; w < 3; ++w) { Params p = with (m, w); p.knobs.volume = 0.8; const V x = sine (48000, 220, 0.5, 2); const auto t = std::chrono::steady_clock::now(); run (x, p, 48000); const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); check (s < 1.6, "CPU for one track, % of real time", s * 50); }
    std::printf (bad ? "%d checks failed\n" : "all checks passed\n", bad); return bad ? 1 : 0;
}
