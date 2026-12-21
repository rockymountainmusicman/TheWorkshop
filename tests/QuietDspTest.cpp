// Quiet On The Set: exact reconstruction and latency, reduction of learned and adaptive noise, the tone survives,
// Reduction / Low-High limits, Listen to noise, stereo, every sample rate.
#include "QuietDsp.h"
#include <cstdio>
#include <random>
#include <vector>
using namespace quiet;
static int fails = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++fails; }

struct Noise
{
    std::mt19937 rng { 1234 };
    std::normal_distribution<double> d { 0.0, 1.0 };
    double lp = 0.0;
    float next (double amp) { const double w = d (rng); lp = 0.7 * lp + 0.3 * w; return (float) (amp * (0.6 * w + 0.8 * lp)); }   // pinkish
};

// energy of out[i] at a given frequency via correlation (Goertzel-like)
static double toneLevel (const std::vector<float>& x, size_t from, double f, double sr)
{
    double c = 0, s = 0;
    for (size_t i = from; i < x.size(); ++i) { const double ph = 2 * pi * f * (double) i / sr; c += x[i] * std::cos (ph); s += x[i] * std::sin (ph); }
    return 2.0 * std::sqrt (c * c + s * s) / (double) (x.size() - from);
}
static double rms (const std::vector<float>& x, size_t from, size_t to)
{
    double e = 0; for (size_t i = from; i < to; ++i) e += (double) x[i] * x[i];
    return std::sqrt (e / (double) (to - from));
}
static double db (double g) { return 20.0 * std::log10 (g + 1e-30); }

