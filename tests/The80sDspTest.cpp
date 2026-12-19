// The80s: program table sanity, every program stable, and the main behaviours measured.
#include "E80Vintage.h"
#include <cstdio>
#include <memory>
#include <random>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

using namespace e80;

static std::unique_ptr<Engine> makeEngine (double fs, int program, bool vintageWords = false)
{
    auto e = std::make_unique<Engine>();
    e->prepare (fs, vintageWords);
    e->setProgram (program, true);
    e->setValues (defaults (program));
    return e;
}

static void run (Engine& e, const std::vector<float>& in, std::vector<float>& l, std::vector<float>& r)
{
    l.assign (in.size(), 0.0f); r.assign (in.size(), 0.0f);
    for (size_t i = 0; i < in.size(); i += 256)
    {
        const int n = (int) std::min<size_t> (256, in.size() - i);
        e.process (in.data() + i, l.data() + i, r.data() + i, n);
    }
}

static double rmsDb (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b && i < x.size(); ++i) s += (double) x[i] * x[i];
    return 10.0 * std::log10 (s / std::max<size_t> (1, b - a) + 1e-30);
}

static std::vector<float> sine (double fs, double hz, double seconds, float amp = 0.3f)
{
    std::vector<float> x ((size_t) (fs * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = amp * (float) std::sin (2 * kPi * hz * (double) i / fs);
    return x;
}

int main()
{
    // ---- the table
    const auto& progs = programs();
    CHECK (progs.size() == 30, "30 programs (%zu)", progs.size());
    for (size_t p = 0; p < progs.size(); ++p)
    {
        CHECK (progs[p].params.size() <= 9 && ! progs[p].params.empty(), "program %zu has %zu params", p + 1, progs[p].params.size());
        for (auto& d : progs[p].params)
        {
            if (d.kind == Kind::number)
            {
                CHECK (d.def >= d.min && d.def <= d.max, "%s %s default %.2f outside %.2f..%.2f", progs[p].name.c_str(), d.name.c_str(), d.def, d.min, d.max);
                const double back = d.fromNorm (d.toNorm (d.def));
                CHECK (std::abs (back - d.def) <= d.step * 0.51 + 1e-9, "%s %s round trip %.3f -> %.3f", progs[p].name.c_str(), d.name.c_str(), d.def, back);
            }
            if (d.kind == Kind::choice) CHECK (d.def >= 0 && d.def < d.numChoices(), "%s %s choice default", progs[p].name.c_str(), d.name.c_str());
        }
    }
    CHECK (progs[0].params[4].text (progs[0].params[4].def) == "8.0kHz", "LPF text '%s'", progs[0].params[4].text (progs[0].params[4].def).c_str());
    CHECK (progs[20].params[4].text (25) == "C3", "base key C3 '%s'", progs[20].params[4].text (25).c_str());
    CHECK (baseKeyNote (25) == 60, "C3 is MIDI 60 (%d)", baseKeyNote (25));

    // ---- every program, vintage and clean: bounded, finite, and (mostly) making sound
    std::mt19937 rng (1);
    std::normal_distribution<float> g (0.0f, 0.15f);
    for (double fs : { 31250.0, 48000.0 })
        for (int p = 0; p < 30; ++p)
        {
            auto e = makeEngine (fs, p, fs < 40000);
            std::vector<float> in ((size_t) (fs * 2.5), 0.0f);
            for (size_t i = 0; i < (size_t) (fs * 1.2); ++i) in[i] = g (rng) * (i % (size_t) (fs * 0.3) < fs * 0.15 ? 1.0f : 0.1f);
            std::vector<float> l, r;
            l.assign (in.size(), 0); r.assign (in.size(), 0);
            for (size_t i = 0; i < in.size(); i += 256)
            {
                const size_t t1 = (size_t) (fs * 0.1), t2 = (size_t) (fs * 0.7);
                if (i <= t1 && t1 < i + 256) { e->record(); e->trigger(); e->noteOn (64); }
                if (i <= t2 && t2 < i + 256) { e->play(); e->noteOff (64); }
                const int n = (int) std::min<size_t> (256, in.size() - i);
                e->process (in.data() + i, l.data() + i, r.data() + i, n);
            }
            double peak = 0; bool finite = true;
            for (size_t i = 0; i < l.size(); ++i) { finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]); peak = std::max (peak, (double) std::max (std::abs (l[i]), std::abs (r[i]))); }
            CHECK (finite && peak < 3.0, "%s at %.0f Hz: peak %.2f%s", progs[(size_t) p].name.c_str(), fs, peak, finite ? "" : " (not finite)");
            CHECK (peak > 1e-4, "%s at %.0f Hz is silent", progs[(size_t) p].name.c_str(), fs);
            if (fs > 40000) std::printf ("%2d %-16s peak %.2f\n", p + 1, progs[(size_t) p].name.c_str(), peak);
        }

    const double fs = 48000.0;

    // ---- reverb decay: REV 1 HALL at 2.6 s (energy decay curve, -5 to -25 dB)
    {
        auto e = makeEngine (fs, 0);
        std::vector<float> in ((size_t) (fs * 6), 0.0f); in[100] = 1.0f;
        std::vector<float> l, r; run (*e, in, l, r);
        std::vector<double> edc (l.size());
        double acc = 0; for (size_t i = l.size(); i-- > 0;) { acc += (double) l[i] * l[i] + (double) r[i] * r[i]; edc[i] = acc; }
        int t5 = -1, t25 = -1;
        for (size_t i = 0; i < edc.size(); ++i)
        {
            const double d = 10 * std::log10 (edc[i] / edc[0]);
            if (t5 < 0 && d < -5) t5 = (int) i;
            if (t25 < 0 && d < -25) { t25 = (int) i; break; }
        }
        const double rt = 3.0 * (t25 - t5) / fs;
        std::printf ("hall RT60 measured %.2f s (set 2.6 s)\n", rt);
        CHECK (rt > 1.8 && rt < 3.4, "hall RT60 %.2f", rt);
    }

    // ---- Delay L,R: 100 ms left, 200 ms right
    {
        auto e = makeEngine (fs, 6);
        std::vector<float> in ((size_t) (fs * 0.5), 0.0f); in[0] = 1.0f;
        std::vector<float> l, r; run (*e, in, l, r);
        auto argmax = [] (const std::vector<float>& x) { size_t b = 0; for (size_t i = 1; i < x.size(); ++i) if (std::abs (x[i]) > std::abs (x[b])) b = i; return b; };
        const double tl = argmax (l) / fs * 1000.0, tr = argmax (r) / fs * 1000.0;
        std::printf ("delay L %.1f ms, R %.1f ms\n", tl, tr);
        CHECK (std::abs (tl - 100.0) < 0.2 && std::abs (tr - 200.0) < 0.2, "delay times %.1f / %.1f", tl, tr);
    }

    // ---- Pitch change A: +12 semitones turns 440 Hz into 880 Hz
    {
        auto e = makeEngine (fs, 20);
        auto vals = defaults (20); vals[0] = 12; e->setValues (vals);
        auto in = sine (fs, 440.0, 1.5);
        std::vector<float> l, r; run (*e, in, l, r);
        int crossings = 0;
        for (size_t i = (size_t) (fs * 0.5) + 1; i < l.size(); ++i) if (l[i - 1] < 0 && l[i] >= 0) ++crossings;
        const double hz = crossings / (1.0);
        std::printf ("pitch +12: %.0f Hz (want 880)\n", hz);
        CHECK (std::abs (hz - 880.0) < 880.0 * 0.03, "pitch shift gives %.0f Hz", hz);
    }

    // ---- Parametric EQ: +12 dB at 500 Hz
    {
        auto e = makeEngine (fs, 29);
        auto vals = defaults (29); vals[2] = 12; e->setValues (vals);
        auto in = sine (fs, 500.0, 0.5, 0.1f);
        std::vector<float> l, r; run (*e, in, l, r);
        const double gain = rmsDb (l, (size_t) (fs * 0.25), l.size()) - rmsDb (in, (size_t) (fs * 0.25), in.size());
        std::printf ("PEQ mid +12 dB at 500 Hz: %.2f dB\n", gain);
        CHECK (std::abs (gain - 12.0) < 0.5, "PEQ gain %.2f", gain);
    }

    // ---- Freeze A: record half a second of a tone, then play it back
    {
        auto e = makeEngine (fs, 24);
        auto vals = defaults (24); vals[0] = 0; vals[1] = 0; e->setValues (vals);         // manual, no trigger delay
        auto in = sine (fs, 330.0, 0.6);
        in.resize ((size_t) (fs * 1.4), 0.0f);
        std::vector<float> l (in.size()), r (in.size());
        e->record();
        e->process (in.data(), l.data(), r.data(), (int) (fs * 0.7));
        e->play();
        e->process (in.data() + (size_t) (fs * 0.7), l.data() + (size_t) (fs * 0.7), r.data() + (size_t) (fs * 0.7), (int) (in.size() - (size_t) (fs * 0.7)));
        double err = 0, ref = 0;
        for (size_t i = 0; i < (size_t) (fs * 0.45); ++i) { const double a = l[(size_t) (fs * 0.7) + i], b = in[i]; err += (a - b) * (a - b); ref += b * b; }
        std::printf ("freeze playback error %.1f dB\n", 10 * std::log10 (err / ref + 1e-30));
        CHECK (err < ref * 0.01, "freeze does not play back what was recorded");
    }

    // ---- the vintage converters: flat at 1 kHz, nothing above 12 kHz (PEQ program, flat, as a plain wire)
    {
        auto e = std::make_unique<Engine>();
        VintageIO io;
        io.prepare (48000.0, *e);
        e->setProgram (29, true);
        e->setValues (defaults (29));
        auto pass = [&] (double hz)
        {
            auto in = sine (48000.0, hz, 0.6, 0.25f);
            std::vector<float> l (in.size()), r (in.size());
            io.process (*e, in.data(), l.data(), r.data(), (int) in.size());
            return rmsDb (l, 14400, l.size()) - rmsDb (in, 14400, in.size());
        };
        const double g1 = pass (1000.0), g14 = pass (14000.0), g20 = pass (20000.0);
        std::printf ("vintage converters: 1 kHz %.2f dB, 14 kHz %.1f dB, 20 kHz %.1f dB\n", g1, g14, g20);
        CHECK (std::abs (g1) < 0.5, "1 kHz through the converters %.2f dB", g1);
        CHECK (g14 < -30.0 && g20 < -40.0, "above 12 kHz not removed (%.1f, %.1f)", g14, g20);
    }

    // ---- ADR noise gate: opens on the burst, closes after hold + release
    {
        auto e = makeEngine (fs, 17);
        std::vector<float> in ((size_t) (fs * 1.0), 0.0f);
        for (size_t i = (size_t) (fs * 0.1); i < (size_t) (fs * 0.3); ++i) in[i] = 0.3f * (float) std::sin (i * 0.05);
        std::vector<float> l, r; run (*e, in, l, r);
        const double during = rmsDb (l, (size_t) (fs * 0.12), (size_t) (fs * 0.18)), after = rmsDb (l, (size_t) (fs * 0.5), (size_t) (fs * 0.9));
        std::printf ("noise gate: %.1f dB during, %.1f dB after\n", during, after);
        CHECK (during > -20.0 && after < -100.0, "gate %.1f / %.1f", during, after);
    }

    std::printf (failures == 0 ? "All The80s checks passed\n" : "Some The80s checks failed\n");
    return failures == 0 ? 0 : 1;
}
