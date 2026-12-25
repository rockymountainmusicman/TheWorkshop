// Checks the booster circuit without a plugin host. Returns 1 if anything is wrong.
#include "../dsp/StrikerDsp.h"
#include <chrono>
#include <cstdio>
#include <vector>
using namespace striker;
using V = std::vector<double>;
static int bad = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %-66s %.4g\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double db (double r) { return 20.0 * std::log10 (std::max (r, 1.0e-12)); }
static V sine (double sr, double f, double a, double secs) { V x ((size_t) (sr * secs)); for (size_t i = 0; i < x.size(); ++i) x[i] = a * std::sin (2 * pi * f * (double) i / sr); return x; }
static V run (const V& x, const Params& p, double sr, int block = 256) { Engine e; e.prepare (sr, p); V y = x; for (size_t i = 0; i < y.size(); i += (size_t) block) { double* c[1] = { y.data() + i }; e.process (c, 1, (int) std::min ((size_t) block, y.size() - i), p); } return y; }
static double tone (const V& y, double f, double sr) { std::complex<double> s; double w = 0; const size_t n = (size_t) sr / 2, o = y.size() - n; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * pi * (double) i / (double) n); s += h * y[o + i] * std::polar (1.0, -2 * pi * f * (double) i / sr); w += h; } return 2 * std::abs (s) / w; }
static double rms (const V& y) { double s = 0; const size_t o = y.size() / 2; for (size_t i = o; i < y.size(); ++i) s += y[i] * y[i]; return std::sqrt (s / (double) (y.size() - o)); }

