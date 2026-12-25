// Checks of the engine, without JUCE: alignment, polarity, sample rates, misfits, loudness, EQ, one-IR equivalence.
#include "CabbyDsp.h"
#include <cstdio>
using namespace cabby;
static int fails = 0;
#define CHECK(c, ...) do { const bool passed_ = (c); if (! passed_) ++fails; std::printf ("%s  ", passed_ ? "ok  " : "FAIL"); std::printf (__VA_ARGS__); std::puts (""); } while (0)

static Settings plain() { Settings s; s.fixes = false; return s; }
static Ir late (Ir ir, double ms, double gain = 1)        // whole samples at the IR's own rate
{
    const auto n = (size_t) std::lround (ms * ir.rate / 1000);
    for (auto& c : ir.ch) { c.insert (c.begin(), n, 0.0f); for (auto& v : c) v *= (float) gain; }
    return ir;
}
static double gainAt (const std::vector<float>& h, double hz, double fs)
{
    cplx t; for (size_t n = 0; n < h.size(); ++n) t += (double) h[n] * std::polar (1.0, -2 * pi * hz * (double) n / fs); return 20 * std::log10 (std::abs (t) + 1e-12);
}
static double worstDiff (const std::vector<float>& a, const std::vector<float>& b, double lo = 90, double hi = 7000)
{
    double w = 0; for (double f = lo; f < hi; f *= 1.07) w = std::max (w, std::abs (gainAt (a, f, 48000) - gainAt (b, f, 48000))); return w;
}
static double loud (const std::vector<float>& h) { double t = 0, n = 0; for (double f = 80; f < 6000; f *= 1.02, ++n) t += std::pow (10, gainAt (h, f, 48000) / 10); return 10 * std::log10 (t / n); }

