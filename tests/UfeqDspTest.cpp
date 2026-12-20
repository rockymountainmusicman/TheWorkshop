// uFEQ: transparency, bell gain at the centre, slopes, mid / side isolation and the curve matching the audio.
#include "UfeqDsp.h"
#include <cstdio>
#include <vector>
using namespace ufeq;
static int fails = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++fails; }

static void measure (Equalizer& eq, double f, double ampL, double ampR, double& gl, double& gr)
{
    double il = 0, ir = 0, ol = 0, orr = 0;
    for (int i = 0; i < 48000; ++i)
    {
        const float xl = (float) (ampL * std::sin (2 * pi * f * i / 48000.0)), xr = (float) (ampR * std::sin (2 * pi * f * i / 48000.0));
        float l = xl, r = xr;
        eq.process (l, r);
        if (i > 24000) { il += (double) xl * xl; ir += (double) xr * xr; ol += (double) l * l; orr += (double) r * r; }
    }
    gl = 10 * std::log10 ((ol + 1e-30) / (il + 1e-30)); gr = 10 * std::log10 ((orr + 1e-30) / (ir + 1e-30));
}

int main()
{
    const double fs = 48000.0;
    {
        Equalizer eq; eq.prepare (fs);
        float l = 0.3f, r = -0.2f; eq.process (l, r);
        check (l == 0.3f && r == -0.2f, "all bands off: bit-transparent");
    }
    {
        Band b; b.on = true; b.freq = 1000; b.gainDb = 6; b.q = 1.0;
        Equalizer eq; eq.prepare (fs); eq.setBand (3, b);
        double gl, gr; measure (eq, 1000, 0.2, 0.2, gl, gr);
        check (std::abs (gl - 6.0) < 0.05, "bell +6 dB at its centre", gl);
        check (std::abs (responseDb (eq.bandDesign (3), fs, 1000) - gl) < 0.05, "curve matches the audio");
    }
    {
        Band b; b.on = true; b.type = highPass; b.freq = 1000; b.slope = 3; b.q = 0.7071;   // 24 dB / oct
        const auto d = design (b, fs);
        const double at = responseDb (d, fs, 1000), oct = responseDb (d, fs, 500), two = responseDb (d, fs, 250);
        check (std::abs (at + 3.01) < 0.1, "24 dB/oct high pass: -3 dB at the corner", at);
        check (std::abs ((oct - two) - 24.0) < 1.5, "24 dB/oct high pass: slope per octave", oct - two);
        Band lp = b; lp.type = lowPass; lp.slope = 5;                                       // 48 dB / oct
        lp.freq = 250; check (std::abs (responseDb (design (lp, fs), fs, 1000) - responseDb (design (lp, fs), fs, 2000) - 48.0) < 3.0, "48 dB/oct low pass", responseDb (design (lp, fs), fs, 1000) - responseDb (design (lp, fs), fs, 2000));
        Band one = b; one.slope = 0;
        check (std::abs (responseDb (design (one, fs), fs, 1000) + 3.01) < 0.1, "6 dB/oct: -3 dB at the corner");
    }
    {
        // a side-only cut leaves a mono signal untouched; a mid-only cut leaves a pure side signal untouched
        Band b; b.on = true; b.freq = 800; b.gainDb = -12; b.channel = side;
        Equalizer eq; eq.prepare (fs); eq.setBand (0, b);
        double gl, gr; measure (eq, 800, 0.2, 0.2, gl, gr);
        check (std::abs (gl) < 0.01 && std::abs (gr) < 0.01, "side band: mono untouched", gl);
        Band m = b; m.channel = mid;
        Equalizer e2; e2.prepare (fs); e2.setBand (0, m);
        measure (e2, 800, 0.2, -0.2, gl, gr);
        check (std::abs (gl) < 0.01 && std::abs (gr) < 0.01, "mid band: pure side untouched", gl);
        measure (e2, 800, 0.2, 0.2, gl, gr);
        check (std::abs (gl + 12.0) < 0.1, "mid band cuts the mono signal", gl);
        Band lb = b; lb.channel = left;
        Equalizer e3; e3.prepare (fs); e3.setBand (0, lb);
        measure (e3, 800, 0.2, 0.2, gl, gr);
        check (std::abs (gl + 12.0) < 0.1 && std::abs (gr) < 0.01, "left band only touches the left", gr);
    }
    {
        Band t; t.on = true; t.type = tilt; t.freq = 1000; t.gainDb = 6; t.q = 0.7071;
        const auto d = design (t, fs);
        check (responseDb (d, fs, 20000) > 2.5 && responseDb (d, fs, 30) < -2.5 && std::abs (responseDb (d, fs, 1000)) < 0.5, "tilt seesaws around its frequency");
        Band n; n.on = true; n.type = notch; n.freq = 1000; n.q = 4;
        check (responseDb (design (n, fs), fs, 1000) < -60, "notch");
        Band ab; ab.on = true; ab.type = analogBell; ab.freq = 1000; ab.gainDb = 12;
        Band bb = ab; bb.type = bell;
        check (responseDb (design (ab, fs), fs, 1500) < responseDb (design (bb, fs), fs, 1500), "analog bell narrows when pushed");
    }
    {
        // all 32 bands on at once stay stable
        Equalizer eq; eq.prepare (fs);
        for (int i = 0; i < kNumBands; ++i) { Band b; b.on = true; b.type = i % kNumTypes; b.freq = defaultFreq (i); b.gainDb = (i % 2 ? 4 : -4); b.q = 2; b.channel = i % kNumChannels; eq.setBand (i, b); }
        double gl, gr; measure (eq, 440, 0.1, 0.05, gl, gr);
        check (std::isfinite (gl) && std::isfinite (gr), "32 bands of every type and channel: stable", gl);
    }
    std::printf (fails == 0 ? "All uFEQ checks passed\n" : "Some uFEQ checks failed\n");
    return fails == 0 ? 0 : 1;
}