int main()
{
    // 1. with reduction 0 dB the output is the input delayed by exactly the latency, at every sample rate
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Denoiser d; Params p; p.reductionDb = 0.0; d.prepare (sr); d.update (p);
        const int lat = d.latencySamples();
        std::vector<float> x (40000);
        Noise n; for (auto& v : x) v = n.next (0.3);
        double e = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            float l = x[i], r = -x[i];
            d.process (l, r);
            if ((int) i >= lat + 10) e = std::max (e, (double) std::abs (l - x[i - (size_t) lat]) + std::abs (r + x[i - (size_t) lat]));
        }
        if (! (e < 1e-4)) check (false, "transparent at 0 dB reduction", e);
    }
    check (true, "0 dB reduction: output = input delayed by the latency (44.1 / 48 / 96 / 192 kHz)");
    {
        Denoiser d; d.prepare (48000.0);
        check (d.latencySamples() == 2048, "latency 2048 samples at 48 kHz", d.latencySamples());
        d.prepare (96000.0);
        check (d.latencySamples() == 4096, "latency 4096 samples at 96 kHz", d.latencySamples());
    }

    const double sr = 48000.0;
    // 2. learned print: learn 2 s of noise, then noise alone drops by about the Reduction, a 1 kHz tone over it survives
    {
        Denoiser d; Params p; p.reductionDb = 24.0; p.mode = modePrint; d.prepare (sr); d.update (p);
        Noise n;
        d.setLearning (true);
        for (int i = 0; i < (int) sr * 2; ++i) { float l = n.next (0.05), r = n.next (0.05); d.process (l, r); }
        d.setLearning (false);
        for (int i = 0; i < 4096; ++i) { float l = n.next (0.05), r = n.next (0.05); d.process (l, r); }
        check (d.hasPrint(), "a noise print was learned");

        std::vector<float> in, out;
        for (int i = 0; i < (int) sr * 2; ++i) { float l = n.next (0.05), r = n.next (0.05); in.push_back (l); d.process (l, r); out.push_back (l); }
        const double drop = db (rms (out, 48000, out.size()) / rms (in, 48000, in.size()));
        check (drop < -16.0 && drop > -30.0, "noise alone: drops by about the Reduction (dB)", drop);

        std::vector<float> in2, out2;
        for (int i = 0; i < (int) sr * 2; ++i)
        {
            const float tone = (float) (0.3 * std::sin (2 * pi * 1000.0 * i / sr));
            float l = tone + n.next (0.05), r = tone + n.next (0.05);
            in2.push_back (l); d.process (l, r); out2.push_back (l);
        }
        const double tIn = toneLevel (in2, 48000, 1000.0, sr), tOut = toneLevel (out2, 48000, 1000.0, sr);
        check (std::abs (db (tOut / tIn)) < 1.0, "1 kHz tone over the noise keeps its level (dB)", db (tOut / tIn));
        // the noise away from the tone (residual after removing the tone) is well down
        std::vector<float> res (out2.size());
        const double lat = d.latencySamples();
        for (size_t i = 0; i < out2.size(); ++i) res[i] = out2[i] - (float) (0.3 * std::sin (2 * pi * 1000.0 * ((double) i - lat) / sr));
        const double resDb = db (rms (res, 48000, res.size()) / rms (in, 48000, in.size()));
        check (resDb < -10.0, "noise under the tone is reduced (dB)", resDb);
    }

    // 3. adaptive: without any print the noise floor is found and reduced after a few seconds
    {
        Denoiser d; Params p; p.reductionDb = 20.0; p.mode = modeAdaptive; d.prepare (sr); d.update (p);
        Noise n;
        std::vector<float> in, out;
        for (int i = 0; i < (int) sr * 6; ++i) { float l = n.next (0.05), r = n.next (0.05); in.push_back (l); d.process (l, r); out.push_back (l); }
        const double drop = db (rms (out, (size_t) sr * 4, out.size()) / rms (in, (size_t) sr * 4, in.size()));
        check (drop < -12.0, "adaptive: steady noise found and reduced (dB)", drop);
    }

    // 4. the High limit: with highHz = 1 kHz, noise at 8 kHz is not touched
    {
        Denoiser d; Params p; p.reductionDb = 30.0; p.mode = modeAdaptive; p.highHz = 1000.0; d.prepare (sr); d.update (p);
        std::vector<float> in, out;
        for (int i = 0; i < (int) sr * 5; ++i)
        {
            float l = (float) (0.02 * std::sin (2 * pi * 8000.0 * i / sr)), r = l;   // a steady 'noise' tone that adaptive would catch
            in.push_back (l); d.process (l, r); out.push_back (l);
        }
        const double g = db (toneLevel (out, (size_t) sr * 3, 8000.0, sr) / toneLevel (in, (size_t) sr * 3, 8000.0, sr));
        check (std::abs (g) < 0.5, "outside Low-High nothing is reduced (dB)", g);
    }

    // 5. Listen to noise: output + listen output = dry (delayed)
    {
        Params p; p.mode = modeAdaptive; p.reductionDb = 20.0;
        Params q = p; q.listenNoise = true;
        Denoiser a, b; a.prepare (sr); b.prepare (sr); a.update (p); b.update (q);
        Noise n; double e = 0; std::vector<float> x;
        for (int i = 0; i < (int) sr * 2; ++i)
        {
            const float v = n.next (0.1) + (float) (0.2 * std::sin (2 * pi * 440.0 * i / sr));
            x.push_back (v);
            float l1 = v, r1 = v, l2 = v, r2 = v;
            a.process (l1, r1); b.process (l2, r2);
            if (i > 3000) e = std::max (e, (double) std::abs (l1 + l2 - x[(size_t) i - 2048]));
        }
        check (e < 1e-4, "processed + removed noise = the dry signal", e);
    }

    // 6. stereo stays separate when not linked: a tone only on the left does not open the right
    {
        Denoiser d; Params p; p.mode = modeAdaptive; p.reductionDb = 30.0; p.link = false; d.prepare (sr); d.update (p);
        Noise n; std::vector<float> outR, inR;
        for (int i = 0; i < (int) sr * 6; ++i)
        {
            const bool toneOn = (i / 24000) % 2 == 1;
            float l = n.next (0.03) + (toneOn ? (float) (0.3 * std::sin (2 * pi * 2000.0 * i / sr)) : 0.0f);
            float r = n.next (0.03);
            inR.push_back (r); d.process (l, r); outR.push_back (r);
        }
        const double drop = db (rms (outR, (size_t) sr * 4, outR.size()) / rms (inR, (size_t) sr * 4, inR.size()));
        check (drop < -15.0, "unlinked: right side stays reduced while the left plays (dB)", drop);
    }

    // 7. silence and full-scale input stay finite
    {
        Denoiser d; d.prepare (sr);
        bool finite = true;
        for (int i = 0; i < 20000; ++i) { float l = 0, r = 0; d.process (l, r); finite &= std::isfinite (l) && std::isfinite (r); }
        for (int i = 0; i < 20000; ++i) { float l = (i % 2) ? 1.0f : -1.0f, r = l; d.process (l, r); finite &= std::isfinite (l) && std::isfinite (r) && std::abs (l) < 2.0f; }
        check (finite, "silence and full-scale square stay finite and bounded");
    }

    // 8. a print learned at 48 kHz still works at 96 kHz (it is stored by frequency)
    {
        Denoiser a; Params p; p.mode = modePrint; p.reductionDb = 24.0; a.prepare (48000.0); a.update (p);
        Noise n;
        a.setLearning (true);
        for (int i = 0; i < 96000; ++i) { float l = n.next (0.05), r = l; a.process (l, r); }
        a.setLearning (false);
        for (int i = 0; i < 4096; ++i) { float l = 0, r = 0; a.process (l, r); }
        const auto print = a.getPrint();
        // white-ish noise at 96 kHz with the same per-bin power in the shared band: use plain white noise for both
        Denoiser w48, w96; w48.prepare (48000.0); w96.prepare (96000.0); w48.update (p); w96.update (p);
        std::mt19937 rng (7); std::normal_distribution<double> g (0, 0.05);
        w48.setLearning (true);
        for (int i = 0; i < 96000; ++i) { float l = (float) g (rng), r = l; w48.process (l, r); }
        w48.setLearning (false);
        for (int i = 0; i < 4096; ++i) { float l = 0, r = 0; w48.process (l, r); }
        w96.setPrint (w48.getPrint());
        std::vector<float> in, out;
        for (int i = 0; i < 192000; ++i) { float l = (float) g (rng), r = l; in.push_back (l); w96.process (l, r); out.push_back (l); }
        // above 24 kHz the print has no data (it holds its last value), so compare everything: still well down
        const double drop = db (rms (out, 96000, out.size()) / rms (in, 96000, in.size()));
        check (print.valid() && drop < -12.0, "print from 48 kHz reduces the same noise at 96 kHz (dB)", drop);
    }

    std::printf (fails == 0 ? "All Quiet On The Set checks passed\n" : "Some Quiet On The Set checks failed\n");
    return fails == 0 ? 0 : 1;
}
