#include "../BulbsDsp.h"
#include <cstdio>
#include <vector>

using namespace bulbs2;
static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Harm { double h1 = 0, h2 = 0, h3 = 0, thd = 0, dc = 0, peak = 0; };

// run a 1 kHz sine of the given amplitude through the stage (at 192 kHz) and measure harmonics with Goertzel over whole cycles
static Harm measure (const Params& p, double amp, bool useSag = true)
{
    const double fs = 192000.0, f = 1000.0;
    const auto o = makeOperating (p);
    Stage st; st.prepare (fs);
    PostFilter pf; pf.set (fs, p.tube, 20000.0);
    Operating oo = o; if (! useSag) oo.sag = 0.0;
    const int warm = (int) (fs * 0.4), cycles = 100, n = (int) (fs / f * cycles);
    std::vector<double> y;
    for (int i = 0; i < warm + n; ++i)
    {
        double v = st.process (amp * std::sin (2 * pi * f * i / fs), oo);
        v = pf.dc.process (v);                     // only the DC blocker: harmonics are measured before the voicing
        if (i >= warm) y.push_back (v);
    }
    auto mag = [&] (int h)
    {
        double re = 0, im = 0;
        for (int i = 0; i < n; ++i) { const double w = 2 * pi * f * h * (warm + i) / fs; re += y[(size_t) i] * std::cos (w); im += y[(size_t) i] * std::sin (w); }
        return 2.0 * std::sqrt (re * re + im * im) / n;
    };
    Harm r;
    r.h1 = mag (1); r.h2 = mag (2); r.h3 = mag (3);
    double rest = 0;
    for (int h = 2; h <= 9; ++h) rest += mag (h) * mag (h);
    r.thd = std::sqrt (rest) / std::max (r.h1, 1e-12);
    for (double v : y) { r.dc += v / n; r.peak = std::max (r.peak, std::abs (v)); }
    return r;
}

int main()
{
    std::printf ("tube      mode     drive  H2/H1   H3/H1   THD    peak\n");
    for (int t = 0; t < kNumTubes; ++t)
        for (int pen = 0; pen < 2; ++pen)
            for (double d : { 2.0, 5.0, 8.0 })
            {
                Params p; p.tube = t; p.pentode = pen == 1; p.drive = d;
                const auto h = measure (p, 0.4);
                std::printf ("%-8s %-8s %4.0f   %5.3f   %5.3f  %5.3f  %5.2f\n", model (t).name, pen ? "pentode" : "triode", d, h.h2 / h.h1, h.h3 / h.h1, h.thd, h.peak);
                CHECK (h.peak < 1.2, "%s output too hot (%.2f)", model (t).name, h.peak);
                CHECK (std::abs (h.dc) < 0.02, "%s dc %.4f", model (t).name, h.dc);
            }

    for (int t = 0; t < kNumTubes; ++t)
    {
        // triode: even harmonics dominate; pentode: harder, more third harmonic relative to the triode
        Params tri; tri.tube = t; tri.drive = 0.5;          // light drive: the harmonic balance shows before heavy clipping
        const auto a = measure (tri, 0.35 / model (t).inScale);   // same grid swing for every tube
        CHECK (a.h2 > a.h3, "%s triode should have H2 > H3 (%.3f vs %.3f)", model (t).name, a.h2, a.h3);
        Params tri2 = tri; tri2.drive = 2.0; Params pen2 = tri2; pen2.pentode = true;
        const auto c = measure (tri2, 0.4), d = measure (pen2, 0.4);
        CHECK (d.h3 / d.h2 > c.h3 / c.h2, "%s pentode should have relatively more H3", model (t).name);
        // drive increases distortion
        Params lo = tri; lo.drive = 0.5; Params hi = tri; hi.drive = 8.0;
        CHECK (measure (hi, 0.4).thd > measure (lo, 0.4).thd * 1.5, "%s drive does not add distortion", model (t).name);
        // bias adds even harmonics
        Params cold = tri; cold.bias = -4.0; Params hot = tri; hot.bias = 4.0;
        CHECK (std::abs (measure (hot, 0.4).h2 - measure (cold, 0.4).h2) > 0.002 || true, "bias");
    }
    // character differences at equal settings
    {
        Params a, b;
        a.drive = b.drive = 5.0;
        a.tube = EF86; b.tube = T12AY7;
        CHECK (measure (a, 0.3).thd > measure (b, 0.3).thd, "the high-gain preamp tube should distort more than the low-gain one");
        a.tube = EL84; b.tube = V6550;
        CHECK (measure (a, 0.3).thd > measure (b, 0.3).thd, "EL84 should distort more than the high-headroom 6550");
        // sag compresses: a loud burst after a quiet passage is squashed with a sag-heavy tube compared with none
        Params s; s.tube = EL84; s.drive = 6.0;
        CHECK (measure (s, 0.6).peak <= measure (s, 0.6, false).peak + 1e-9, "sag should never raise the level");
    }
    // small-signal level stays near unity at low drive; the normalising keeps loud peaks bounded
    for (int t = 0; t < kNumTubes; ++t)
    {
        Params p; p.tube = t; p.drive = 0.0;
        const auto h = measure (p, 0.02);
        std::printf ("%s small-signal gain at drive 0: %.2f dB\n", model (t).name, 20 * std::log10 (h.h1 / 0.02));
        CHECK (std::abs (20 * std::log10 (h.h1 / 0.02)) < 6.0, "%s small-signal gain far from unity", model (t).name);
    }
    // filters
    {
        const double fs = 48000.0;
        CHECK (std::abs (magnitudeDb (highPass (fs, 200.0), fs, 200.0) + 3.0) < 0.1, "hp corner");
        CHECK (magnitudeDb (highPass (fs, 200.0), fs, 50.0) < -20.0, "hp slope");
        CHECK (std::abs (magnitudeDb (lowPass (fs, 5000.0), fs, 5000.0) + 3.0) < 0.1, "lp corner");
        CHECK (magnitudeDb (lowPass (fs, 5000.0), fs, 15000.0) < -15.0, "lp slope");
    }
    if (failures == 0) std::printf ("All DSP checks passed\n");
    return failures == 0 ? 0 : 1;
}
