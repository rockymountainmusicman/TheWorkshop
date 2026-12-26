#pragma once

// A Baxandall style tone control: bass, middle and treble, one knob each (JUCE-free, and free of the rest of LevelTheField,
// so other plugins can use this one file).
//
// Bass is the transfer function of Peter Baxandall's feedback bass control: a pot between two equal resistors, with a
// capacitor across each half of its track. That gives the control its character: the slopes are gentle (always under
// 6 dB / octave), a boost and a cut of the same size mirror each other, a bigger move reaches further toward the middle, and
// just past the shelf there is a slight dip (under 1 dB) that keeps a bass boost from sounding thick.
// Treble is the same function mirrored in frequency. Middle is one very wide bell.
// The three run one after another, so the knobs do not load each other as they do in the one-stage circuit.
// With a knob at 0 its section is exactly a wire.
#include <algorithm>
#include <cmath>
#include <complex>

namespace baxandall
{
    constexpr double kMaxDb = 12.0;
    constexpr double kBassHz = 150.0, kMidHz = 800.0, kTrebleHz = 4000.0;   // bass and treble: where a 12 dB boost has reached 6 dB
    constexpr double kMidQ = 0.5;

    struct Settings
    {
        double bassDb = 0.0, midDb = 0.0, trebleDb = 0.0;
        bool operator== (const Settings& o) const { return bassDb == o.bassDb && midDb == o.midDb && trebleDb == o.trebleDb; }
    };

    struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct Design { Coefs s[3]; };   // bass, middle, treble

    // H(s) = (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2), with s in units of the frequency f0 (exact at f0 after the transform)
    inline Coefs bilinear (double n0, double n1, double n2, double d0, double d1, double d2, double f0, double fs)
    {
        const double k = 1.0 / std::tan (3.14159265358979323846 * std::min (f0, fs * 0.45) / fs), kk = k * k;
        const double a0 = d0 + d1 * k + d2 * kk;
        return { (n0 + n1 * k + n2 * kk) / a0, 2 * (n0 - n2 * kk) / a0, (n0 - n1 * k + n2 * kk) / a0,
                 2 * (d0 - d2 * kk) / a0, (d0 - d1 * k + d2 * kk) / a0 };
    }

    // The bass circuit with 1 for the end resistors and P for the pot. The wiper splits the pot into xP and (1 - x)P, each with
    // the capacitor C across it: H = (1 + Z(1 - x)) / (1 + Z(x)), Z(y) = yP / (1 + s yPC). At DC H = (1 + (1 - x)P) / (1 + xP).
    inline Coefs shelf (double gainDb, double f0, bool treble, double fs)
    {
        const double g = std::pow (10.0, std::clamp (gainDb, -kMaxDb, kMaxDb) / 20.0);
        constexpr double P = 10.0, C = 0.216;
        const double x = (1.0 + P - g) / (P * (1.0 + g));
        const double tx = x * P * C, ty = (1.0 - x) * P * C;
        const double n0 = 1.0 + (1.0 - x) * P, d0 = 1.0 + x * P;
        // (n0 + ty s)(1 + tx s) over (d0 + tx s)(1 + ty s)
        const double n[3] = { n0, ty + n0 * tx, tx * ty }, d[3] = { d0, tx + d0 * ty, tx * ty };
        return treble ? bilinear (n[2], n[1], n[0], d[2], d[1], d[0], f0, fs)
                      : bilinear (n[0], n[1], n[2], d[0], d[1], d[2], f0, fs);
    }

    inline Coefs middle (double gainDb, double fs)
    {
        const double A = std::pow (10.0, std::clamp (gainDb, -kMaxDb, kMaxDb) / 40.0);
        return bilinear (1, A / kMidQ, 1, 1, 1 / (A * kMidQ), 1, kMidHz, fs);
    }

