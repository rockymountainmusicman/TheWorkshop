// Checks the amp circuits without a plugin host. Returns 1 if anything is wrong.
#include "../dsp/Petaluma.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>
using namespace petaluma;
using V = std::vector<double>;
static const char* names[] = { "Clean", "Crunch", "Blues", "Burn", "Rhythm 1", "Rhythm 2", "Lead" };
static int bad = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-72s %.4g\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double db (double r) { return 20.0 * std::log10 (std::max (r, 1.0e-12)); }
static V sine (double sr, double f, double a, double secs) { V x ((size_t) (sr * secs)); for (size_t i = 0; i < x.size(); ++i) x[i] = a * std::sin (2 * classicpetalumaamp::pi * f * (double) i / sr); return x; }
static V run (V x, const Params& p, double sr, size_t block = 256) { Engine e; e.prepare (sr, p); for (size_t i = 0; i < x.size(); i += block) { double* c[1] = { x.data() + i }; e.process (c, 1, (int) std::min (block, x.size() - i), p); } return x; }
static double tone (const V& y, double f, double sr) { std::complex<double> s; double w = 0; const size_t n = (size_t) sr / 5, o = y.size() - n; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * classicpetalumaamp::pi * (double) i / (double) n); s += h * y[o + i] * std::polar (1.0, -2 * classicpetalumaamp::pi * f * (double) i / sr); w += h; } return 2 * std::abs (s) / w; }
static double quiet (const Params& p, double f, double sr = 48000) { return db (tone (run (sine (sr, f, 1.0e-5, 0.5), p, sr), f, sr) / 1.0e-5); }
static double rms (const V& y) { double s = 0; for (double v : y) s += v * v; return std::sqrt (s / (double) y.size()); }

// The tone circuit by itself, solved with complex numbers instead of our time steps: an independent answer to compare with.
using Cx = std::complex<double>;
struct Ac { std::vector<std::vector<Cx>> m; explicit Ac (int n) : m ((size_t) n, std::vector<Cx> ((size_t) n + 1)) {} void y (int a, int b, Cx v) { if (a) m[(size_t) a - 1][(size_t) a - 1] += v; if (b) m[(size_t) b - 1][(size_t) b - 1] += v; if (a && b) { m[(size_t) a - 1][(size_t) b - 1] -= v; m[(size_t) b - 1][(size_t) a - 1] -= v; } }
    Cx solve (int out) { const size_t n = m.size(); for (size_t i = 0; i < n; ++i) { size_t p = i; for (size_t r = i; r < n; ++r) if (std::abs (m[r][i]) > std::abs (m[p][i])) p = r; std::swap (m[i], m[p]); for (size_t r = 0; r < n; ++r) if (r != i) { const Cx f = m[r][i] / m[i][i]; for (size_t j = i; j <= n; ++j) m[r][j] -= f * m[i][j]; } } return m[(size_t) out - 1][n] / m[(size_t) out - 1][(size_t) out - 1]; } };
static Params with (int m, int power = PreampOnly) { Params p; p.model = m; p.power = power; return p; }
static double stackDb (double f, double t, double b, double m)           // the River Town's tone controls from a 1k source into 1M
{
    const Cx s (0, 2 * classicpetalumaamp::pi * f); auto G = [] (double r) { return Cx (1.0 / r); }; Ac a (6);                  // 1 in 2 top 3 wiper 4 slope 5 bass 6 middle
    a.y (1, 0, G (1.0e3)); a.m[0][6] = 1.0 / 1.0e3; a.y (1, 2, s * 250.0e-12); a.y (1, 4, G (100.0e3)); a.y (4, 5, s * 0.1e-6); a.y (4, 6, s * 0.047e-6);
    a.y (2, 3, G (250.0e3 * (1 - t) + 20)); a.y (3, 5, G (250.0e3 * t + 20)); a.y (5, 6, G (250.0e3 * b + 20)); a.y (6, 0, G (10.0e3 * m + 20)); a.y (3, 0, G (1.0e6)); return db (std::abs (a.solve (3)));
}
static double eqDb (const Band* q, int n, double foot, double f)         // the equalizer around an ideal amplifier, solved by hand
{
    const Cx s (0, 2 * classicpetalumaamp::pi * f); Cx sumY = 0; std::vector<Cx> y; for (int k = 0; k < n; ++k) { y.push_back (1.0 / (q[k].plus * q[k].minus / (q[k].plus + q[k].minus) + q[k].ohms + s * q[k].henries + 1.0 / (s * q[k].farads))); sumY += y.back(); }
    const Cx low = foot * sumY / (1.0 + foot * sumY); Cx in = 0, back = 0; for (int k = 0; k < n; ++k) { const Cx i = y[(size_t) k] * (1.0 - low); in += i * q[k].minus / (q[k].plus + q[k].minus); back += i * q[k].plus / (q[k].plus + q[k].minus); }
    return db (std::abs ((1.0 + 3300.0 * back) / (1.0 + 3300.0 * in)));
}

