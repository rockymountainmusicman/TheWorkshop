// Checks the sound engine without a plugin host. Returns 1 if anything is wrong.
#include "../dsp/PlateDsp.h"
#include <cstdio>
#include <cstring>
#include <random>
using V = std::vector<float>;
static int bad = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-64s %.4g\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double rms (const V& a, size_t from = 0) { double s = 0; for (size_t i = from; i < a.size(); ++i) s += (double) a[i] * a[i]; return std::sqrt (s / (double) (a.size() - from)); }
static double db (double a, double b) { return 20.0 * std::log10 (a / b); }
static V pink (int n) { std::mt19937 g (5); std::uniform_real_distribution<float> d (-1, 1); V x ((size_t) n); double a = 0, b = 0, c = 0; for (auto& v : x) { const double w = d (g); a = 0.99765 * a + w * 0.0990460; b = 0.963 * b + w * 0.2965164; c = 0.57 * c + w * 1.0526913; v = (float) (0.05 * (a + b + c + w * 0.1848)); } return x; }
static void run (plate::Engine& e, V& l, V& r, const plate::Params& p, int block) { for (size_t i = 0; i < l.size(); i += (size_t) block) e.process (l.data() + i, r.data() + i, (int) std::min ((size_t) block, l.size() - i), p); }

int main (int argc, char** argv)
{
    // compare with the demo page: DspTest in.f32 left.f32 right.f32 (made with loudness correction and wheel off)
    if (argc == 4)
    {
        auto load = [] (const char* f) { V v; if (FILE* h = std::fopen (f, "rb")) { float x; while (std::fread (&x, 4, 1, h) == 1) v.push_back (x); std::fclose (h); } return v; };
        V l = load (argv[1]), r = l; const V dl = load (argv[2]), dr = load (argv[3]);
        plate::Engine e; e.prepare (48000); plate::Params p; p.wheel = 0;
        run (e, l, r, p, 512);
        const double k = rms (dl, 48000) / rms (l, 48000); double worst = 0;
        for (size_t i = 48000; i < l.size(); ++i) worst = std::max ({ worst, std::abs (l[i] * k - dl[i]), std::abs (r[i] * k - dr[i]) });
        check (worst < 2e-3, "largest difference from the demo, one level match", worst);
    }
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const V x = pink ((int) sr * 3); double lo = 99, hi = -99; bool finite = true;
        for (double ring : { 0.0, 0.12, 1.0 }) for (double depth : { 0.0, 0.5, 1.0 }) for (double height : { 0.0, 1.0 })
        {
            plate::Engine e; e.prepare (sr); plate::Params p; p.ring = ring; p.depth = depth; p.height = height;
            V l = x, r = x; run (e, l, r, p, 480);
            const double d = db (std::sqrt ((std::pow (rms (l, (size_t) sr), 2) + std::pow (rms (r, (size_t) sr), 2)) / 2), rms (x, (size_t) sr)); lo = std::min (lo, d); hi = std::max (hi, d);
            for (float v : l) finite = finite && std::isfinite (v);
        }
        std::printf ("%.0f Hz: loudness against the dry signal over 18 settings: %.1f to %.1f dB\n", sr, lo, hi);
        check (finite && lo > -2.0 && hi < 2.0, "loudness stays within 2 dB", std::max (-lo, hi));
    }
    {   // the same sound whatever block size the host uses
        const V x = pink (96000); V a = x, b = x, c = x, d = x; plate::Params p;
        plate::Engine e, f; e.prepare (48000); f.prepare (48000); run (e, a, b, p, 128); run (f, c, d, p, 1024);
        double w = 0; for (size_t i = 0; i < a.size(); ++i) w = std::max (w, (double) std::abs (a[i] - c[i]));
        check (w < 1e-6, "128 and 1024 sample blocks agree", w);
        plate::Engine g; g.prepare (48000); V u = x, v = x; run (g, u, v, p, 37); w = 0; for (size_t i = 0; i < a.size(); ++i) w += std::pow (a[i] - u[i], 2);
        check (std::sqrt (w / (double) a.size()) < 0.02 * rms (a), "37 sample blocks are close (difference / level)", std::sqrt (w / (double) a.size()) / rms (a));
    }
    {   // frozen horns, depth 0: how level is the slice-and-rejoin on its own
        plate::Engine e; e.prepare (48000); plate::Params p; p.depth = 0; p.ring = 0; p.height = 0; p.wheel = 0;
        V l (65536, 0.0f), r; V warm (4096, 0.0f), w2 = warm; run (e, warm, w2, p, 128); l[0] = 1; r = l; run (e, l, r, p, 128);
        double lo = 99, hi = -99; for (double f = 70; f < 11000; f *= 1.03) { double a = 0, b = 0; for (size_t i = 0; i < l.size(); ++i) { a += l[i] * std::cos (2 * plate::pi * f * (double) i / 48000); b += l[i] * std::sin (2 * plate::pi * f * (double) i / 48000); } const double m = 10 * std::log10 (a * a + b * b); lo = std::min (lo, m); hi = std::max (hi, m); }
        std::printf ("depth 0 response, 70 Hz to 11 kHz: %.2f to %.2f dB\n", lo, hi); check (hi - lo < 3.0, "ripple", hi - lo);
    }
    {   // host lock: starting at bar 9 gives the same horn position as playing there from bar 1
        plate::Params p; p.lockL = p.lockR = true; p.speedL = 0.5; p.speedR = 0.25; plate::Engine a, b; a.prepare (48000); b.prepare (48000);
        V x (512, 0.0f), y = x; double t = 0; for (int i = 0; i < 2000; ++i) { p.phaseL = t * 0.5; p.phaseR = t * 0.25; a.process (x.data(), y.data(), 512, p); t += 512 / 48000.0; }
        t -= 512 / 48000.0; p.phaseL = t * 0.5; p.phaseR = t * 0.25; b.process (x.data(), y.data(), 512, p); double w = 0; for (size_t i = 0; i < 4; ++i) w = std::max (w, std::abs (a.horns()[i] - b.horns()[i]));
        check (w < 1e-6, "tempo lock puts the horns in the same place", w);
    }
    {   // silence decays to silence
        plate::Engine e; e.prepare (48000); plate::Params p; p.ring = 1; p.height = 1; V x = pink (48000); x.resize (48000 * 9, 0.0f); V y = x; run (e, x, y, p, 256);
        double pk = 0; for (size_t i = 48000 * 7; i < x.size(); ++i) pk = std::max (pk, (double) std::abs (x[i])); check (pk < 1e-3, "tail is gone 6 s after the sound stops", pk);
    }
    std::printf (bad ? "%d problems\n" : "all good\n", bad); return bad ? 1 : 0;
}
