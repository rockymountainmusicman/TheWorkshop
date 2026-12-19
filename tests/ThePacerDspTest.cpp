// ThePacer: pan laws, motion, tempo lock, the rotation table's Doppler, opto lag, the trigger counter, stability.
#include "PacerDsp.h"
#include <cstdio>
#include <memory>
#include <random>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

using namespace pacer;
static const double fs = 48000.0;

static std::unique_ptr<Pacer> make (Settings s)
{
    auto p = std::make_unique<Pacer>();
    p->prepare (fs);
    p->setSettings (s);
    return p;
}

static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double e = 0; for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i];
    return std::sqrt (e / (double) (b - a));
}

int main()
{
    // ---- pan laws: unity in the centre, the hard side +3 / +4.5 / +6 dB
    for (int law = 0; law < 3; ++law)
    {
        double gl, gr;
        Pacer::gains (0.0, law, gl, gr);
        CHECK (std::abs (gl - 1.0) < 1e-9 && std::abs (gr - 1.0) < 1e-9, "law %d centre", law);
        Pacer::gains (-1.0, law, gl, gr);
        const double want = law == 0 ? 3.0103 : law == 1 ? 4.5154 : 6.0206;
        CHECK (std::abs (20 * std::log10 (gl) - want) < 0.01 && gr < 1e-9, "law %d hard left %.2f dB", law, 20 * std::log10 (gl));
    }

    // ---- VCA pan, 1 Hz sine: right at a quarter of the cycle, left at three quarters
    {
        Settings s; s.machine = vca; s.speedHz = 1.0; s.shape = 0; s.color = 0.0;
        auto p = make (s);
        std::vector<float> l ((size_t) fs), r ((size_t) fs);
        for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.3f * (float) std::sin (2 * kPi * 440.0 * (double) i / fs);
        p->process (l.data(), r.data(), (int) l.size());
        const size_t q = (size_t) (0.25 * fs), t = (size_t) (0.75 * fs), wdw = 2000;
        const double rAtQ = rms (r, q - wdw, q + wdw) / std::max (1e-9, rms (l, q - wdw, q + wdw));
        const double lAtT = rms (l, t - wdw, t + wdw) / std::max (1e-9, rms (r, t - wdw, t + wdw));
        std::printf ("VCA pan: right/left %.1f at 1/4 cycle, left/right %.1f at 3/4\n", rAtQ, lAtT);
        CHECK (rAtQ > 10 && lAtT > 10, "VCA pan direction");
    }

    // ---- tempo sync: 120 BPM, 1/4 note = 2 Hz, locked to the beat
    {
        Settings s; s.machine = vca; s.sync = true; s.division = 4; s.color = 0.0;
        auto p = make (s);
        p->setTempo (120.0, 0.25, true);                       // a quarter of the way into a beat
        std::vector<float> l (1, 0.3f), r (1, 0.3f);
        p->process (l.data(), r.data(), 1);
        std::printf ("sync: position %.3f a quarter into the beat (sine at 90 degrees wants 1)\n", p->telemetry.x.load());
        CHECK (p->telemetry.x.load() > 0.99f, "phase not locked to the beat");
    }

    // ---- rotation table: Doppler with the cone off the axis, none without
    for (int doppler = 0; doppler < 2; ++doppler)
    {
        Settings s; s.machine = rotation; s.speedHz = 2.0; s.character = doppler ? 1.0 : 0.0; s.color = 0.4;
        auto p = make (s);
        const int n = (int) (fs * 2);
        std::vector<float> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.3f * (float) std::sin (2 * kPi * 1000.0 * i / fs);
        p->process (l.data(), r.data(), n);
        // instantaneous frequency from zero crossings of the left channel
        // only where the speaker faces this microphone well enough to measure (the back of the beam is near silent)
        double pk = 0; for (int i = (int) fs / 2; i < n; ++i) pk = std::max (pk, (double) std::abs (l[(size_t) i]));
        double lo = 1e9, hi = 0, last = -1, envl = 0;
        for (int i = (int) fs / 2 + 1; i < n; ++i)
        {
            envl = std::max ((double) std::abs (l[(size_t) i]), envl * 0.999);
            if (l[(size_t) i - 1] < 0 && l[(size_t) i] >= 0)
            {
                const double t = i - 1 + l[(size_t) i - 1] / (l[(size_t) i - 1] - l[(size_t) i]);
                if (last > 0 && envl > 0.4 * pk) { const double f = fs / (t - last); lo = std::min (lo, f); hi = std::max (hi, f); }
                last = t;
            }
        }
        const double cents = 1200.0 * std::log2 (hi / lo);
        std::printf ("rotation table, Doppler %s: pitch swings %.1f cents\n", doppler ? "on " : "off", cents);
        if (doppler) CHECK (cents > 8.0 && cents < 80.0, "Doppler %.1f cents", cents);
        else CHECK (cents < 3.0, "no Doppler expected (%.1f cents)", cents);
        const double lr = rms (l, (size_t) fs, (size_t) (fs * 1.125)) / rms (r, (size_t) fs, (size_t) (fs * 1.125));
        CHECK (std::isfinite (lr), "rotation table levels");
    }

    // ---- opto pan, square LFO: the photocells let go far more slowly than they light
    {
        Settings s; s.machine = opto; s.speedHz = 1.0; s.shape = 2; s.color = 0.2; s.character = 0.8;
        auto p = make (s);
        std::vector<float> l ((size_t) (fs * 2)), r ((size_t) (fs * 2));
        std::vector<float> gl;
        for (size_t i = 0; i < l.size(); i += 48)
        {
            for (size_t k = i; k < i + 48 && k < l.size(); ++k) l[k] = r[k] = 0.5f;
            p->process (l.data() + i, r.data() + i, (int) std::min<size_t> (48, l.size() - i));
            gl.push_back (l[i] / 0.5f);
        }
        // the left gain rises during the first half of the second cycle and falls in its second half
        auto timeTo = [&] (size_t from, double target, bool rising)
        {
            for (size_t k = from; k < gl.size(); ++k) if (rising ? gl[k] >= target : gl[k] <= target) return (double) (k - from) * 48 / fs;
            return 9.0;
        };
        const size_t startRise = (size_t) (1.0 * fs / 48), startFall = (size_t) (1.5 * fs / 48);
        const double lo = gl[startRise], hi = gl[startFall - 1];
        const double up = timeTo (startRise, lo + 0.9 * (hi - lo), true), down = timeTo (startFall, hi - 0.9 * (hi - lo), false);
        std::printf ("opto: 90%% up in %.0f ms, 90%% down in %.0f ms\n", up * 1000, down * 1000);
        CHECK (down > 1.5 * up, "opto should let go more slowly than it lights");
    }

    // ---- trigger pan with clamp and a counter of 2: two hits, then it sweeps across and stays
    {
        Settings s; s.machine = trigger; s.clamp = true; s.counter = 2; s.character = 0.0; s.thresholdDb = -20.0;
        auto p = make (s);
        const int n = (int) (fs * 3);
        std::vector<float> l ((size_t) n, 0.0f), r ((size_t) n, 0.0f);
        auto burst = [&] (double at) { for (int i = (int) (at * fs); i < (int) ((at + 0.1) * fs); ++i) l[(size_t) i] = r[(size_t) i] = 0.5f * (float) std::sin (i * 0.05); };
        burst (0.2); burst (1.0);
        std::vector<float> pos;
        for (int i = 0; i < n; i += 480) { p->process (l.data() + i, r.data() + i, 480); pos.push_back (p->telemetry.x.load()); }
        const double afterOne = pos[(size_t) (0.8 * fs / 480)], afterTwo = pos[(size_t) (2.5 * fs / 480)];
        std::printf ("trigger pan: %.2f after one hit, %.2f after two\n", afterOne, afterTwo);
        CHECK (afterOne < -0.9 && afterTwo > 0.9, "counter / clamp sweep");
    }

    // ---- space desk: stays in range and moves smoothly (an arm, not a switch)
    {
        Settings s; s.machine = spaceDesk; s.speedHz = 3.0; s.character = 0.3;
        auto p = make (s);
        std::vector<float> l (480, 0.2f), r (480, 0.2f);
        double last = 0, worstStep = 0, lo = 0, hi = 0;
        for (int b = 0; b < 1000; ++b)
        {
            std::fill (l.begin(), l.end(), 0.2f); std::fill (r.begin(), r.end(), 0.2f);
            p->process (l.data(), r.data(), 480);
            const double x = p->telemetry.x.load();
            if (b > 0) worstStep = std::max (worstStep, std::abs (x - last));
            last = x; lo = std::min (lo, x); hi = std::max (hi, x);
        }
        std::printf ("space desk: range %.2f .. %.2f, largest move in 10 ms %.3f\n", lo, hi, worstStep);
        CHECK (lo >= -1.0 && hi <= 1.0 && hi - lo > 0.8 && worstStep < 0.2, "space desk movement");
    }

    // ---- mix at 0 is the dry signal, exactly
    {
        Settings s; s.machine = pedal; s.mix = 0.0;
        auto p = make (s);
        std::vector<float> l (1000), r (1000);
        for (int i = 0; i < 1000; ++i) { l[(size_t) i] = 0.1f * (float) std::sin (i * 0.1); r[(size_t) i] = 0.2f * (float) std::cos (i * 0.07); }
        auto l0 = l, r0 = r;
        p->process (l.data(), r.data(), 1000);
        CHECK (l == l0 && r == r0, "mix 0 should be dry");
    }

    // ---- every machine, random settings, every input mode: finite and bounded
    {
        std::mt19937 rng (5);
        std::uniform_real_distribution<double> u (0.0, 1.0);
        for (int m = 0; m < kNumMachines; ++m)
            for (int trial = 0; trial < 6; ++trial)
            {
                Settings s; s.machine = m; s.speedHz = 0.05 + 15 * u (rng); s.depth = u (rng); s.shape = (int) (u (rng) * 7);
                s.color = u (rng); s.character = u (rng); s.symmetry = 2 * u (rng) - 1; s.offset = 2 * u (rng) - 1; s.dance = u (rng);
                s.retrigger = u (rng) > 0.5; s.panLaw = (int) (u (rng) * 3); s.input = (int) (u (rng) * 3); s.counter = 1 + (int) (u (rng) * 8);
                s.clamp = u (rng) > 0.5; s.reverse = u (rng) > 0.5;
                auto p = make (s);
                std::vector<float> l ((size_t) fs), r ((size_t) fs);
                for (size_t i = 0; i < l.size(); ++i) { l[i] = (float) (0.5 * std::sin (i * 0.02) * (i % 12000 < 4000)); r[i] = (float) (0.4 * std::cos (i * 0.013)); }
                p->process (l.data(), r.data(), (int) l.size());
                double pk = 0; bool ok = true;
                for (size_t i = 0; i < l.size(); ++i) { ok = ok && std::isfinite (l[i]) && std::isfinite (r[i]); pk = std::max (pk, (double) std::max (std::abs (l[i]), std::abs (r[i]))); }
                CHECK (ok && pk < 4.0, "machine %d trial %d: peak %.2f", m, trial, pk);
            }
    }

    std::printf (failures == 0 ? "All ThePacer checks passed\n" : "Some ThePacer checks failed\n");
    return failures == 0 ? 0 : 1;
}
