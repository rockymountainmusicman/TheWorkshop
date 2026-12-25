// JUCE-free sanity checks for The Horseman circuit model.
#include "../dsp/GoldCircuit.h"
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } } while (0)

static double tone (const std::vector<double>& x, double f, double fs)
{
    double re = 0, im = 0;
    for (size_t n = 0; n < x.size(); ++n)
    {
        const double w = 2.0 * gold::pi * f * (double) n / fs;
        re += x[n] * std::cos (w);
        im -= x[n] * std::sin (w);
    }
    return std::sqrt (re * re + im * im) * 2.0 / (double) x.size();
}

static std::vector<double> run (gold::ChannelParams p, double f, double amp, double fs)
{
    gold::GoldChannel ch;
    ch.setTarget (p);
    ch.prepare (fs);
    const int n = (int) fs;
    std::vector<double> out;
    for (int i = 0; i < n; ++i)
    {
        if (i % 64 == 0) ch.updateCoefficients();
        const double y = ch.process (amp * std::sin (2 * gold::pi * f * i / fs));
        if (i >= n / 2) out.push_back (y);
    }
    return out;
}

static double peakOf (const std::vector<double>& v)
{
    double p = 0; for (double x : v) p = std::max (p, std::abs (x)); return p;
}

int main()
{
    const double fs = 192000.0;

    // 1. Gain stage: 1 + 422k / 117k = 4.6x at minimum; at maximum 25.8x at DC, more in the mids, rolling off above
    {
        const auto lo = gold::gainStageCoeffs (0.0, fs);
        const auto hi = gold::gainStageCoeffs (1.0, fs);
        const double gLo = gold::biquadMagnitude (lo, 1.0, fs), gMid = gold::biquadMagnitude (lo, 400.0, fs);
        const double gHi = gold::biquadMagnitude (hi, 1.0, fs), gPeak = gold::biquadMagnitude (hi, 1000.0, fs);
        std::printf ("gain stage: min=%.2f (400 Hz %.2f)  max=%.1f (1 kHz %.1f)\n", gLo, gMid, gHi, gPeak);
        CHECK (std::abs (gLo - 4.61) < 0.05, "min gain 4.6x at DC");
        CHECK (gMid < 6.0, "min gain stays low in the mids");
        CHECK (std::abs (gHi - 25.8) < 0.3, "max gain 25.8x at DC");
        CHECK (gPeak > 50.0, "max gain above 50x (34 dB) in the mids");
        CHECK (gold::biquadMagnitude (hi, 10000.0, fs) < gPeak / 2.0, "gain stage rolls off at high frequencies");
    }

    // 2. Germanium clipper: soft knee ~0.3 V, bounded, monotonic
    {
        gold::DiodeClipper d;
        double prev = -10; bool mono = true; double peak = 0;
        for (double v = -5; v <= 5; v += 0.01)
        {
            const double y = d.process (v);
            if (y < prev - 1e-6) mono = false;
            prev = y; peak = std::max (peak, std::abs (y));
        }
        CHECK (mono, "clipper monotonic");
        CHECK (peak < 0.6, "clipper bounded below 0.6 V");
        d.reset();
        const double y = d.process (1.0);
        std::printf ("clipper(1 V) = %.3f\n", y);
        CHECK (y > 0.15 && y < 0.45, "germanium forward drop 0.15..0.45 V");
    }

    // 3. Treble shelf: -8 dB to +17 dB, +3 dB halfway, unity at low frequencies
    {
        auto dB = [fs] (double knob, double f) { return 20.0 * std::log10 (gold::biquadMagnitude (gold::trebleCoeffs (knob, fs), f, fs)); };
        CHECK (std::abs (dB (0.0, 20000) + 7.8) < 0.5, "treble cut about -8 dB");
        CHECK (std::abs (dB (0.5, 20000) - 3.0) < 0.5, "treble halfway about +3 dB");
        CHECK (std::abs (dB (1.0, 20000) - 17.2) < 0.5, "treble boost about +17 dB");
        CHECK (std::abs (dB (1.0, 20)) < 0.1, "treble unity at low frequencies");
    }

    // 3b. The whole circuit, small signal, against a separate nodal solution of the published schematic (the diodes at
    // rest included). dB from input volts to the summed output, before the level control.
    {
        struct Point { double gain, treble, dB[5]; };       // 100 Hz, 400 Hz, 1 kHz, 3 kHz, 8 kHz
        const double hz[] { 100, 400, 1000, 3000, 8000 };
        const Point points[] { { 0, 0.5, { 14.36, 14.13, 14.46, 14.59, 10.66 } },
                               { 0.2, 0, { 16.87, 20.04, 17.78, 7.66, -2.35 } },
                               { 0.5, 0.5, { 19.35, 25.70, 27.25, 19.63, 7.97 } },
                               { 1, 1, { 30.19, 45.83, 54.87, 51.62, 38.68 } } };
        for (const auto& pt : points)
        {
            gold::ChannelParams p; p.gain = pt.gain; p.treble = pt.treble; p.volume = 1.0;
            for (int k = 0; k < 5; ++k)
            {
                const double a = 1.0e-6, y = tone (run (p, hz[k], a, fs), hz[k], fs) / (a * gold::parts::inputVolts * 0.3);
                const double err = 20.0 * std::log10 (y) - pt.dB[k];
                if (std::abs (err) > 0.4) std::printf ("gain %.1f treble %.1f %.0f Hz: off by %.2f dB\n", pt.gain, pt.treble, hz[k], err);
                CHECK (std::abs (err) < 0.4, "matches the schematic");
            }
        }
    }

    // 3c. At zero gain nothing reaches the diodes, so even a loud note stays clean; and it is close to flat
    {
        gold::ChannelParams p; p.gain = 0.0; p.volume = 0.5;
        const auto y = run (p, 200.0, 0.5, fs);
        CHECK (tone (y, 600.0, fs) < 0.002 * tone (y, 200.0, fs), "gain at zero is clean");
    }

    // 4. Whole channel
    {
        gold::ChannelParams p;
        p.volume = 1.0;

        // more gain -> more harmonic content (3rd harmonic relative to fundamental)
        p.gain = 0.1; const auto a = run (p, 192.0, 0.1, fs);
        p.gain = 0.9; const auto b = run (p, 192.0, 0.1, fs);
        const double ra = tone (a, 576.0, fs) / tone (a, 192.0, fs);
        const double rb = tone (b, 576.0, fs) / tone (b, 192.0, fs);
        std::printf ("3rd/1st  gain0.1=%.3f  gain0.9=%.3f   peaks %.3f %.3f\n", ra, rb, peakOf (a), peakOf (b));
        CHECK (rb > ra, "more gain -> more distortion");
        CHECK (peakOf (a) > 0.02 && peakOf (b) > 0.02, "audible output level");

        // silence in -> silence out, finite and bounded with a hot input
        p.gain = 1.0;
        CHECK (peakOf (run (p, 192.0, 0.0, fs)) < 1e-6, "silence stays silent");
        const auto h = run (p, 192.0, 1.0, fs);
        bool finite = true; for (double v : h) finite = finite && std::isfinite (v);
        std::printf ("hot input peak = %.3f\n", peakOf (h));
        CHECK (finite && peakOf (h) < 3.0, "bounded with hot input");

        // volume scales output
        p.gain = 0.5; p.volume = 0.5; const auto q = run (p, 192.0, 0.2, fs);
        p.volume = 1.0;               const auto r = run (p, 192.0, 0.2, fs);
        CHECK (peakOf (r) > 2.5 * peakOf (q), "volume taper: full is >2.5x half");

        // bypass passes input at unity
        p.active = false;
        const auto byp = run (p, 192.0, 0.3, fs);
        CHECK (std::abs (tone (byp, 192.0, fs) - 0.3) < 0.01, "bypass passes input at unity");
    }

    // 5. Diode choices
    {
        // each pair clips where its diodes conduct, and both sides of an uneven pair keep their own level
        const double expected[] { 0.33, 0.29, 0.65, 1.75, 3.3 };
        for (int a = 0; a < gold::numDiodes; ++a)
            for (int b = 0; b < gold::numDiodes; ++b)
            {
                const auto& c = gold::clipperBank().table[(size_t) gold::pairIndex (a, b)];
                CHECK (std::abs (c.f (4.5) - expected[a]) < 0.03 * expected[a] + 0.01, "side A clips at its diode's level");
                CHECK (std::abs (c.f (-4.5) + expected[b]) < 0.03 * expected[b] + 0.01, "side B clips at its diode's level");
                double prev = c.f (-6.0); bool mono = true;
                for (double v = -6.0; v <= 6.0; v += 0.01) { mono = mono && c.f (v) >= prev; prev = c.f (v); }
                CHECK (mono, "diode curve monotonic");
            }

        gold::ChannelParams p; p.gain = 0.7; p.volume = 0.6;
        const auto even = run (p, 192.0, 0.2, fs);
        p.diodeB = gold::silicon;
        const auto uneven = run (p, 192.0, 0.2, fs);
        CHECK (tone (uneven, 384.0, fs) > 0.02 * tone (uneven, 192.0, fs), "an uneven pair adds the 2nd harmonic");
        CHECK (tone (even, 384.0, fs) < 1.0e-4 * tone (even, 192.0, fs), "an even pair does not");
        double dc = 0; for (double v : uneven) dc += v / (double) uneven.size();
        CHECK (std::abs (dc) < 0.002, "an uneven pair leaves no DC");

        // changing diodes while playing: no click (the largest step between samples stays that of the wave itself)
        for (int to = 1; to < gold::numPairs; ++to)
        {
            gold::GoldChannel ch; gold::ChannelParams q; q.gain = 0.6; q.volume = 0.6; ch.setTarget (q); ch.prepare (48000.0);
            double prev = 0, before = 0, during = 0;
            for (int i = 0; i < 24000; ++i)
            {
                if (i == 12000) { q.diodeA = to / gold::numDiodes; q.diodeB = to % gold::numDiodes; ch.setTarget (q); }
                if (i % 16 == 0) ch.updateCoefficients();
                const double y = ch.process (0.2 * std::sin (2 * gold::pi * 192.0 * i / 48000.0)), step = std::abs (y - prev);
                prev = y;
                if (i > 6000 && i < 12000) before = std::max (before, step);
                if (i >= 12000) during = std::max (during, step);
                CHECK (std::isfinite (y), "finite while the diodes change");
            }
            CHECK (during < 2.5 * before, "no click when the diodes change");
        }
    }

    std::printf (failures ? "%d FAILURES\n" : "All DSP tests passed\n", failures);
    return failures ? 1 : 0;
}
