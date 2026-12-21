// Oxyde: stability across machines and speeds, latency alignment, head bump moving with speed, wow pitch and drive.
#include "OxydeDsp.h"
#include <cstdio>
#include <vector>
using namespace oxyde;
static int fails = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++fails; }

static double toneGainDb (const Params& p, double f, double ampDb = -24.0)
{
    Tape t; t.prepare (48000.0); t.update (p);
    const double a = std::pow (10.0, ampDb / 20.0);
    double sIn = 0, sOut = 0;
    for (int i = 0; i < 48000; ++i)
    {
        const float x = (float) (a * std::sin (2 * pi * f * i / 48000.0));
        float l = x, r = x;
        t.process (l, r);
        if (i > 24000) { sIn += (double) x * x; sOut += (double) l * l; }
    }
    return 10.0 * std::log10 (sOut / sIn);
}

int main()
{
    // every machine at every speed stays finite and near unity in the mids
    for (int m = 0; m < kNumMachines; ++m)
        for (int s = 0; s < kNumSpeeds; ++s)
        {
            Params p; p.machine = m; p.speed = s; p.wow = p.flutter = 0.0;
            const double g = toneGainDb (p, 1000.0);
            if (! (std::isfinite (g) && std::abs (g) < 3.0)) { check (false, machineName (m), g); }
        }
    check (true, "all machines and speeds: finite, mids within 3 dB");

    // the head bump sits lower at 7.5 ips than at 30 ips
    Params a; a.wow = a.flutter = 0; a.speed = 1; Params b = a; b.speed = 3;
    double bestA = 0, bestB = 0, fA = 0, fB = 0;
    for (double f = 20; f < 300; f *= 1.05)
    {
        const double ga = toneGainDb (a, f), gb = toneGainDb (b, f);
        if (ga > bestA) { bestA = ga; fA = f; }
        if (gb > bestB) { bestB = gb; fB = f; }
    }
    check (fA < fB, "head bump: lower at 7.5 ips than at 30 ips (Hz at 7.5)", fA);

    // slower tape loses more top end
    Params slow; slow.wow = slow.flutter = 0; slow.speed = 0; Params fast = slow; fast.speed = 3;
    check (toneGainDb (slow, 12000.0) < toneGainDb (fast, 12000.0) - 3.0, "3.75 ips darker than 30 ips at 12 kHz", toneGainDb (slow, 12000.0));

    // mix 0 is the dry signal delayed by the reported latency
    {
        Params p; p.mix = 0.0;
        Tape t; t.prepare (48000.0); t.update (p);
        const int lat = t.latencySamples();
        std::vector<float> x (4000);
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) std::sin (0.01 * (double) i);
        double e = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            float l = x[i], r = x[i];
            t.process (l, r);
            if ((int) i >= lat) e = std::max (e, (double) std::abs (l - x[i - (size_t) lat]));
        }
        check (e < 1e-6 && lat == 192, "dry path lined up with the 4 ms latency", e);
    }

    // drive adds harmonics: more drive, more distortion of a 200 Hz tone (auto gain keeps the level)
    {
        auto thd = [] (double drive)
        {
            Params p; p.driveDb = drive; p.wow = p.flutter = 0; p.machine = 3;
            Tape t; t.prepare (48000.0); t.update (p);
            double h1c = 0, h1s = 0, h3c = 0, h3s = 0;
            for (int i = 0; i < 48000; ++i)
            {
                const double ph = 2 * pi * 200.0 * i / 48000.0;
                float l = (float) (0.5 * std::sin (ph)), r = l;
                t.process (l, r);
                if (i >= 24000) { h1c += l * std::cos (ph); h1s += l * std::sin (ph); h3c += l * std::cos (3 * ph); h3s += l * std::sin (3 * ph); }
            }
            return std::sqrt (h3c * h3c + h3s * h3s) / std::sqrt (h1c * h1c + h1s * h1s);
        };
        const double t0 = thd (0.0), t12 = thd (12.0);
        check (t12 > t0 * 2.0, "drive raises the third harmonic", t12);
    }

    // reset() puts the hiss and drift generator back, so a render repeats exactly after a reset
    {
        Params p; p.hiss = 1.0; p.wow = p.flutter = 1.0;
        Tape t; t.prepare (48000.0); t.update (p);
        auto run = [&t] (unsigned seed)
        {
            std::vector<float> out;
            unsigned s = seed;
            for (int i = 0; i < 24000; ++i)
            {
                s = s * 1103515245u + 12345u;
                float l = 0.1f * ((float) (s >> 9) / 4194304.0f - 1.0f), r = l;
                t.process (l, r); out.push_back (l); out.push_back (r);
            }
            return out;
        };
        const auto first = run (1);
        run (7);          // leave state behind
        t.reset();
        const auto again = run (1);
        check (first == again, "reset: the same input renders bit-identically again");
    }

    std::printf (fails == 0 ? "All Oxyde checks passed\n" : "Some Oxyde checks failed\n");
    return fails == 0 ? 0 : 1;
}
