// TheDarkOne: compression curves, timing, the two-stage release, the transformers and stereo linking.
#include "DarkDsp.h"
#include <cstdio>
#include <memory>
#include <vector>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

using namespace dark;
static const double fs = 96000.0;    // the processor runs it at 2x

static std::unique_ptr<Compressor> make (Settings s)
{
    auto c = std::make_unique<Compressor>();
    c->prepare (fs);
    c->setSettings (s);
    return c;
}

// steady-state output level (dB) of a 1 kHz sine at 'levelDb' (peak, dBFS)
static double outLevel (Compressor& c, double levelDb, double seconds = 3.0, double hz = 1000.0)
{
    const int n = (int) (fs * seconds);
    std::vector<double> l ((size_t) n), r ((size_t) n);
    for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = fromDb (levelDb) * std::sin (2 * kPi * hz * i / fs);
    c.process (l.data(), r.data(), n);
    double pk = 0;
    for (int i = n - (int) (fs * 0.2); i < n; ++i) pk = std::max (pk, std::abs (l[(size_t) i]));
    return toDb (pk);
}

// harmonic amplitude (dB re. the fundamental) of the transformer alone on a sine
static void harmonics (int transformer, double levelDb, double& h2, double& h3)
{
    Settings s; s.optoOn = false; s.discreteOn = false; s.transformer = transformer;
    auto c = make (s);
    const double f = 100.0;
    const int n = (int) (fs * 2.0);
    std::vector<double> l ((size_t) n), r ((size_t) n);
    for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = fromDb (levelDb) * std::sin (2 * kPi * f * i / fs);
    c->process (l.data(), r.data(), n);
    auto amp = [&] (double hz)
    {
        double re = 0, im = 0;
        const int a = (int) fs, b = n;                         // the last second, a whole number of cycles
        for (int i = a; i < b; ++i) { re += l[(size_t) i] * std::cos (2 * kPi * hz * i / fs); im += l[(size_t) i] * std::sin (2 * kPi * hz * i / fs); }
        return std::sqrt (re * re + im * im);
    };
    const double a1 = amp (f);
    h2 = toDb (amp (2 * f) / a1);
    h3 = toDb (amp (3 * f) / a1);
}

