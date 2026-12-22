// PreAmble engine checks: every model runs clean, and measures the way it is meant to.
//   EngineTest                 the checks
//   EngineTest --report FILE   also writes the measured table (docs/MEASUREMENTS.md)
#include "dsp/PreambleEngine.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>

using namespace preamble;
static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); ++fails; } } while (0)
using Buf = std::vector<float>;

static std::unique_ptr<Processor> make (int model, double sr = 48000)
{
    auto p = std::make_unique<Processor>(); p->set (pModel, (float) model); p->prepare (sr); return p;
}
static void setLocal (Processor& p, int local, float v) { const int m = (int) p.get (pModel); p.set (param (m, local), v); }
static void restart (Processor& p) { p.prepare (p.sampleRate()); }
static Buf sine (double hz, double secs, double peak, double sr = 48000)
{
    Buf x ((size_t) (secs * sr)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2 * kPi * hz * (double) i / sr)); return x;
}
static std::pair<Buf, Buf> run (Processor& p, const Buf& x, int block = 256)
{
    Buf l = x, r = x;
    for (size_t i = 0; i < x.size(); i += (size_t) block) p.process (l.data() + i, r.data() + i, (int) std::min ((size_t) block, x.size() - i));
    return { l, r };
}
// the peak level of hz in the last second of v (whole cycles: use whole-number frequencies)
static double tone (const Buf& v, double hz, double sr = 48000)
{
    const size_t n = (size_t) sr, from = v.size() - n; std::complex<double> s = 0, w = 1; const auto step = std::polar (1.0, -2 * kPi * hz / sr);
    for (size_t i = 0; i < n; ++i) { s += (double) v[from + i] * w; w *= step; }
    return 2 * std::abs (s) / (double) n;
}
static double db (double a, double b = 1) { return 20 * std::log10 (std::max (a, 1e-15) / b); }
struct Dist { double h2, h3, thd; };
static Dist distortion (const Buf& v, double hz, double sr = 48000)
{
    const double f = tone (v, hz, sr); double sum = 0; Dist d {};
    for (int k = 2; k <= 10 && k * hz < sr / 2; ++k) { const double h = tone (v, k * hz, sr) / f; sum += h * h; if (k == 2) d.h2 = 100 * h; if (k == 3) d.h3 = 100 * h; }
    d.thd = 100 * std::sqrt (sum); return d;
}
static Dist at (int m, double hz, double dbu) { auto p = make (m); return distortion (run (*p, sine (hz, 1.5, dbuToPeak (dbu))).first, hz); }