int main()
{
    Params p; p.match = false;
    const auto lo = bias (knobOhms (0)), hi = bias (0.0);
    // published simulation of the original: drain 7.2 V to 4.0 V, gain about 0 to almost 40 dB, input about 3.3M falling to 140k
    check (std::abs (lo.vd - 7.2) < 0.15, "drain volts, knob down (7.2)", lo.vd);
    check (std::abs (hi.vd - 4.0) < 0.15, "drain volts, hardwired (4.0)", hi.vd);
    check (std::abs (db (lo.gain)) < 1.0, "gain, knob down, dB (about 0)", db (lo.gain));
    check (db (hi.gain) > 36 && db (hi.gain) < 40, "gain, hardwired, dB (almost 40)", db (hi.gain));
    check (std::abs (lo.inputOhms / 3.3e6 - 1) < 0.05, "input impedance, knob down, ohms (3.3M)", lo.inputOhms);
    check (std::abs (hi.inputOhms / 140e3 - 1) < 0.2, "input impedance, hardwired, ohms (140k)", hi.inputOhms);
    for (double k : { 0.0, 0.25, 0.5, 0.75, 1.0 }) { const auto b = bias (knobOhms (k)); std::printf ("      knob %3.0f %%: %5.1f dB, guitar sees %.0f k\n", k * 100, db (b.gain), b.inputOhms / 1000); }

    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        double worst = 0; for (double f : { 100.0, 1000.0, 5000.0, 10000.0, 15000.0 }) { const double g = db (tone (run (sine (sr, f, 0.0005, 1), p, sr), f, sr) / 0.0005); worst = std::max (worst, std::abs (g - db (bias (knobOhms (0.4)).gain))); }
        check (worst < 0.2, "quiet notes: gain as solved, flat 100 Hz to 15 kHz, dB off", worst);
    }
    for (bool hw : { false, true })
    {   // everything that is not a harmonic of a loud 4186 Hz note is aliasing
        Params q; q.match = false; q.hardwired = hw; q.boost = 0.5; const double sr = 48000, f = 4186; const V y = run (sine (sr, f, 0.3, 1.5), q, sr);
        double alias = 0; for (int k = 6; k < 40; ++k) { double g = std::fmod (k * f, sr); if (g > sr / 2) g = sr - g; if (g > 60 && g < 20000) alias = std::max (alias, tone (y, g, sr)); }
        double naive = 0; V z = sine (sr, f, 0.3, 1.5); const auto b = bias (hw ? 0.0 : knobOhms (0.5)); for (auto& v : z) v = drain (b.vg + v, hw ? 0.0 : knobOhms (0.5));
        for (int k = 6; k < 40; ++k) { double g = std::fmod (k * f, sr); if (g > sr / 2) g = sr - g; if (g > 60 && g < 20000) naive = std::max (naive, tone (z, g, sr)); }
        std::printf ("      %s, loud top C: worst alias %.1f dB, without protection %.1f dB\n", hw ? "hardwired" : "knob half", db (alias / tone (y, f, sr)), db (naive / tone (z, f, sr)));
        check (alias < 0.55 * naive || db (alias / tone (y, f, sr)) < -70, "aliasing is reduced", db (alias / naive));
    }
    double off = 0;
    for (int hw = 0; hw < 2; ++hw) for (double k : { 0.0, 0.3, 0.6, 1.0 }) { Params q; q.boost = k; q.hardwired = hw; const V x = sine (48000, 220, 0.2, 1); off = std::max (off, std::abs (db (rms (run (x, q, 48000)) / rms (x)))); }
    check (off < 1.0, "Match loudness: difference from the input, dB", off);
    {   // flipping the switch while playing lands on the same sound as starting there
        double worst = 0;
        for (bool to : { true, false })
        {
            Engine e; Params q; q.hardwired = ! to; e.prepare (48000, q); V x = sine (48000, 220, 0.2, 4); const V ref = [&] { Params r = q; r.hardwired = to; return run (x, r, 48000); }();
            for (size_t i = 0; i < x.size(); i += 100) { q.hardwired = i < 24000 ? ! to : to; double* c[1] = { x.data() + i }; e.process (c, 1, 100, q); }
            worst = std::max (worst, std::abs (db (rms (x) / rms (ref))));
        }
        check (worst < 0.05, "Hardwired flipped while playing: level against a fresh start, dB", worst);
    }
    for (int pk : { 1, 2 })
    {
        Params q = p; q.hardwired = true; Params r = q; r.pickup = pk; double least = 99, f0 = 0;
        for (double f = 200; f < 9000; f *= 1.12) { const V x = sine (48000, f, 0.0005, 1); const double d = db (tone (run (x, r, 48000), f, 48000) / tone (run (x, q, 48000), f, 48000)); if (d < least) { least = d; f0 = f; } }
        std::printf ("      %s, hardwired: resonance down %.1f dB at %.0f Hz\n", pk == 1 ? "single coil" : "humbucker", -least, f0); check (least < -1 && least > -15, "pickup loading dulls the peak", least);
    }
    {   const V x = sine (48000, 330, 0.4, 0.5); const V a = run (x, p, 48000, 1), b = run (x, p, 48000, 480); double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs (a[i] - b[i])); check (d < 1e-12, "same sound at any block size", d); }
    {   // slam every control on a silent and on a loud input: no blow-up, no thump on silence
        for (double amp : { 0.0, 16.0 })
        {
            Engine e; Params q; q.match = false; e.prepare (48000, q); double top = 0; bool fin = true;
            for (int i = 0; i < 48000 * 3; ++i) { if (i % 4000 == 0) { q.hardwired = (i / 4000) % 3 == 1; q.boost = (i / 4000) % 2; q.pickup = (i / 4000) % 3; } double s = amp * std::sin (i * 0.05), *c[1] = { &s }; e.process (c, 1, 1, q); top = std::max (top, std::abs (s)); fin = fin && std::isfinite (s); }
            check (fin && top < (amp > 0 ? 14 : 2), amp > 0 ? "huge input with controls slamming: highest volt" : "silence with controls slamming: highest thump, V", top);
        }
    }
    {   Params q; q.hardwired = true; q.pickup = 1; const V x = sine (48000, 220, 0.5, 10); const auto t = std::chrono::steady_clock::now(); run (x, q, 48000); const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); check (s < 1, "CPU for one channel, % of real time", s * 10); }
    return bad ? 1 : 0;
}