int main()
{
    // ---- optical stage: 2:1 well above the knee
    {
        Settings s; s.discreteOn = false; s.optoThresholdDb = -30.0;
        auto c = make (s);
        const double a = outLevel (*c, -12.0), b = outLevel (*c, 0.0);
        std::printf ("opto: 12 dB more in gives %.2f dB more out (2:1 wants 6)\n", b - a);
        CHECK (std::abs ((b - a) - 6.0) < 1.0, "opto slope %.2f", b - a);
    }

    // ---- discrete stage: 4:1
    {
        Settings s; s.optoOn = false; s.discreteThresholdDb = -30.0; s.ratio = 3; s.attack = 2; s.recover = 1;
        auto c = make (s);
        const double a = outLevel (*c, -20.0), b = outLevel (*c, -4.0);
        std::printf ("discrete 4:1: 16 dB more in gives %.2f dB more out (wants 4)\n", b - a);
        CHECK (std::abs ((b - a) - 4.0) < 0.8, "discrete slope %.2f", b - a);
    }

    // ---- discrete attack: 10 ms reaches about 63 % of the final gain reduction in 10 ms
    {
        Settings s; s.optoOn = false; s.discreteThresholdDb = -30.0; s.ratio = 3; s.attack = 4; s.recover = 4;
        auto c = make (s);
        const int n = (int) (fs * 0.3);
        std::vector<double> l ((size_t) n), r ((size_t) n);
        std::vector<float> gr;
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.5 * std::sin (2 * kPi * 1000.0 * i / fs);
        for (int i = 0; i < n; i += 96)
        {
            c->discreteGr.store (0.0f);
            c->process (l.data() + i, r.data() + i, 96);
            gr.push_back (c->discreteGr.load());
        }
        const double final = gr.back(), at10 = gr[(size_t) (0.010 * fs / 96)];
        std::printf ("discrete attack 10 ms: %.1f of %.1f dB after 10 ms (%.0f %%)\n", at10, final, 100 * at10 / final);
        CHECK (at10 / final > 0.5 && at10 / final < 0.8, "attack shape %.2f", at10 / final);
    }

    // ---- optical two-stage release: half comes back fast, the rest slowly (slower after long use)
    {
        Settings s; s.discreteOn = false; s.optoThresholdDb = -40.0;
        auto c = make (s);
        const int n = (int) (fs * 8.0);
        std::vector<double> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = (i < (int) (fs * 4.0) ? 0.5 : 0.0) * std::sin (2 * kPi * 1000.0 * i / fs);
        std::vector<float> gr;
        for (int i = 0; i < n; i += 96) { c->optoGr.store (0.0f); c->process (l.data() + i, r.data() + i, 96); gr.push_back (c->optoGr.load()); }
        auto at = [&] (double t) { return (double) gr[(size_t) (t * fs / 96)]; };
        const double before = at (3.99), fast = at (4.25), slow = at (5.5);
        std::printf ("opto release: %.1f dB, 250 ms later %.1f dB, 1.5 s later %.1f dB\n", before, fast, slow);
        CHECK (fast < before * 0.62 && fast > before * 0.3, "first stage of the release");
        CHECK (slow > before * 0.08, "second stage of the release is not slow");
    }

    // ---- transformers: the low-end lifts
    {
        Settings s; s.optoOn = false; s.discreteOn = false;
        s.transformer = steel; auto c = make (s);
        const double steel40 = c->transformerEqDb (40.0), steel1k = c->transformerEqDb (1000.0);
        s.transformer = iron; c->setSettings (s);
        const double iron110 = c->transformerEqDb (110.0), iron1k = c->transformerEqDb (1000.0);
        s.transformer = nickel; c->setSettings (s);
        const double nick100 = c->transformerEqDb (100.0), nick16k = c->transformerEqDb (16000.0);
        std::printf ("EQ: steel +%.2f dB at 40 Hz, iron +%.2f dB at 110 Hz, nickel %.2f dB at 100 Hz and +%.2f dB at 16 kHz\n", steel40, iron110, nick100, nick16k);
        CHECK (steel40 > 1.0 && std::abs (steel1k) < 0.3, "steel lift");
        CHECK (iron110 > 0.8 && std::abs (iron1k) < 0.3, "iron lift");
        CHECK (std::abs (nick100) < 0.1 && nick16k > 0.4, "nickel");
    }

    // ---- transformers: harmonics at a hot level (-3 dBFS = +15 dBu), 100 Hz
    {
        double n2, n3, i2, i3, s2, s3;
        harmonics (nickel, -3.0, n2, n3);
        harmonics (iron, -3.0, i2, i3);
        harmonics (steel, -3.0, s2, s3);
        std::printf ("harmonics at -3 dBFS, 100 Hz:  nickel 2nd %.1f 3rd %.1f | iron 2nd %.1f 3rd %.1f | steel 2nd %.1f 3rd %.1f dB\n", n2, n3, i2, i3, s2, s3);
        CHECK (n3 < i3 && i3 < s3, "odd harmonics should rise nickel < iron < steel");
        CHECK (i2 > n2 + 20 && i2 > i3, "iron's Class-A stage should add even harmonics");
        CHECK (n3 < -40, "nickel should stay clean (%.1f dB)", n3);
        double q2, q3; harmonics (steel, -30.0, q2, q3);
        CHECK (q3 < s3 - 30, "saturation should grow with level (%.1f at -30 dBFS vs %.1f)", q3, s3);
    }

    // ---- stereo link: a loud left side also turns the right side down; dual mono keeps them apart
    for (int dual = 0; dual < 2; ++dual)
    {
        Settings s; s.optoOn = false; s.discreteThresholdDb = -30.0; s.ratio = 3; s.dualMono = dual == 1;
        auto c = make (s);
        const int n = (int) (fs * 1.0);
        std::vector<double> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = 0.5 * std::sin (2 * kPi * 500.0 * i / fs); r[(size_t) i] = 0.01 * std::sin (2 * kPi * 700.0 * i / fs); }
        c->process (l.data(), r.data(), n);
        double pk = 0; for (int i = n / 2; i < n; ++i) pk = std::max (pk, std::abs (r[(size_t) i]));
        const double change = toDb (pk / 0.01);
        std::printf ("%s: quiet right side changed by %.1f dB\n", dual ? "dual mono" : "stereo", change);
        if (dual) CHECK (std::abs (change) < 0.5, "dual mono should leave the quiet side alone");
        else      CHECK (change < -10.0, "stereo link should turn the quiet side down too");
    }

    // ---- everything at extremes stays finite and bounded
    {
        Settings s; s.optoThresholdDb = -40; s.optoGainDb = 20; s.discreteThresholdDb = -40; s.ratio = 5; s.attack = 0; s.recover = 5;
        s.discreteGainDb = 20; s.transformer = steel; s.inputDb = 12; s.outputDb = 12;
        auto c = make (s);
        const int n = (int) (fs * 1.0);
        std::vector<double> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = std::sin (i * 0.003) * (i % 20000 < 10000 ? 1.0 : 0.001);
        c->process (l.data(), r.data(), n);
        double pk = 0; bool finite = true;
        for (double v : l) { finite = finite && std::isfinite (v); pk = std::max (pk, std::abs (v)); }
        CHECK (finite && pk < 8.0, "extremes peak %.2f", pk);
    }

    std::printf (failures == 0 ? "All TheDarkOne checks passed\n" : "Some TheDarkOne checks failed\n");
    return failures == 0 ? 0 : 1;
}
