#include "SculptDsp.h"
#include "IrLibrary.h"
#include <cstdio>
#include <vector>

using namespace sculpt;
static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } } while (0)

static double eqGainDb (const EqSettings& s, double fs, double f)
{
    const auto e = makeEq (fs, s);
    return magnitudeDb (e.lowB, fs, f) + magnitudeDb (e.lowA, fs, f) + magnitudeDb (e.hiB, fs, f) + magnitudeDb (e.hiA, fs, f);
}

int main()
{
    const double fs = 48000.0;

    // 1. flat when everything is at zero
    {
        EqSettings s;
        double worst = 0.0;
        for (double f : { 30.0, 100.0, 1000.0, 8000.0, 16000.0 }) worst = std::max (worst, std::abs (eqGainDb (s, fs, f)));
        std::printf ("flat EQ worst deviation %.4f dB\n", worst);
        CHECK (worst < 0.001, "EQ is flat at zero");
    }

    // 2. low boost / attenuation alone
    {
        EqSettings s; s.lowFreq = 60.0; s.lowBoost = 10.0;
        const double a = eqGainDb (s, fs, 20.0), b = eqGainDb (s, fs, 1000.0);
        std::printf ("low boost 10: 20 Hz %+.2f dB, 1 kHz %+.2f dB\n", a, b);
        CHECK (a > 12.5 && a < 15.5, "low boost reaches about +13.5 dB");
        CHECK (std::abs (b) < 0.2, "low boost leaves 1 kHz alone");

        EqSettings t; t.lowFreq = 100.0; t.lowAtten = 10.0;
        const double c = eqGainDb (t, fs, 20.0), d = eqGainDb (t, fs, 5000.0);
        std::printf ("low atten 10 @100: 20 Hz %+.2f dB, 5 kHz %+.2f dB\n", c, d);
        CHECK (c < -14.5 && c > -17.5, "low attenuation reaches about -16 dB");
        CHECK (std::abs (d) < 0.2, "low attenuation leaves highs alone");
    }

    // 3. the boost + cut trick: bump in the lows, dip above
    {
        EqSettings s; s.lowFreq = 60.0; s.lowBoost = 7.0; s.lowAtten = 7.0;
        double peak = -99, peakF = 0, dip = 99, dipF = 0;
        for (double f = 15.0; f < 600.0; f *= 1.03)
        {
            const double g = eqGainDb (s, fs, f);
            if (f < 70.0 && g > peak) { peak = g; peakF = f; }
            if (f >= 70.0 && g < dip) { dip = g; dipF = f; }
        }
        std::printf ("boost+cut 7/7 @60 Hz: bump %+.2f dB at %.0f Hz, dip %+.2f dB at %.0f Hz\n", peak, peakF, dip, dipF);
        CHECK (peak > 0.3, "boost + cut gives a bump in the lows");
        CHECK (dip < -2.0 && dipF > 60.0 && dipF < 250.0, "boost + cut gives a dip above the bump");
    }

    // 4. high boost with variable bandwidth
    {
        EqSettings narrow; narrow.hiBoostFreq = 8000.0; narrow.hiBoost = 10.0; narrow.bandwidth = 0.0;
        EqSettings broad = narrow; broad.bandwidth = 10.0;
        const double pn = eqGainDb (narrow, fs, 8000.0), pb = eqGainDb (broad, fs, 8000.0);
        const double sn = eqGainDb (narrow, fs, 4000.0), sb = eqGainDb (broad, fs, 4000.0);
        std::printf ("hi boost 10: peak narrow %+.2f broad %+.2f; at 4 kHz narrow %+.2f broad %+.2f\n", pn, pb, sn, sb);
        CHECK (pn > 17.0 && pn < 19.0 && pb > 17.0 && pb < 19.0, "high boost peaks at about +18 dB");
        CHECK (sb > sn + 3.0, "broad setting affects frequencies away from the centre more");
    }

    // 5. high attenuation shelf and the 20 kHz position at low sample rates
    {
        EqSettings s; s.hiAttenFreq = 10000.0; s.hiAtten = 10.0;
        const double hi = eqGainDb (s, fs, 20000.0), lo = eqGainDb (s, fs, 1000.0);
        std::printf ("hi atten 10 @10k: 20 kHz %+.2f dB, 1 kHz %+.2f dB\n", hi, lo);
        CHECK (hi < -13.0, "high attenuation reaches about -16 dB at the top");
        CHECK (std::abs (lo) < 0.3, "high attenuation leaves the mids alone");
        EqSettings t; t.hiAttenFreq = 20000.0; t.hiAtten = 10.0;
        CHECK (std::abs (eqGainDb (t, 44100.0, 1000.0)) < 0.01, "20 kHz shelf is skipped at 44.1 kHz instead of going unstable");
    }

    // 6. stability and time-domain check of the streaming EQ
    {
        EqSettings s; s.lowBoost = 10; s.lowAtten = 3; s.hiBoost = 10; s.bandwidth = 0; s.hiAtten = 10; s.hiBoostFreq = 16000.0;
        PassiveEq eq; eq.prepare (44100.0); eq.setSettings (s);
        double mx = 0.0;
        for (int i = 0; i < 200000; ++i) mx = std::max (mx, std::abs (eq.process (i & 1, (i % 97) == 0 ? 1.0 : 0.0)));
        std::printf ("EQ impulse train max output %.3f\n", mx);
        CHECK (mx < 50.0 && std::isfinite (mx), "EQ is stable");
    }

    // 7. tube stage
    {
        const double d0 = Tube::process (0.3, 0.0), small = Tube::process (0.001, 0.5) / 0.001;
        std::printf ("tube: bypass %.3f, small-signal gain %.3f\n", d0, small);
        CHECK (d0 == 0.3, "tube drive 0 is a bypass");
        CHECK (std::abs (small - 1.0) < 0.02, "tube keeps unity gain for small signals");
        // second harmonic from a sine
        const int n = 4800; double a1 = 0, b1 = 0, a2 = 0, b2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const double x = 0.5 * std::sin (2 * pi * 10.0 * i / n), y = Tube::process (x, 0.6);
            a1 += y * std::sin (2 * pi * 10.0 * i / n); b1 += y * std::cos (2 * pi * 10.0 * i / n);
            a2 += y * std::sin (2 * pi * 20.0 * i / n); b2 += y * std::cos (2 * pi * 20.0 * i / n);
        }
        const double h1 = std::hypot (a1, b1), h2 = std::hypot (a2, b2);
        std::printf ("tube 2nd harmonic %.1f dB below fundamental\n", 20 * std::log10 (h1 / h2));
        CHECK (h2 > 0.0 && 20 * std::log10 (h1 / h2) < 45.0, "tube adds audible 2nd harmonic at high drive");
    }

    // 8. IR shaping
    {
        const double sr = 48000.0;
        std::vector<std::vector<float>> ir (2, std::vector<float> (24000, 1.0f));   // 0.5 s of constant 1 (easy to read)
        ir[1].assign (24000, 0.5f);

        IrShape none;
        auto same = shapeIr (ir, sr, none);
        CHECK (same.size() == 2 && same[0].size() == 24000 && same[0][12345] == 1.0f && same[1][10] == 0.5f, "default shaping leaves the IR unchanged");

        IrShape a; a.attackMs = 20.0;
        auto at = shapeIr (ir, sr, a);
        std::printf ("attack 20 ms: sample0 %.3f, mid %.3f, after %.3f\n", at[0][0], at[0][480], at[0][2000]);
        CHECK (at[0][0] < 0.001 && at[0][480] > 0.4 && at[0][480] < 0.6 && at[0][2000] == 1.0f, "attack fades in over the set time");

        IrShape p; p.predelayMs = 10.0;
        auto pd = shapeIr (ir, sr, p);
        CHECK (pd[0].size() == 24000 + 480 && pd[0][479] == 0.0f && pd[0][480] == 1.0f && pd[1].size() == pd[0].size(), "pre-delay adds silence in front on every channel");

        IrShape d; d.decayPercent = 50.0;
        auto de = shapeIr (ir, sr, d);
        const double t60 = decayT60 (50.0);
        const size_t at60 = (size_t) (t60 * sr);
        std::printf ("decay 50%%: T60 %.3f s, level at T60 %.5f (expect 0.001)\n", t60, at60 < de[0].size() ? de[0][at60] : -1.0f);
        CHECK (at60 < de[0].size() && std::abs (de[0][at60] - 0.001) < 0.0002, "decay envelope falls 60 dB at the T60");
        CHECK (decayT60 (20.0) < decayT60 (80.0), "lower decay percentage = shorter tail");

        IrShape m; m.forceMono = true;
        auto mo = shapeIr (ir, sr, m);
        CHECK (mo.size() == 1 && std::abs (mo[0][100] - 0.75f) < 1e-6, "force mono sums channels");

        std::vector<std::vector<float>> three (3, std::vector<float> (10, 1.0f));
        CHECK (shapeIr (three, sr, none).size() == 2, "only the first two channels of a multichannel IR are used");
        CHECK (shapeIr ({}, sr, none).empty(), "empty IR is handled");
    }

    // 9. IR time: start trim, size and length
    {
        const double sr = 48000.0;
        std::vector<std::vector<float>> ir (1, std::vector<float> (48000));
        for (size_t i = 0; i < ir[0].size(); ++i) ir[0][i] = (float) i;            // a ramp: easy to see what was kept
        IrShape t; t.startMs = 100.0;
        auto tr = shapeIr (ir, sr, t);
        CHECK (tr[0].size() == 48000 - 4800 && tr[0][0] == 4800.0f, "start trim removes the first 100 ms");
        IrShape l; l.lengthMs = 250.0;
        auto ln = shapeIr (ir, sr, l);
        CHECK (ln[0].size() == 12000 && ln[0][100] == 100.0f && ln[0].back() < 1.0f, "length keeps 250 ms and fades the end to silence");
        IrShape z; z.sizePercent = 200.0;
        auto sz = shapeIr (ir, sr, z);
        CHECK (sz[0].size() == 96000 && std::abs (sz[0][48000] - 24000.0f) < 1.0f, "size 200 % makes the IR twice as long");
        IrShape h; h.sizePercent = 50.0;
        auto hz = shapeIr (ir, sr, h);
        CHECK (hz[0].size() == 24000, "size 50 % halves the IR");
        IrShape all; all.lengthMs = 5000.0;
        CHECK (shapeIr (ir, sr, all)[0].size() == 48000, "a length longer than the IR keeps all of it");
        std::printf ("IR time: trim %zu, length %zu, size x2 %zu, size x0.5 %zu samples\n", tr[0].size(), ln[0].size(), sz[0].size(), hz[0].size());
    }

    // 9b. gated decay: the tail becomes a wall that is shut at the decay (gate) time
    {
        const double sr = 48000.0;
        std::vector<std::vector<float>> ir (2, std::vector<float> (48000));
        unsigned seed = 1;
        for (size_t i = 0; i < ir[0].size(); ++i)
            for (auto& c : ir)
            {
                seed = seed * 1664525u + 1013904223u;
                c[i] = (float) ((((double) (seed >> 8) / 16777216.0) * 2.0 - 1.0) * std::exp (-6.9 * (double) i / sr));   // T60 = 1 s
            }
        auto rmsDb = [] (const std::vector<float>& x, size_t from, size_t len)
        {
            double e = 0.0;
            for (size_t i = from; i < from + len && i < x.size(); ++i) e += (double) x[i] * x[i];
            return 10.0 * std::log10 (e / (double) len + 1.0e-30);
        };

        IrShape off; off.decayPercent = 60.0;
        IrShape zero = off; zero.gatePercent = 0.0;
        CHECK (shapeIr (ir, sr, off)[0] == shapeIr (ir, sr, zero)[0], "gate at 0 % leaves the decay exactly as before");

        IrShape w; w.decayPercent = 75.0; w.gatePercent = 100.0;
        const double gt = gateTime (75.0);
        auto g = shapeIr (ir, sr, w);
        const size_t close = (size_t) std::llround (gt * sr);
        const double early = rmsDb (g[0], 2400, 2400), late = rmsDb (g[0], close - 4800, 2400);
        const double natEarly = rmsDb (ir[0], 2400, 2400), natLate = rmsDb (ir[0], close - 4800, 2400);
        std::printf ("gate 100 %%, time %.0f ms: early %.1f dB, late %.1f dB (natural tail %.1f -> %.1f dB), %zu samples\n",
                     gt * 1000.0, early, late, natEarly, natLate, g[0].size());
        CHECK (std::abs (early - late) < 1.5, "a full gate holds the tail level (a wall)");
        CHECK (g[0].size() == close && g[1].size() == close, "the IR ends where the gate shuts");
        CHECK (std::abs (rmsDb (g[0], close - 720, 480) - late) < 2.0 && std::abs (g[0].back()) < 1.0e-3, "the gate closes with a hard (3 ms) but click-free edge");

        IrShape half = w; half.gatePercent = 50.0;
        auto h = shapeIr (ir, sr, half);
        auto o = shapeIr (ir, sr, IrShape { 0, 0, 75.0 });                       // same decay setting, no gate
        const double hFall = rmsDb (h[0], 2400, 2400) - rmsDb (h[0], 9600, 2400), oFall = rmsDb (o[0], 2400, 2400) - rmsDb (o[0], 9600, 2400);
        const double wFall = rmsDb (g[0], 2400, 2400) - rmsDb (g[0], 9600, 2400);
        std::printf ("fall 50-200 ms: no gate %.1f dB, gate 50 %% %.1f dB, gate 100 %% %.1f dB\n", oFall, hFall, wFall);
        CHECK (hFall < oFall - 3.0 && hFall > wFall + 3.0, "a half gate is between the plain decay and the wall");
        CHECK (h[0].size() == close, "a half gate also shuts at the gate time");

        IrShape longer = w; longer.decayPercent = 100.0;
        CHECK (shapeIr (ir, sr, longer)[0].size() == ir[0].size(), "a gate longer than the IR keeps all of it");
        CHECK (gateTime (40.0) < gateTime (80.0), "lower decay = earlier gate");
    }

    // 10. IR library: left / right pairs and folders
    {
        using namespace irlib;
        std::string base;
        CHECK (sideOf ("Cab 412_L", base) == 0 && base == "Cab 412", "_L is left");
        CHECK (sideOf ("Hall Right", base) == 1 && base == "Hall", "' Right' is right");
        CHECK (sideOf ("Room-r", base) == 1 && base == "Room", "-r is right");
        CHECK (sideOf ("Room (L)", base) == 0 && base == "Room", "(L) is left");
        CHECK (sideOf ("Metal", base) == -1, "no marker");
        CHECK (sideOf ("Hall", base) == -1, "Hall does not end in a marker word");
        CHECK (sideOf ("L", base) == -1, "a bare L is not a pair half");
        CHECK (sideOf ("Bright Room", base) == -1 && sideOf ("Bright", base) == -1, "words ending in right are not pair halves");
        auto e = collate ({ "C:\\IRs\\Cab_L.wav", "C:\\IRs\\Cab_R.wav", "C:\\IRs\\Plate.wav", "C:\\IRs\\Spring Left.wav",
                            "C:\\IRs\\Sub\\Cab_L.wav", "C:\\IRs\\Sub\\Cab_R.wav", "C:\\IRs\\Odd_R.wav" });
        for (auto& x : e) std::printf ("  entry '%s' in '%s' %s\n", x.name.c_str(), x.folder.c_str(), x.isPair() ? "(pair)" : "");
        CHECK (e.size() == 5, "7 files collate into 5 entries (2 pairs, 3 single)");
        int pairs = 0; for (auto& x : e) pairs += x.isPair() ? 1 : 0;
        CHECK (pairs == 2, "pairs in different folders stay separate");
        CHECK (partnerOf ("/x/Cab_L.wav", { "/x/Cab_R.wav", "/y/Cab_R.wav" }) == "/x/Cab_R.wav", "partner found in the same folder");
        CHECK (partnerOf ("/x/Cab.wav", { "/x/Cab_R.wav" }).empty(), "no partner for a file without a marker");
    }

    if (failures == 0) std::printf ("All DSP tests passed\n");
    return failures == 0 ? 0 : 1;
}
