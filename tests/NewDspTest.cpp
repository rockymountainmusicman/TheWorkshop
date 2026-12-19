#include <cstdio>
#include <cstdlib>
#include <random>
#include "dsp/InputGate.h"
#include "tuner/dsp/TunerDsp.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static std::vector<float> tone (double f, double sr, int n, int harmonics, double phase = 0.0)
{
    std::vector<float> v ((size_t) n, 0.0f);
    for (int h = 1; h <= harmonics; ++h)
        for (int i = 0; i < n; ++i)
            v[(size_t) i] += (float) (0.3 / h * std::sin (6.283185307179586 * f * h * i / sr + phase));
    return v;
}

int main()
{
    // ---- tuner: sines and harmonic-rich tones against several reference pitches
    const double rates[] = { 44100.0, 48000.0, 96000.0 };
    const float refs[] = { 430.0f, 432.0f, 436.0f, 440.0f, 444.0f };
    float worst = 0.0f;
    for (double sr : rates)
        for (float ref : refs)
        {
            // A4 of this reference, and an E2 / G3 / E4 / high E (24th fret) at equal temperament from this reference
            const int semis[] = { 0, -29, -14, -5, 15 };
            const int harm[]  = { 1, 6, 4, 3, 1 };
            for (int k = 0; k < 5; ++k)
            {
                const double f = ref * std::pow (2.0, semis[k] / 12.0);
                auto x = tone (f, sr, 8192, harm[k], 0.3);
                auto p = tunefx::detectPitch (x.data(), (int) x.size(), sr);
                CHECK (p.valid, "no pitch for %.2f Hz at %.0f", f, sr);
                if (! p.valid) continue;
                auto nt = tunefx::noteFromFrequency (p.freq, ref);
                worst = std::max (worst, std::abs (nt.cents));
                CHECK (std::abs (nt.cents) < 3.0f, "%.2f Hz (ref %.0f, sr %.0f): detected %.3f Hz, %.2f cents", f, ref, sr, p.freq, nt.cents);
                CHECK (nt.midi == 69 + semis[k], "wrong note for %.2f Hz: midi %d", f, nt.midi);
            }
        }
    std::printf ("tuner worst error %.2f cents\n", worst);

    // known offsets: 442 Hz against A = 440 is +7.85 cents; the same 442 Hz against A = 442 is 0
    {
        auto x = tone (442.0, 48000.0, 8192, 1);
        auto p = tunefx::detectPitch (x.data(), 8192, 48000.0);
        CHECK (p.valid, "442 no pitch");
        CHECK (std::abs (tunefx::noteFromFrequency (p.freq, 440.0f).cents - 7.85f) < 1.5f, "442 vs 440 cents %.2f", tunefx::noteFromFrequency (p.freq, 440.0f).cents);
        CHECK (std::abs (tunefx::noteFromFrequency (p.freq, 442.0f).cents) < 1.5f, "442 vs 442");
        auto nt = tunefx::noteFromFrequency (261.63f, 440.0f);
        CHECK (nt.index == 0 && nt.octave == 4, "C4 naming %s%d", tunefx::noteName (nt.index), nt.octave);
        nt = tunefx::noteFromFrequency (82.41f, 440.0f);
        CHECK (nt.index == 4 && nt.octave == 2, "E2 naming %s%d", tunefx::noteName (nt.index), nt.octave);
    }
    // silence and noise give no pitch
    {
        std::vector<float> z (8192, 0.0f);
        CHECK (! tunefx::detectPitch (z.data(), 8192, 48000.0).valid, "silence detected a pitch");
        std::mt19937 rng (7); std::uniform_real_distribution<float> u (-0.3f, 0.3f);
        for (auto& s : z) s = u (rng);
        CHECK (! tunefx::detectPitch (z.data(), 8192, 48000.0).valid, "white noise detected a pitch");
    }

    // ---- gate
    {
        const double sr = 48000.0;
        wsgate::InputGate g; g.prepare (sr); g.setParams (-50.0f, 40.0f, 120.0f);
        std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        const int n = (int) (sr * 3);
        std::vector<float> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const float hiss = 0.001f * u (rng);                                    // about -63 dB peak
            const bool burst = i > sr * 1.0 && i < sr * 1.5;                        // a 0.5 s note at about -14 dB
            const float note = burst ? 0.2f * (float) std::sin (6.2831853 * 196.0 * i / sr) : 0.0f;
            l[(size_t) i] = hiss + note; r[(size_t) i] = l[(size_t) i];
        }
        auto lo = l;
        for (int i = 0; i < n; i += 64) g.process (l.data() + i, r.data() + i, std::min (64, n - i));
        auto peak = [&] (const std::vector<float>& v, double t0, double t1)
        { float m = 0; for (int i = (int) (t0 * sr); i < (int) (t1 * sr); ++i) m = std::max (m, std::abs (v[(size_t) i])); return m; };
        const float hissBefore = peak (l, 0.2, 0.9), hissRaw = peak (lo, 0.2, 0.9);
        CHECK (hissBefore < hissRaw * 0.003f, "closed gate left hiss: %.5f of %.5f", hissBefore, hissRaw);
        CHECK (peak (l, 1.02, 1.45) > 0.19f && peak (l, 1.02, 1.45) < 0.21f, "open gate changed the note level: %.4f", peak (l, 1.02, 1.45));
        CHECK (peak (l, 1.0, 1.003) > 0.05f, "gate too slow to open: %.4f within 3 ms", peak (l, 1.0, 1.003));
        CHECK (peak (l, 2.2, 3.0) < 0.0001f, "gate did not close after the note: %.5f", peak (l, 2.2, 3.0));
        // after the note the detector tail plus hold keeps the gate open for a moment (so a decaying note is not chopped), then it closes
        CHECK (peak (l, 1.52, 1.60) > 0.0007f, "gate closed too soon after the note: %.5f", peak (l, 1.52, 1.60));
        std::printf ("gate: hiss %.5f -> %.6f, note %.3f\n", hissRaw, hissBefore, peak (l, 1.02, 1.45));
    }

    if (failures == 0) std::printf ("All new DSP checks passed\n");
    return failures == 0 ? 0 : 1;
}