int main()
{
    {   // idle voltages against the factory drawings
        struct Row { int voice, stage; double plate, cathode; }; const Row chart[] = { { Clean, 0, 199, 2 }, { Clean, 1, 207, 2 }, { Clean, 2, 205, 2 }, { Clean, 3, 148, 1 }, { Rhythm1, 0, 210, 1.6 }, { Rhythm1, 1, 255, 1.8 }, { Rhythm1, 2, 257, 2 }, { Rhythm1, 3, 215, 1.5 }, { Lead, 2, 265, 2 }, { Lead, 3, 220, 2 } };
        for (const auto& r : chart) { Channel c; c.prepare (192000, with (r.voice)); const auto i = c.idle (r.stage); check (std::abs (i.plate / r.plate - 1) < 0.1, (std::string (names[r.voice]) + " stage " + std::to_string (r.stage + 1) + " plate, chart " + std::to_string ((int) r.plate) + " V").c_str(), i.plate); check (std::abs (i.cathode - r.cathode) < 0.45, "      its cathode, V", i.cathode); }
        Channel c; c.prepare (192000, with (Clean)); check (std::abs (c.inverter (false).plate - 250) < 15 && std::abs (c.inverter (true).plate - 244) < 15, "Depot inverter plates, chart 250 and 244 V", c.inverter (true).plate);
        c.prepare (192000, with (Clean, ClassA5)); const auto i = c.powerStage().idle(); check (std::abs (i.plate - 331) < 20, "5 W plate, chart 331 V", i.plate); check (std::abs (i.screen - 305) < 20, "5 W screen, chart 305 V", i.screen); check (std::abs (i.cathode - 21) < 2.5, "5 W cathode, chart 21 V", i.cathode);
    }
    for (int m = 0; m < Voices; ++m) for (int w = 0; w < (isDepot (m) ? 3 : 1); ++w) { Channel c; c.prepare (192000, with (m, w)); double top = 0; for (int k = 0; k < 20000; ++k) top = std::max (top, std::abs (c.process (0))); check (top < 1.0e-4, "silence stays silent from the first sample", top); }
    {   // the tone controls and both equalizers against circuit theory
        double worst = 0; const double sr = 192000;
        for (double t : { 0.0, 0.5, 1.0 }) for (double b : { 0.0, 1.0 }) for (double m : { 0.0, 1.0 }) for (double f : { 60.0, 400.0, 2000.0, 8000.0 })
        {
            classicpetalumaamp::Net n; n.clear(); const int src = n.node(); n.R (src, 0, 1.0e3); const int o = toneStack (n, src, 250.0e-12, 100.0e3, 0.1e-6, 0.047e-6, 250.0e3, 10.0e3, t, b, m); n.R (o, 0, 1.0e6); n.drive = src; n.out = n.tap = n.tapB = n.tapC = o; n.solve (1 / sr); n.startSettling(); V y (38400);
            for (size_t i = 0; i < y.size(); ++i) { const double in = std::sin (2 * classicpetalumaamp::pi * f * (double) i / sr) / 1.0e3; n.listen(); y[i] = n.openOut (in); n.finish (in, 0); } worst = std::max (worst, std::abs (db (tone (y, f, sr)) - stackDb (f, t, b, m)));
        }
        check (worst < 0.1, "tone controls against circuit theory, worst of 48 points, dB", worst); worst = 0; const double parts[5][3] = { { 470, 1.0, 3.3e-6 }, { 470, 0.39, 0.47e-6 }, { 470, 0.22, 0.22e-6 }, { 1000, 0.068, 0.15e-6 }, { 1000, 0.033, 0.033e-6 } };
        for (int up = 0; up < 6; ++up) for (double f : { 80.0, 240.0, 750.0, 2200.0, 6600.0 })
        {
            Band b[5]; for (int k = 0; k < 5; ++k) { const double p = up == 5 ? 0.0 : up == k ? 1.0 : 0.5; b[k] = { parts[k][0], parts[k][1], parts[k][2], 50.0e3 * p + 20, 50.0e3 * (1 - p) + 20 }; }
            GraphicEq e; e.set (b, 5, 100, 1 / sr); V y = sine (sr, f, 1, 0.5); for (auto& v : y) v = e.run (v); worst = std::max (worst, std::abs (db (tone (y, f, sr)) - eqDb (b, 5, 100, f)));
        }
        check (worst < 0.1, "graphic equalizer against circuit theory, worst of 30 points, dB", worst);
    }
    {   // each knob does what its name says
        auto dif = [] (int m, double Knobs::* k, double f) { Params p = with (m); p.knobs.*k = 0.9; const double hi = quiet (p, f); p.knobs.*k = 0.1; return hi - quiet (p, f); };
        for (int m = 0; m < Voices; ++m)
        {
            std::printf ("      %s:\n", names[m]); check (dif (m, &Knobs::gain, 700) > 12, "Gain, 1 to 9, dB", dif (m, &Knobs::gain, 700)); check (dif (m, &Knobs::master, 700) > 8, "Master, 1 to 9, dB", dif (m, &Knobs::master, 700));
            check (dif (m, &Knobs::treble, 4000) > 5, "Treble, 1 to 9, at 4 kHz, dB", dif (m, &Knobs::treble, 4000)); check (dif (m, &Knobs::mid, 500) > 2.5, "Middle, 1 to 9, at 500 Hz, dB", dif (m, &Knobs::mid, 500)); check (dif (m, &Knobs::bass, 80) > 4, "Bass, 1 to 9, at 80 Hz, dB", dif (m, &Knobs::bass, 80));
            if (isDepot (m)) { Params p = with (m); auto dip = [&p] { return quiet (p, 720) - 0.5 * (quiet (p, 90) + quiet (p, 4000)); }; const double flat = dip(); p.knobs.eq = true; p.knobs.contour = 1; check (dip() - flat < -8, "Contour full up scoops the middle, dB", dip() - flat); }
            else { Params p = with (m); const double fs[] = { 80, 240, 750, 2200, 6600 }; p.knobs.eq = true; double least = 99; for (size_t k = 0; k < 5; ++k) { p.knobs.band[k] = 1; const double hi = quiet (p, fs[k]); p.knobs.band[k] = 0; least = std::min (least, hi - quiet (p, fs[k])); p.knobs.band[k] = 0.5; } check (least > 14, "each slider moves its own band, the least of the five, dB", least);
                p.knobs.eq = false; const double a = quiet (p, 300); p.knobs.fat = true; check (quiet (p, 300) - a > 1, "Fat adds low middle, at 300 Hz, dB", quiet (p, 300) - a); }
        }
        check (dif (Lead, &Knobs::drive, 700) > 12, "Lead Drive, 1 to 9, dB", dif (Lead, &Knobs::drive, 700)); for (int m : { (int) Rhythm1, (int) Lead }) { Params p = with (m); const double a = quiet (p, 3000); p.knobs.bright = true; check (quiet (p, 3000) - a > 1, "Bright at 3 kHz, dB", quiet (p, 3000) - a); }
    }
    {   // the switch really is 5 and 50 watts, and Class A leans to one side
        for (int w : { (int) ClassA5, (int) Watts50 })
        {
            PowerHouse h; h.prepare (1 / 192000.0, w == ClassA5, 33.0e3); auto watts = [&h] (double drive, double& second) { double e = 0; std::complex<double> one, two; const int n = 96000; for (int i = 0; i < n; ++i) { const double q = 2 * classicpetalumaamp::pi * 400 * i / 192000, v = h.volts (drive * std::sin (q), -drive * std::sin (q)); h.finish (v); if (i >= n / 2) { e += v * v; one += v * std::polar (1.0, -q); two += v * std::polar (1.0, -2 * q); } } second = db (std::abs (two) / std::abs (one)); return e / (n / 2) / 8; };
            double s1, s2; const double quietly = watts (15, s1), loud = watts (w == ClassA5 ? 90 : 50, s2); check (w == ClassA5 ? loud > 3 && loud < 7 : loud > 42 && loud < 62, w == ClassA5 ? "5 W switch, watts into 8 ohms, driven hard" : "50 W switch, watts into 8 ohms, driven hard", loud); check (w == ClassA5 ? s1 > -45 : s1 < -60, w == ClassA5 ? "Class A: second harmonic at low level, dB" : "push and pull cancel the second harmonic, dB", s1); (void) quietly;
        }
    }
    for (int m = 0; m < Voices; ++m) for (int w = 0; w < (isDepot (m) ? 3 : 1); ++w)
    {
        if (w) std::printf ("      %s, %s:\n", names[m], w == 1 ? "5 W" : "50 W"); else std::printf ("      %s:\n", names[m]);
        double worst = 0; for (double sr : { 44100.0, 96000.0, 192000.0 }) for (double f : { 100.0, 1000.0, 10000.0 }) worst = std::max (worst, std::abs (quiet (with (m, w), f, sr) - quiet (with (m, w), f))); check (worst < 0.35, "same tone at every sample rate, dB off", worst);
        Params p = with (m, w); p.knobs.gain = 0.7; p.knobs.drive = 0.7; const double sr = 48000, f = 1318.5; const V y = run (sine (sr, f, 0.3, 0.6), p, sr); double alias = 0;
        for (int k = 20; k < 160; ++k) { double g = std::fmod (k * f, sr); if (g > sr / 2) g = sr - g; if (g > 60 && g < 20000 && std::abs (g - f * std::round (g / f)) > 40) alias = std::max (alias, tone (y, g, sr)); }
        check (db (alias / tone (y, f, sr)) < (m == Burn ? -48 : -50), "aliasing on a loud top E, Gain at 7, dB", db (alias / tone (y, f, sr)));
    }
    {   // distortion grows with Gain, and Push distorts while Boost only gets louder
        auto dirt = [] (const Params& p) { const V y = run (sine (48000, 220, 0.05, 0.6), p, 48000); double s = 0; for (int k = 2; k < 16; ++k) s += std::pow (tone (y, 220.0 * k, 48000), 2); return 100 * std::sqrt (s) / tone (y, 220, 48000); };
        for (int m = 0; m < Voices; ++m)
        {
            Params p = with (m); auto at = [&] (double v) { p.knobs.gain = v; return dirt (p); }; const double a = at (0.2), b = at (1), c = at (m == Burn ? 0.05 : 0.35); p.kick = KickBoost; const double d = dirt (p); p.kick = KickPush; const double e = dirt (p);
            std::printf ("      %s: distortion %.1f %% at 2, %.1f lightly set, %.1f at 10; Boost %.1f, Push %.1f\n", names[m], a, c, b, d, e); check (b > 2 * a, "Gain brings distortion", b); check (std::abs (d - c) < 0.05 && e > 1.4 * c, "Boost stays clean, Push breaks up", e);
        }
    }
    {   // a plucked chord at the starting knobs
        V g (48000 * 2); const double fs[] = { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }; for (int k = 0; k < 6; ++k) for (size_t i = (size_t) k * 2400; i < g.size(); ++i) { const double t = ((double) i - k * 2400.0) / 48000; for (int q = 1; q < 14; ++q) g[i] += 0.07 * std::sin (2 * classicpetalumaamp::pi * fs[k] * q * t) * std::sin (q * 0.6) / q * std::exp (-t * (1.5 + 0.5 * q)); }
        for (int m = 0; m < Voices; ++m) for (int w = 0; w < (isDepot (m) ? 3 : 1); ++w) { const double d = db (rms (run (g, with (m, w), 48000)) / rms (g)); check (std::abs (d) < 1, (std::string (names[m]) + (w ? w == 1 ? ", 5 W" : ", 50 W" : "") + ": a chord at the starting knobs against bypass, dB").c_str(), d); }
    }
    {   const V x = sine (48000, 330, 0.4, 0.3); double d = 0; for (int m = 0; m < Voices; ++m) { const Params p = with (m, m % 3); const V a = run (x, p, 48000, 1), b = run (x, p, 48000, 480); for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs (a[i] - b[i])); } check (d < 1e-12, "same sound at any block size", d); }
    for (double amp : { 0.0, 16.0 })
    {   // slam every control: no blow-up, no thump on silence
        Engine e; Params q; e.prepare (48000, q); double top = 0; bool fin = true; unsigned seed = 7; auto die = [&seed] (int n) { seed = seed * 1103515245u + 12345u; return (int) (seed >> 16) % n; };
        for (int i = 0; i < 48000 * 6; ++i) { if (i % 3000 == 0) { q.model = die (Voices); q.power = die (3); auto& k = q.knobs; for (double* v : { &k.gain, &k.treble, &k.mid, &k.bass, &k.master, &k.drive, &k.contour }) *v = die (2); for (auto& v : k.band) v = die (2); k.eq = die (2); k.fat = die (2); k.bright = die (2); if (amp > 0) q.kick = die (3); } double s = amp * std::sin (i * 0.05), *c[1] = { &s }; e.process (c, 1, 1, q); top = std::max (top, std::abs (s)); fin = fin && std::isfinite (s); }
        check (fin && top < (amp > 0 ? 2.0 : 0.12), amp > 0 ? "huge input with controls slamming: highest level" : "silence with controls slamming: highest thump", top);
    }
    for (int m = 0; m < Voices; ++m) for (int w = 0; w < (isDepot (m) ? 3 : 1); ++w) { Params p = with (m, w); p.knobs.gain = 0.8; const V x = sine (48000, 220, 0.5, 2); const auto t = std::chrono::steady_clock::now(); run (x, p, 48000); const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); check (s < 1.6, "CPU for one track, % of real time", s * 50); }
    std::printf (bad ? "%d checks failed\n" : "all checks passed\n", bad); return bad ? 1 : 0;
}