int main (int argc, char** argv)
{
    const auto t0 = std::chrono::steady_clock::now();
    FILE* rep = nullptr; for (int i = 1; i + 1 < argc; ++i) if (! std::strcmp (argv[i], "--report")) rep = std::fopen (argv[i + 1], "w");
    if (rep) std::fprintf (rep, "# What each model measures\n\nWritten by `EngineTest --report` from the plugin's own engine, at 48 kHz, home gain and Colour 100%%. It is not a measurement of any hardware.\n"
                                "Levels are at the output; 0 dBFS is +22 dBu.\n\n| Model | 20 Hz | 100 Hz | 10 kHz | 20 kHz | THD 1 kHz, +4 dBu | 2nd / 3rd at rated level | THD at rated level | THD 50 Hz, +12 dBu | Rated level |\n|---|---|---|---|---|---|---|---|---|---|\n");
    for (int m = 0; m < kModels; ++m)
    {
        const auto& info = models()[(size_t) m]; const char* name = info.name;
        {   // unity at home, and the response is the one the panel would draw
            auto p = make (m); const double lev = db (tone (run (*p, sine (1000, 1.3, 0.05)).first, 1000), 0.05);
            CHECK (std::abs (lev) < 0.25, "%s: unity at home (%.2f dB)", name, lev);
            for (double f : { 30.0, 100.0, 10000.0, 18000.0 })
            {
                auto q = make (m); const double got = db (tone (run (*q, sine (f, 1.6, 0.01)).first, f), 0.01), want = q->responseDb (f);
                CHECK (std::abs (got - want) < 0.35, "%s: %g Hz measures %.2f, response says %.2f", name, f, got, want);
            }
        }
        const auto low = at (m, 1000, 4), rated = at (m, 1000, info.clip), bass = at (m, 50, 12), over = at (m, 1000, info.clip + 6);
        CHECK (rated.thd < 3.0, "%s: usable at rated level (%.2f%%)", name, rated.thd);
        CHECK (over.thd > 4 * rated.thd || over.thd > 5, "%s: clips past it (%.2f%% to %.2f%%)", name, rated.thd, over.thd);
        {
            auto p = make (m);
            if (rep) std::fprintf (rep, "| %s | %+.1f | %+.1f | %+.1f | %+.1f | %.4f%% | %.3f%% / %.3f%% | %.2f%% | %.3f%% | %+.1f dBu |\n", name, p->responseDb (20), p->responseDb (100), p->responseDb (10000), p->responseDb (20000), low.thd, rated.h2, rated.h3, rated.thd, bass.thd, info.clip);
        }
        std::printf ("%-18s +4: %.4f%%  rated: %.3f%% (2nd %.3f 3rd %.3f)  +6 over: %.1f%%  50 Hz +12: %.3f%%\n", name, low.thd, rated.thd, rated.h2, rated.h3, over.thd, bass.thd);

        {   // auto level: with the gain up 12 dB or more a quiet sound keeps its loudness, and without it gets louder
            for (float on : { 1.0f, 0.0f })
            {
                auto p = make (m); const int g = param (m, cGain); const auto& c = table().c[(size_t) g];
                std::array<float, kMaxLocal> v {}; for (int i = 0; i < table().count (m); ++i) v[(size_t) i] = p->get (param (m, i));
                v[0] = std::min (c.hi, c.kind == Kind::step ? c.def + (m == mMeasure ? 12.0f : m == mSummit ? 6.0f : 2.0f) : c.def + 10);
                p->set (pAuto, on); p->set (g, v[0]); restart (*p);
                const double want = on > 0.5f ? 0 : levelsOf (m, v.data()).drive, got = db (tone (run (*p, sine (1000, 1.3, 0.002)).first, 1000), 0.002);
                CHECK (std::abs (got - want) < 0.3, "%s: gain up, auto %g: %.2f dB, expected %.2f", name, on, got, want);
            }
        }
        {   // more gain, more distortion
            auto p = make (m); const int g = param (m, cGain); p->set (g, table().c[(size_t) g].hi); restart (*p);
            const auto d = distortion (run (*p, sine (1000, 1.5, dbuToPeak (4))).first, 1000);
            CHECK (d.thd > low.thd * 1.5, "%s: full gain distorts more (%.3f%% vs %.3f%%)", name, d.thd, low.thd);
        }
        // hard inputs at every rate: finite, bounded, silent afterwards, no matter the block size
        for (double sr : { 44100.0, 96000.0, 192000.0 })
        {
            auto p = make (m, sr); p->set (pColour, 500); p->set (pInput, 24); const auto& c = table().c[(size_t) param (m, 0)]; p->set (param (m, 0), c.hi); p->set (pAuto, 0);
            Buf x = sine (60, 0.2, 4.0, sr); for (size_t i = 0; i < x.size(); i += 97) x[i] = (i & 1) ? 8.0f : -8.0f; x[100] = std::numeric_limits<float>::quiet_NaN(); x[200] = std::numeric_limits<float>::infinity();
            x.resize (x.size() + (size_t) (1.5 * sr), 0.0f);
            const auto o = run (*p, x, 37).first; float pk = 0, tail = 0; bool ok = true;
            for (size_t i = 0; i < o.size(); ++i) { ok = ok && std::isfinite (o[i]); pk = std::max (pk, std::abs (o[i])); if (i > o.size() - 1000) tail = std::max (tail, std::abs (o[i])); }
            CHECK (ok && pk < 12, "%s at %g: finite and bounded (%.2f)", name, sr, pk);
            CHECK (tail < (m == mClearwater ? 1e-3f : 1e-4f), "%s at %g: goes quiet (%.2g)", name, sr, tail);
        }
    }
    if (rep) std::fclose (rep);

    // ---- what makes each one itself
    CHECK (at (mSingle, 1000, 12).h2 > 2 * at (mSingle, 1000, 12).h3, "the single valve leans on the 2nd harmonic");
    CHECK (at (mFoxglove, 1000, 20).h3 > 3 * at (mFoxglove, 1000, 20).h2, "the transistor desk leans on the 3rd");
    CHECK (at (mClassic, 1000, 4).h2 > at (mClassic, 1000, 4).h3 && at (mClassic, 1000, 30).h3 > at (mClassic, 1000, 30).h2, "the early op-amp: 2nd when quiet, 3rd when loud");
    CHECK (at (mClearwater, 1000, 20).thd < 0.003, "Clearwater stays clean (%.4f%%)", at (mClearwater, 1000, 20).thd);
    for (int m : { mThorn3, mThorn4 }) for (double f : { 50.0, 1000.0 }) CHECK (at (m, f, 20).thd < 0.09, "%s: within its rating at +20 dBu, %g Hz (%.3f%%)", models()[(size_t) m].name, f, at (m, f, 20).thd);
    CHECK (at (mSingle, 50, 12).h3 > 2 * at (mSingle, 1000, 12).h3, "iron works hardest in the lows");
    CHECK (at (mModern, 1000, 28).thd < 0.12, "Ridgeline Modern: 0.1%% at +28 dBu (%.3f%%)", at (mModern, 1000, 28).thd);

    // ---- the same sound at every sample rate, and with sides that do not leak into each other
    for (int m = 0; m < kModels; ++m)
    {
        const double lev = dbuToPeak (models()[(size_t) m].clip - 3); double thd[3], top[3]; int k = 0;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            auto p = make (m, sr); thd[k] = distortion (run (*p, sine (1000, 1.2, lev, sr)).first, 1000, sr).thd;
            top[k++] = db (tone (run (*make (m, sr), sine (15000, 1.2, 0.01, sr)).first, 15000, sr), 0.01);
        }
        CHECK (std::abs (thd[0] / thd[2] - 1) < 0.1 && std::abs (thd[1] / thd[2] - 1) < 0.1, "%s: distortion by rate %.4f %.4f %.4f", models()[(size_t) m].name, thd[0], thd[1], thd[2]);
        CHECK (std::abs (top[0] - top[2]) < 0.4 && std::abs (top[1] - top[2]) < 0.4, "%s: 15 kHz by rate %.2f %.2f %.2f", models()[(size_t) m].name, top[0], top[1], top[2]);
        auto p = make (m); Buf l = sine (300, 0.5, 0.5), r (l.size(), 0.0f); p->process (l.data(), r.data(), (int) l.size()); float leak = 0; for (auto s : r) leak = std::max (leak, std::abs (s));
        CHECK (leak < 1e-6f, "%s: nothing leaks to the right (%.2g)", models()[(size_t) m].name, leak);
    }

    // ---- filters, EQ and switches do what the panel says
    auto resp = [] (int m, std::vector<std::pair<int, float>> set, double hz) { auto p = make (m); for (auto& s : set) setLocal (*p, s.first, s.second); restart (*p); return p->responseDb (hz) - make (m)->responseDb (hz); };
    CHECK (std::abs (resp (mBroadcast, { { cCastFilter, 1 } }, 120) + 3) < 0.5, "broadcast filter at 120");
    CHECK (std::abs (resp (mBroadcast, { { cCastSoft, 1 } }, 15000) + 6) < 0.5 && resp (mBroadcast, { { cCastSoft, 1 } }, 3000) > -0.7, "soft top: from 3 kHz, 6 dB down at 15 kHz");
    CHECK (std::abs (resp (mLathe, { { cLatheHigh, 4 } }, 8000) + 3) < 0.7 && resp (mLathe, { { cLatheHigh, 4 } }, 16000) < -15, "steep high cut (%.1f, %.1f)", resp (mLathe, { { cLatheHigh, 4 } }, 8000), resp (mLathe, { { cLatheHigh, 4 } }, 16000));
    CHECK (std::abs (resp (mThorn3, { { cThornLowCut, 3 } }, 80) + 18) < 1.5, "18 dB per octave (%.1f)", resp (mThorn3, { { cThornLowCut, 3 } }, 80));
    CHECK (std::abs (resp (mThorn3, { { c3Mid, 18 }, { c3MidF, 1 } }, 1200) - 18) < 0.3, "mid boost");
    CHECK (std::abs (resp (mThorn4, { { c4Hm, -12 }, { c4HmF, 4 } }, 3300) + 12) < 0.3, "high mid cut");
    CHECK (resp (mThorn4, { { c4Lm, 12 }, { c4LmQ, 1 } }, 200) < resp (mThorn4, { { c4Lm, 12 } }, 200) - 1, "Hi-Q is narrower");
    CHECK (resp (mThorn4, { { c4High, 10 }, { c4HighF, 4 } }, 18000) > 5, "high shelf");
    CHECK (resp (mThorn3, { { c3High, 10 }, { cThornEq, 0 } }, 15000) == 0, "EQ out");
    for (auto& c : table().c) if (c.kind == Kind::step && c.unit != "dB" && c.id != "model") for (size_t i = 1; i < c.steps.size(); ++i)
        CHECK (c.steps[i] == "Both" || i == 1 || (stepValue (c, (float) i) > stepValue (c, (float) i - 1)) == (stepValue (c, 2) > stepValue (c, 1)), "%s: position %zu reads %g", c.id.c_str(), i, stepValue (c, (float) i));

    // ---- the shared strip
    {
        auto p = make (mModern); p->set (pPolarity, 1); restart (*p); const auto x = sine (1000, 1.2, 0.05); const auto o = run (*p, x).first; double dot = 0; for (size_t i = 0; i < x.size(); ++i) dot += (double) x[i] * o[i];
        CHECK (dot < 0, "polarity");
        p = make (mModern); p->set (pRight, 6); restart (*p); const auto lr = run (*p, x); CHECK (std::abs (db (tone (lr.second, 1000), tone (lr.first, 1000)) - 6) < 0.1, "right offset");
        p = make (mClassic); setLocal (*p, cRidgeTap, 1); restart (*p); CHECK (std::abs (db (tone (run (*p, x).first, 1000), 0.05)) < 0.3, "the low tap keeps the level");
        p = make (mClassic); setLocal (*p, cRidgeTap, 1); restart (*p); CHECK (distortion (run (*p, sine (1000, 1.5, dbuToPeak (24))).first, 1000).thd > 1.5 * at (mClassic, 1000, 24).thd, "and pushes the amplifier");
        p = make (mSingle); p->set (pColour, 0); restart (*p); CHECK (distortion (run (*p, sine (50, 1.5, dbuToPeak (4))).first, 50).thd < 0.02, "Colour 0 is clean below clipping");
        p = make (mBroadcast); p->set (pHiss, 1); p->set (param (mBroadcast, cGain), 11); p->set (pAuto, 0); restart (*p);
        const auto h = run (*p, Buf (48000, 0.0f)).first; double e = 0; for (auto s : h) e += (double) s * s; const double got = 10 * std::log10 (e / 48000) + 3.01, want = -121 + 76 - 22;
        CHECK (std::abs (got - want) < 2, "hiss is at its rated level (%.1f dBFS, %.1f)", got, want);
        p = make (mSingle); const auto q = run (*p, Buf (4800, 0.0f)).first; bool zero = true; for (auto s : q) zero = zero && std::abs (s) < 1e-7f; CHECK (zero, "silence in, silence out");
    }
    // ---- knobs, switches and model changes do not click: while a low note plays, no sudden step
    for (int m = 0; m < kModels; ++m)
    {
        auto p = make (m); const auto x = sine (100, 2.0, 0.1); Buf l = x, r = x; const int n = table().count (m); std::uint32_t s = 7;
        for (size_t i = 0; i + 480 <= x.size(); i += 480)
        {
            if (i / 480 % 6 == 5) { s = s * 1664525u + 1013904223u; const int k = param (m, 1 + (int) ((s >> 8) % (std::uint32_t) std::max (1, n - 1))); if (n > 1) { const auto& c = table().c[(size_t) k]; p->set (k, c.lo + (c.hi - c.lo) * (float) ((s >> 16) & 255) / 255.0f); } }
            p->process (l.data() + i, r.data() + i, 480);
        }
        float step = 0; for (size_t i = 200; i < l.size(); ++i) step = std::max (step, std::abs (l[i] - 2 * l[i - 1] + l[i - 2]));
        std::printf ("%s: biggest corner while switching %.4f\n", models()[(size_t) m].name, step); CHECK (step < 0.02f, "%s: switches are quiet (%.4f)", models()[(size_t) m].name, step);
    }
    {
        auto p = make (0); const auto x = sine (100, 2.2, 0.1); Buf l = x, r = x;
        for (size_t i = 0; i + 480 <= x.size(); i += 480) { if (i / 480 % 10 == 9) p->set (pModel, (float) ((i / 480 / 10 + 1) % kModels)); p->process (l.data() + i, r.data() + i, 480); }
        float step = 0; for (size_t i = 200; i < l.size(); ++i) step = std::max (step, std::abs (l[i] - 2 * l[i - 1] + l[i - 2]));
        CHECK (step < 0.02f, "changing models is quiet (%.4f)", step);
    }
    // ---- aliasing: a loud 5 kHz note into heavy clipping, everything folded back below 16 kHz
    for (int m : { mSingle, mFoxglove, mModern })
    {
        auto p = make (m); const double f = 5003; const auto o = run (*p, sine (f, 1.3, dbuToPeak (models()[(size_t) m].clip + 9))).first;
        double worst = 0; for (int k = 5; k <= 25; ++k) { const double fold = std::abs (std::remainder (k * f, 48000.0)); if (fold < 16000) worst = std::max (worst, tone (o, fold)); }
        std::printf ("%s aliasing, 9 dB into clipping at 5 kHz: %.0f dB\n", models()[(size_t) m].name, db (worst, tone (o, f)));
        CHECK (db (worst, tone (o, f)) < -35, "%s: aliasing %.0f dB", models()[(size_t) m].name, db (worst, tone (o, f)));
    }
    // ---- presets name real controls, load, and stay near the level they came in at
    for (auto& pr : presets())
    {
        for (auto& s : pr.set) { int i = findParam (std::string (models()[(size_t) pr.model].id) + "_" + s.first); if (i < 0) i = findParam (s.first); CHECK (i >= 0, "%s: no control %s", pr.name, s.first);
                                 if (i >= 0) { const auto& c = table().c[(size_t) i]; CHECK (s.second >= c.lo && s.second <= c.hi, "%s: %s out of range", pr.name, s.first); } }
        auto p = make (pr.model); for (auto& v : presetValues (pr)) p->set (v.first, v.second); restart (*p);
        Buf x (96000); double b = 0; std::uint32_t s = 3; for (auto& v : x) { s = s * 1664525u + 1013904223u; b = 0.96 * b + 0.04 * (double) (std::int32_t) s / 2147483648.0; v = (float) (0.9 * b); }
        const auto o = run (*p, x).first; double ei = 0, eo = 0; for (size_t i = 0; i < x.size(); ++i) { ei += x[i] * x[i]; eo += o[i] * o[i]; }
        const double change = 10 * std::log10 (eo / ei); std::printf ("  preset %-28s %+.1f dB\n", pr.name, change);
        CHECK (std::abs (change) < 7, "%s: level %+.1f dB", pr.name, change);
    }
    {   // cost: all of Thornbeck Four, stereo
        auto p = make (mThorn4); for (int k : { (int) c4Low, (int) c4Lm, (int) c4Hm, (int) c4High }) setLocal (*p, k, 6); setLocal (*p, cThornLowCut, 2); setLocal (*p, cThornHighCut, 2);
        const auto a = std::chrono::steady_clock::now(); run (*p, sine (200, 10, 0.3), 128); const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - a).count();
        std::printf ("Thornbeck Four with everything on: %.2f%% of one core at 48 kHz stereo\n", ms / 100);
    }
    std::printf ("%.1f s\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    std::printf (fails == 0 ? "EngineTest passed\n" : "EngineTest: %d failed\n", fails);
    return fails == 0 ? 0 : 1;
}
