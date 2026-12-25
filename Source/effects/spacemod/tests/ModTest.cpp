// JUCE-free tests of the eight movements: level, safety, pitch, stereo, block sizes, sample rates and the fades between them.
#include "ModEngines.h"
#include <cstdio>
#include <random>

static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { std::printf ("FAIL line %d: %s  ", __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); ++fails; } } while (0)

using V = std::vector<float>;
struct Out { V l, r; };

static Out run (int type, const V& x, double sr, mods::Settings s, int block = 256)
{
    mods::History h; h.prepare (sr);
    mods::Engine e; e.prepare (sr); e.setType (type);
    Out o { V (x.size()), V (x.size()) };
    for (size_t p = 0; p < x.size(); p += (size_t) block)
    {
        const int n = (int) std::min (x.size() - p, (size_t) block);
        h.write (&x[p], &x[p], n);
        e.process (h, &o.l[p], &o.r[p], n, s);
    }
    return o;
}
static double rms (const V& v, size_t from = 0) { double s = 0; for (size_t i = from; i < v.size(); ++i) s += v[i] * v[i]; return std::sqrt (s / (double) (v.size() - from)); }
static double db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-9)); }

int main()
{
    using namespace mods;
    // music-like noise: falling 3 dB an octave or so
    auto noise = [] (double sr, double seconds) { std::mt19937 g (7); std::normal_distribution<float> d (0, 0.1f); V v ((size_t) (sr * seconds)); float a = 0, b = 0;
        for (auto& s : v) { const float w = d (g); a += 0.02f * (w - a); b += 0.25f * (w - b); s = 3.0f * a + b + 0.25f * w; } return v; };

    for (int t = 0; t < numTypes; ++t)
    {
        const auto& in = info (t);
        const Settings def { in.speed, in.depth * 0.01f, in.tint * 0.01f };
        const auto x = noise (48000, 12);
        const auto o = run (t, x, 48000, def);
        const double l = db (rms (o.l, 9600) / rms (x, 9600)), r = db (rms (o.r, 9600) / rms (x, 9600));
        std::printf ("%-15s default level %+.1f / %+.1f dB", in.name, l, r);
        CHECK (std::abs (l) < 1.5 && std::abs (r) < 1.5, "%s", in.name);

        // every corner of the knobs, three sample rates: finite, and never wildly louder
        double lo = 99, hi = -99, peak = 0;
        for (double sr : { 44100.0, 96000.0, 192000.0 })
        {
            const auto y = noise (sr, 1.5);
            for (float sp : { 0.02f, 1.0f, 12.0f }) for (float d : { 0.0f, 0.5f, 1.0f }) for (float c : { 0.0f, 0.5f, 1.0f })
            {
                const auto q = run (t, y, sr, { sp, d, c });
                bool finite = true; double pk = 0; for (float v : q.l) { finite = finite && std::isfinite (v); pk = std::max (pk, (double) std::abs (v)); }
                CHECK (finite, "%s", in.name);
                const double g = db (rms (q.l, (size_t) (sr * 0.2)) / rms (y, (size_t) (sr * 0.2)));
                lo = std::min (lo, g); hi = std::max (hi, g); peak = std::max (peak, pk);
            }
        }
        std::printf ("   over all settings %+.1f .. %+.1f dB, peak %.2f\n", lo, hi, peak);
        CHECK (hi < 4.5 && lo > -8.0, "%s %.1f %.1f", in.name, lo, hi);

        // silence in, silence out; and the same sound whatever the block size (the knobs still)
        const auto z = run (t, V (48000, 0.0f), 48000, def);
        CHECK (rms (z.l) == 0.0, "%s", in.name);
        if (t != rotary && t != phaser && t != tapeFlange)
        {
            const auto a = run (t, x, 48000, def, 256), b = run (t, x, 48000, def, 64);
            double e = 0; for (size_t i = 0; i < x.size(); ++i) e = std::max (e, (double) std::abs (a.l[i] - b.l[i]));
            CHECK (e < 0.01, "%s block size %.4f", in.name, e);
        }
        // no clicks: a sine comes out without steps
        V s (96000); for (size_t i = 0; i < s.size(); ++i) s[i] = 0.5f * (float) std::sin (2 * pi * 220.0 * (double) i / 48000.0);
        const auto c = run (t, s, 48000, { def.speed, 1.0f, def.color });
        double step = 0; for (size_t i = 4802; i < s.size(); ++i) step = std::max (step, (double) std::abs (c.l[i] - 2 * c.l[i - 1] + c.l[i - 2]));
        CHECK (step < 0.02, "%s click %.4f", in.name, step);
    }

    // vibrato: the pitch swing, measured from zero crossings
    {
        V s (48000 * 4); for (size_t i = 0; i < s.size(); ++i) s[i] = (float) std::sin (2 * pi * 440.0 * (double) i / 48000.0);
        const auto o = run (vibrato, s, 48000, { 5.0f, 1.0f, 0.0f });
        double last = -1, lo = 1e9, hi = 0;
        for (size_t i = 48000; i < s.size(); ++i) if (o.l[i - 1] < 0 && o.l[i] >= 0) { const double t = (double) i - o.l[i] / (o.l[i] - o.l[i - 1]); if (last > 0) { const double f = 48000.0 / (t - last); lo = std::min (lo, f); hi = std::max (hi, f); } last = t; }
        const double up = 1200 * std::log2 (hi / 440), down = 1200 * std::log2 (lo / 440);
        std::printf ("vibrato at full depth: %+.0f / %+.0f cents\n", up, down);
        CHECK (up > 45 && up < 70 && down < -45 && down > -70, "%f %f", up, down);
    }
    // tape flange: through zero, so a high tone dips and comes back in each sweep, and the two machines do meet (peak = unity plus)
    {
        const auto x = noise (48000, 10);
        const auto o = run (tapeFlange, x, 48000, { 0.2f, 1.0f, 0.0f });
        double most = 0, least = 9; for (size_t i = 48000; i + 2400 < x.size(); i += 2400) { V a (x.begin() + (long) i, x.begin() + (long) i + 2400), b (o.l.begin() + (long) i, o.l.begin() + (long) i + 2400); const double g = rms (b) / rms (a); most = std::max (most, g); least = std::min (least, g); }
        std::printf ("tape flange: %.2f where the machines meet, %.2f at the least\n", most, least);
        CHECK (most > 1.15, "%f", most);
    }
    // micro pitch: left sharp and right flat, by the cents asked for
    {
        V s (48000 * 4); for (size_t i = 0; i < s.size(); ++i) s[i] = (float) std::sin (2 * pi * 1000.0 * (double) i / 48000.0);
        const auto o = run (microPitch, s, 48000, { 0.02f, 1.0f, 0.3f });
        auto power = [&] (const V& v, double hz) { double a = 0, b = 0; for (size_t i = 48000; i < v.size(); ++i) { a += v[i] * std::cos (2 * pi * hz * (double) i / 48000.0); b += v[i] * std::sin (2 * pi * hz * (double) i / 48000.0); } return a * a + b * b; };
        double upL = 0, dnL = 0, upR = 0, dnR = 0;
        for (double c = 12; c <= 36; c += 0.5) { const double u = 1000 * std::exp2 (c / 1200), d = 1000 * std::exp2 (-c / 1200); upL += power (o.l, u); dnL += power (o.l, d); upR += power (o.r, u); dnR += power (o.r, d); }
        std::printf ("micro pitch: left sharp/flat %.1f dB, right %.1f dB\n", 10 * std::log10 (upL / dnL), 10 * std::log10 (upR / dnR));
        CHECK (upL > 4 * dnL && dnR > 4 * upR, "%f %f", upL / dnL, upR / dnR);
    }
    // the beat: a locked tremolo is on the host's phase after two seconds, without jumping
    {
        History h; h.prepare (48000); Engine e; e.prepare (48000); e.setType (tremolo);
        V x (256, 0.3f), l (256), r (256); double off = 1;
        for (int b = 0; b < 400; ++b) { const double t = b * 256 / 48000.0; h.write (x.data(), x.data(), 256); const double want = t * 2.0 + 0.4; e.process (h, l.data(), r.data(), 256, { 2.0f, 0.5f, 0.5f }, want - std::floor (want)); off = e.getPhase() - (want + 2.0 * 256 / 48000.0); off -= std::round (off); }
        CHECK (std::abs (off) < 0.002, "%f", off);
    }
    // evening out a fade: two copies of one sound keep their level all the way through, two strangers are left alone
    {
        const auto a = noise (48000, 1); V b = a; std::mt19937 g (99); std::normal_distribution<float> d (0, 0.1f); V c (a.size()); for (auto& v : c) v = d (g);
        FadeBalance f; f.feed (a.data(), b.data(), (int) a.size(), 48000); CHECK (std::abs (f.gain (0.7071f, 0.7071f) - 0.7071f) < 0.01f, "%f", f.gain (0.7071f, 0.7071f));
        FadeBalance q; q.feed (a.data(), c.data(), (int) a.size(), 48000); CHECK (std::abs (q.gain (0.7071f, 0.7071f) - 1.0f) < 0.03f, "%f", q.gain (0.7071f, 0.7071f));
    }
    std::printf (fails ? "%d FAILED\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