int main()
{
    {   // resampling keeps tone and loudness
        const auto a = houseIr (11).ch[0]; const auto b = resample (resample (a, 48000, 96000), 96000, 48000);
        CHECK (worstDiff (a, b) < 0.05, "48 > 96 > 48 kHz changes the tone by %.3f dB", worstDiff (a, b));
    }
    {   // five copies, late, upside down and at other rates, become one cabinet
        const auto one = houseIr (10); Rack single, five; single.setCab (0, one);
        auto at96 = one; at96.ch[0] = resample (one.ch[0], 48000, 96000); at96.rate = 96000;
        auto at44 = one; at44.ch[0] = resample (one.ch[0], 48000, 44100); at44.rate = 44100;
        five.setCab (0, one); five.setCab (1, late (one, 2, -0.3)); five.setCab (2, late (at96, 1)); five.setCab (3, late (at44, 5, 4)); five.setCab (4, late (one, 0.5));
        const auto a = single.build (plain()), b = five.build (plain());
        const double want[] { 0, 2, 1, 5.011, 0.5 }; bool ok = true;
        for (size_t i = 0; i < 5; ++i) { std::printf ("      cabinet %d: %.3f ms late, fit %.3f%s\n", (int) i + 1, b.fit[i].delayMs, b.fit[i].score, b.fit[i].turned ? ", turned round" : ""); ok = ok && std::abs (b.fit[i].delayMs - want[i]) < 0.012; }
        CHECK (ok, "every delay is found to a hundredth of a millisecond");
        CHECK (b.fit[1].turned && ! b.fit[0].turned && ! b.fit[2].turned, "the upside-down one is found");
        CHECK (worstDiff (a.left, b.left) < 0.25, "five copies sound like one: %.2f dB apart at most", worstDiff (a.left, b.left));
        CHECK (std::abs (b.holdDb - a.holdDb + 13.98) < 0.1, "and the 14 dB they add up to is held back: %.2f dB", b.holdDb - a.holdDb);
        Settings s = plain(); s.align = false; const auto c = five.build (s);
        CHECK (worstDiff (a.left, c.left) > 6, "without lining up the tone changes by %.0f dB", worstDiff (a.left, c.left));
    }
    {   // a hall among cabinets is benched, and can be kept
        Rack r; for (int i = 0; i < 4; ++i) r.setCab (i, houseIr (10 + i));
        Ir hall; hall.ch.assign (1, std::vector<float> (90000)); uint32_t q = 5; for (size_t n = 0; n < 90000; ++n) { q = q * 1664525u + 1013904223u; hall.ch[0][n] = (float) ((q >> 8) / 8388608.0 - 1) * std::exp (-(float) n / 20000); }
        r.setCab (4, hall); Settings s; auto x = r.build (s);
        CHECK (x.fit[4].misfit && ! x.sounding[4] && ! x.fit[0].misfit, "a hall does not fit (%.2f) and sits out", x.fit[4].score);
        CHECK (r.fitOf (houseIr (14), 4) > 0.7 && r.fitOf (hall, 4) < fitLimit, "a cabinet is a better pick: %.2f against %.2f", r.fitOf (houseIr (14), 4), r.fitOf (hall, 4));
        CHECK ((double) x.left.size() < 48000 * maxSeconds + 9000, "a long file is cut to half a second");
        s.slot[4].keep = true; x = r.build (s); CHECK (x.sounding[4], "Keep puts it in anyway");
    }
    {   // the house cabinets: fixes, loudness, mute, solo, balance
        Rack r; for (int i = 0; i < 5; ++i) r.setCab (i, houseIr (10 + i));
        Settings s; s.even = s.lead = s.smart = 1; const auto on = r.build (s); s.fixes = false; const auto off = r.build (s); s.fixes = true;
        for (size_t i = 0; i < 5; ++i) if (on.fit[i].misfit) CHECK (false, "house cabinet %d fits", (int) i + 1);
        CHECK (std::abs (loud (on.left) - loud (off.left)) < 0.3, "fixes on and off are equally loud: %.2f dB apart", loud (on.left) - loud (off.left));
        CHECK (std::abs (loud (off.left)) < 0.3, "one cabinet or five, the same loudness: %.2f dB", loud (off.left));
        double most = 0; for (double v : on.correction) most = std::max (most, v); CHECK (most < 0.05, "Natural only takes away: %.2f dB", most);
        CHECK (on.leader[0] >= 0 && on.leader[1] >= 0 && on.leader[2] >= 0, "leaders %d %d %d", on.leader[0] + 1, on.leader[1] + 1, on.leader[2] + 1);
        s.leader[1] = 4; CHECK (r.build (s).leader[1] == 3, "a leader can be picked by ear");
        Settings t = plain(); for (size_t i = 0; i < 5; ++i) t.slot[i].mute = i != 2; const auto m = r.build (t); t = plain(); t.slot[2].solo = true; const auto o = r.build (t);
        CHECK (worstDiff (m.left, o.left) < 0.01, "solo is the same as muting the rest");
        t.slot[2].balance = -1; const auto b = r.build (t); double e = 0; for (float v : b.right) e += v * v; CHECK (e < 1e-12 && ! b.silent, "balance goes all the way to one side");
        t = plain(); for (auto& q : t.slot) q.mute = true; CHECK (r.build (t).silent, "all muted is silence");
        t = {}; t.around = 1; const auto w = r.build (t); double l = 0, rr = 0, lr = 0; for (size_t n = 0; n < w.left.size(); ++n) { l += w.left[n] * w.left[n]; rr += w.right[n] * w.right[n]; lr += w.left[n] * w.right[n]; }
        std::vector<float> mono (w.left); for (size_t n = 0; n < mono.size(); ++n) mono[n] = 0.5f * (mono[n] + w.right[n]);
        CHECK (lr / std::sqrt (l * rr) < 0.7, "Around opens the sides: likeness %.2f. In mono it is %.1f dB softer", lr / std::sqrt (l * rr), loud (w.left) - loud (mono));
        t = {}; t.lowCutHz = 100; t.highCutHz = 5000; const auto c = r.build (t), d = r.build ({});
        CHECK (std::abs (gainAt (c.left, 100, 48000) - gainAt (d.left, 100, 48000) + 3) < 0.3 && std::abs (gainAt (c.left, 5000, 48000) - gainAt (d.left, 5000, 48000) + 3) < 0.3, "the cuts are 3 dB down where they say");
    }
    {   // what is added up is what comes out: the one IR equals the parts, summed by hand
        Rack r; r.setCab (0, houseIr (0)); r.setCab (1, houseIr (6)); Settings a = plain(), b = plain(), both = plain(); a.slot[1].mute = true; b.slot[0].mute = true;
        const auto x = r.build (a), y = r.build (b), z = r.build (both); double err = 0, all = 0;
        for (size_t n = 0; n < 3000; ++n) { const double v = (x.left[n] * fromDb (-x.holdDb) + y.left[n] * fromDb (-y.holdDb)) * fromDb (z.holdDb); err += (v - z.left[n]) * (v - z.left[n]); all += z.left[n] * z.left[n]; }
        CHECK (dbOf (err / all) < -80, "the sum is right to %.0f dB", dbOf (err / all));
        const auto c = r.build ({}); double before = 0; size_t top = 0; for (size_t n = 0; n < c.left.size(); ++n) if (std::abs (c.left[n]) > std::abs (c.left[top])) top = n;
        for (size_t n = 0; n < 8; ++n) before = std::max (before, (double) std::abs (c.left[n]));
        CHECK (top < 60 && before < 0.02 * std::abs (c.left[top]), "the sound starts within %.2f ms and nothing comes before it", (double) top / 48);
    }
    for (double fs : { 44100.0, 96000.0, 192000.0 }) { Rack r; r.prepare (fs); for (int i = 0; i < 5; ++i) r.setCab (i, houseIr (i)); const auto x = r.build ({}); bool ok = ! x.left.empty(); for (float v : x.left) ok = ok && std::isfinite (v); CHECK (ok && ! x.fit[4].misfit, "runs at %.1f kHz", fs / 1000); }
    { Rack r; CHECK (r.build ({}).left.empty(), "nothing loaded lets the sound through"); Ir z; z.ch.assign (2, std::vector<float> (500)); r.setCab (0, z); CHECK (r.build ({}).left.empty(), "an empty file counts as nothing"); r.setCab (0, houseIr (3)); CHECK (! r.build ({}).silent, "one cabinet alone"); }
    std::printf (fails ? "%d FAILURES\n" : "All tests passed\n", fails); return fails ? 1 : 0;
}
