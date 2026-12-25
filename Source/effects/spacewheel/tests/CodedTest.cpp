// JUCE-free tests of the coded reverbs: does a copy measure like the IR it was made from, and is every one well behaved?
#include "CodedSpace.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { std::printf ("FAIL line %d: %s  ", __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); ++fails; } } while (0)

static double energy (const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < std::min (b, x.size()); ++i) e += (double) x[i] * x[i]; return e; }

int main()
{
    using namespace coded;
    // 1. every built-in room, on both sides: the code matches the recipe and dies away
    for (double sr : { 44100.0, 96000.0 })
        for (const auto& r : rooms())
            for (int side = 0; side < 2; ++side)
            {
                if (sr > 50000 && side == 1) continue;
                const auto h = roomIr (r, sr, side);
                Report q;
                const auto d = fit (h, sr, 0, side, &q);
                CHECK (q.decayError < 0.08 && q.toneError < 1.0 && q.shapeError < 3.5, "%s: %.3f %.2f dB %.2f dB", r.name, q.decayError, q.toneError, q.shapeError);
                const auto y = render (d, h.size());
                const auto a = measure (h, sr), b = measure (y, sr);
                for (size_t o = 2; o <= 8; ++o)                    // 125 Hz to 8 kHz, first echoes and tail together
                {
                    double ea = 0, eb = 0; for (double v : a.level[o]) ea += v;
                    for (double v : b.level[o]) eb += v;
                    const double db = 10 * std::log10 (eb / ea);
                    CHECK (std::abs (db) < 0.6, "%s: octave %d is %.2f dB off", r.name, (int) o, db);
                }
            }
    // 2. a light space is the real IR, sample for sample, up to the crossover
    {
        const double sr = 48000, x = 0.1;
        const auto h = roomIr (rooms()[4], sr, 0);
        const auto d = fit (h, sr, x, 0);
        auto y = render (d, h.size());
        const auto head = lightHead (h, d, sr, x, 0.04);
        CHECK (head.size() <= (size_t) (0.1401 * sr), "head %d", (int) head.size());
        for (size_t i = 0; i < head.size(); ++i) y[i] += head[i];
        float diff = 0; for (size_t i = 0; i < (size_t) (x * sr) - 1; ++i) diff = std::max (diff, std::abs (y[i] - h[i]));
        CHECK (diff < 1e-5f, "difference %g", (double) diff);
        const double db = 10 * std::log10 (energy (y, 4800, y.size()) / energy (h, 4800, h.size()));
        CHECK (std::abs (db) < 1.5, "tail %.2f dB", db);
    }
    // 3. whatever it is given, it stays finite and dies away
    {
        const double sr = 48000;
        std::vector<std::vector<float>> odd;
        std::vector<float> v (48000, 0.0f); odd.push_back (v);                       // silence
        v[10] = 1; odd.push_back (v);                                                // a click
        uint32_t s = 7; for (auto& a : v) a = (float) nextRandom (s) / 4.0e9f - 0.5f; odd.push_back (v);   // noise that never decays
        for (size_t i = 0; i < v.size(); ++i) v[i] *= (float) i / 48000.0f;    // a reversed reverb
        odd.push_back (v);
        for (size_t i = 0; i < v.size(); ++i) v[i] = (float) std::sin (0.05 * (double) i);
        odd.push_back (v);
        for (size_t i = 0; i < v.size(); ++i) v[i] = 1.0f;    // nothing but an offset
        odd.push_back (v);
        for (size_t k = 0; k < odd.size(); ++k)
        {
            Report q;
            const auto d = fit (odd[k], sr, 0, 0, &q);
            const auto y = render (d, 48000 * 20);
            bool finite = true; for (float a : y) finite = finite && std::isfinite (a);
            CHECK (finite && energy (y, 48000 * 18, y.size()) <= 0.5 * energy (y, 0, 48000 * 2) + 1e-20, "odd input %d", (int) k);
            if (k == 3) CHECK (q.shapeError > 4.0, "a reversed reverb should be reported as a poor match (%.1f dB)", q.shapeError);
        }
    }
    // 4. the two channels never mix, and any block size gives the same sound
    {
        const double sr = 48000;
        Design d[2]; for (int c = 0; c < 2; ++c) d[c] = fit (roomIr (rooms()[0], sr, c), sr, 0, c);
        Space a, b; a.setup (d, 2); b.setup (d, 2);
        std::vector<float> l (9000, 0.0f), r (9000, 0.0f), l2, r2; l[0] = 1; l2 = l; r2 = r;
        float* io[2] = { l.data(), r.data() }; a.process (io, 9000);
        size_t at = 0; for (int k = 0; at < 9000; ++k) { const int n = std::min ((int) (9000 - at), 1 + (k * 37) % 300); float* p[2] = { l2.data() + at, r2.data() + at }; b.process (p, n); at += (size_t) n; }
        float diff = 0; for (size_t i = 0; i < 9000; ++i) diff = std::max (diff, std::max (std::abs (l[i] - l2[i]), std::abs (r[i] - r2[i])));
        CHECK (diff < 1e-6f, "block size changes the sound by %g", (double) diff);
        CHECK (energy (l, 0, 9000) > 1e-6 && energy (r, 0, 9000) < 1e-20, "left leaks into right");
    }
    std::printf (fails ? "%d FAILED\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