    inline Design design (const Settings& t, double fs)
    {
        Design d;
        if (t.bassDb != 0.0)   d.s[0] = shelf (t.bassDb, kBassHz, false, fs);
        if (t.midDb != 0.0)    d.s[1] = middle (t.midDb, fs);
        if (t.trebleDb != 0.0) d.s[2] = shelf (t.trebleDb, kTrebleHz, true, fs);
        return d;
    }

    // magnitude in dB at a frequency (for the curve)
    inline double responseDb (const Design& d, double fs, double f)
    {
        const std::complex<double> z1 = std::polar (1.0, -2 * 3.14159265358979323846 * f / fs), z2 = z1 * z1;
        std::complex<double> h = 1.0;
        for (const auto& k : d.s) h *= (k.b0 + k.b1 * z1 + k.b2 * z2) / (1.0 + k.a1 * z1 + k.a2 * z2);
        return 20.0 * std::log10 (std::max (std::abs (h), 1e-9));
    }

    // Stereo. Call setTarget once a block and glide every few samples: the knobs move to their new place in about 15 ms, and
    // switching off is the same as gliding every knob to 0, so neither clicks.
    class ToneControl
    {
    public:
        void prepare (double sampleRate, const Settings& start)
        {
            fs = sampleRate;
            cur = tgt = start;
            des = next = design (cur, fs);
            left = 0;
            for (auto& ch : z) for (auto& s : ch) s[0] = s[1] = 0.0;
            idle = cur == Settings {};
        }

        void setTarget (const Settings& t) { tgt = t; if (! (tgt == Settings {})) idle = false; }

        void glide (int samples)
        {
            if (idle) return;
            if (cur == tgt && left == 0)
            {
                // at 0 and the filters have rung out: stop, and pass the sound through untouched
                if (cur == Settings {})
                {
                    double most = 0.0;
                    for (auto& ch : z) for (auto& s : ch) most = std::max ({ most, std::abs (s[0]), std::abs (s[1]) });
                    if (most < 1e-9) { idle = true; for (auto& ch : z) for (auto& s : ch) s[0] = s[1] = 0.0; }
                }
                return;
            }
            const double a = 1.0 - std::exp (-(double) samples / (0.015 * fs));
            auto step = [a] (double& c, double t) { c = std::abs (t - c) < 1e-3 ? t : c + a * (t - c); };
            step (cur.bassDb, tgt.bassDb); step (cur.midDb, tgt.midDb); step (cur.trebleDb, tgt.trebleDb);
            next = design (cur, fs);
            left = std::max (1, samples);
        }

        void process (float& l, float& r)
        {
            if (idle) return;
            if (left > 0) ramped();
            l = (float) run (0, l);
            r = (float) run (1, r);
        }

        bool isIdle() const { return idle; }

    private:
        // Slides the filters to the next design sample by sample. Between two stable filters of this kind every step is stable.
        void ramped()
        {
            const double a = 1.0 / (double) left--;
            for (int i = 0; i < 3; ++i)
            {
                auto& c = des.s[i];
                const auto& n = next.s[i];
                if (left == 0) { c = n; continue; }
                c.b0 += a * (n.b0 - c.b0); c.b1 += a * (n.b1 - c.b1); c.b2 += a * (n.b2 - c.b2);
                c.a1 += a * (n.a1 - c.a1); c.a2 += a * (n.a2 - c.a2);
            }
        }

        double run (int ch, double x)
        {
            for (int i = 0; i < 3; ++i)
            {
                const auto& k = des.s[i];
                auto& s = z[ch][i];
                const double y = k.b0 * x + s[0];
                s[0] = k.b1 * x - k.a1 * y + s[1];
                s[1] = k.b2 * x - k.a2 * y;
                x = y;
            }
            return x;
        }

        double fs = 48000.0;
        Settings cur, tgt;
        Design des, next;
        int left = 0;               // samples until des has reached next
        double z[2][3][2] = {};
        bool idle = true;
    };
}
