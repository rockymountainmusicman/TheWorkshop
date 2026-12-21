#pragma once

// uFEQ: a fine-tune parametric EQ with 32 bands (JUCE-free so it can be tested on its own).
//
// Every band has its own type, frequency, gain, width (Q) and channel:
//   types     Bell, Analog Bell (the width narrows as the gain grows, like a console EQ), Low Shelf, High Shelf,
//             High Pass, Low Pass (6 to 48 dB / octave), Notch, Band Pass, Tilt (a seesaw around the frequency)
//   channel   Stereo (both sides), Mid, Side, Left or Right: mid / side bands work on (L + R) / 2 and (L - R) / 2,
//             so a side-only cut never touches the mono sum
// Bands run one after another; with every band off (or at 0 dB) the EQ is bit-transparent.
#include <algorithm>
#include <cmath>
#include <complex>

namespace ufeq
{
    constexpr double pi = 3.14159265358979323846;
    constexpr int kNumBands = 32;

    enum Type { bell = 0, analogBell, lowShelf, highShelf, highPass, lowPass, notch, bandPass, tilt };
    constexpr int kNumTypes = 9;
    inline const char* typeName (int t)
    {
        static const char* n[kNumTypes] = { "Bell", "Analog Bell", "Low Shelf", "High Shelf", "High Pass", "Low Pass", "Notch", "Band Pass", "Tilt" };
        return n[std::clamp (t, 0, kNumTypes - 1)];
    }
    inline bool hasGain (int t) { return t == bell || t == analogBell || t == lowShelf || t == highShelf || t == tilt; }
    inline bool hasSlope (int t) { return t == highPass || t == lowPass; }

    enum Channel { stereo = 0, mid, side, left, right };
    constexpr int kNumChannels = 5;
    inline const char* channelName (int c) { static const char* n[kNumChannels] = { "Stereo", "Mid", "Side", "Left", "Right" }; return n[std::clamp (c, 0, kNumChannels - 1)]; }

    constexpr int kNumSlopes = 6;
    inline int slopeDb (int i) { static const int s[kNumSlopes] = { 6, 12, 18, 24, 36, 48 }; return s[std::clamp (i, 0, kNumSlopes - 1)]; }

    struct Band
    {
        bool   on = false;
        int    type = bell;
        double freq = 1000.0, gainDb = 0.0, q = 1.0;
        int    slope = 1;              // 12 dB / oct
        int    channel = stereo;
        bool operator== (const Band& o) const { return on == o.on && type == o.type && freq == o.freq && gainDb == o.gainDb && q == o.q && slope == o.slope && channel == o.channel; }
    };

    // a default spread of frequencies for the 32 bands (20 Hz .. 20 kHz, log)
    inline double defaultFreq (int i) { return 20.0 * std::pow (1000.0, (double) i / (double) (kNumBands - 1)); }

    struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

    inline Coefs norm (double b0, double b1, double b2, double a0, double a1, double a2) { return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 }; }

    // up to 4 second-order sections per band (48 dB / octave)
    struct Design { Coefs s[4]; int n = 0; };

    inline Design design (const Band& b, double fs)
    {
        Design d;
        if (! b.on) return d;
        const double f = std::clamp (b.freq, 10.0, fs * 0.49), q = std::clamp (b.q, 0.05, 40.0);
        const double w = 2 * pi * f / fs, c = std::cos (w), s = std::sin (w);
        auto add = [&d] (Coefs k) { if (d.n < 4) d.s[d.n++] = k; };
        switch (b.type)
        {
            case bell: case analogBell:
            {
                if (std::abs (b.gainDb) < 1e-9) break;
                double qq = q;
                if (b.type == analogBell) qq = q * (0.6 + 0.4 * std::abs (b.gainDb) / 6.0);    // narrower when pushed harder
                const double A = std::pow (10.0, b.gainDb / 40.0), al = s / (2 * qq);
                add (norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A));
                break;
            }
            case lowShelf: case highShelf: case tilt:
            {
                if (std::abs (b.gainDb) < 1e-9) break;
                const bool lowSide = b.type == lowShelf;
                const double g = b.type == tilt ? b.gainDb * 0.5 : b.gainDb;      // tilt: + half above, - half below
                const double A = std::pow (10.0, g / 40.0), al = s / (2 * std::min (q, 2.0)), sq = 2 * std::sqrt (A) * al;
                if (lowSide)
                    add (norm (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                               (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq));
                else
                {
                    add (norm (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                               (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq));
                    if (b.type == tilt)       // the matching low-shelf cut
                    {
                        const double B = 1.0 / A, sq2 = 2 * std::sqrt (B) * al;
                        add (norm (B * ((B + 1) - (B - 1) * c + sq2), 2 * B * ((B - 1) - (B + 1) * c), B * ((B + 1) - (B - 1) * c - sq2),
                                   (B + 1) + (B - 1) * c + sq2, -2 * ((B - 1) + (B + 1) * c), (B + 1) + (B - 1) * c - sq2));
                    }
                }
                break;
            }
            case highPass: case lowPass:
            {
                const bool hp = b.type == highPass;
                const int order = slopeDb (b.slope) / 6;
                // Butterworth: pole angles; the band's Q shapes the sharpest section (0.707 = flat)
                const int pairs = order / 2;
                if (order % 2 == 1)
                {
                    const double k = std::tan (w / 2);
                    if (hp) add ({ 1 / (1 + k), -1 / (1 + k), 0, (k - 1) / (k + 1), 0 });
                    else    add ({ k / (1 + k), k / (1 + k), 0, (k - 1) / (k + 1), 0 });
                }
                for (int i = 0; i < pairs; ++i)
                {
                    double sq = 1.0 / (2.0 * std::sin (pi * (2.0 * i + 1.0) / (2.0 * order)));
                    if (i == 0) sq *= q / 0.7071;                    // resonance on the sharpest section
                    const double al = s / (2 * sq);
                    if (hp) add (norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al));
                    else    add (norm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al));
                }
                break;
            }
            case notch:
            {
                const double al = s / (2 * q);
                add (norm (1, -2 * c, 1, 1 + al, -2 * c, 1 - al));
                break;
            }
            case bandPass:
            {
                const double al = s / (2 * q);
                add (norm (al, 0, -al, 1 + al, -2 * c, 1 - al));
                break;
            }
        }
        return d;
    }

    // magnitude in dB of a band design at a frequency (for the curve)
    inline double responseDb (const Design& d, double fs, double f)
    {
        const std::complex<double> z1 = std::polar (1.0, -2 * pi * f / fs), z2 = z1 * z1;
        std::complex<double> h = 1.0;
        for (int i = 0; i < d.n; ++i)
        {
            const auto& k = d.s[i];
            h *= (k.b0 + k.b1 * z1 + k.b2 * z2) / (1.0 + k.a1 * z1 + k.a2 * z2);
        }
        return 20.0 * std::log10 (std::max (std::abs (h), 1e-9));
    }

    struct Section
    {
        Coefs k; double z1 = 0, z2 = 0;
        double process (double x) { const double y = k.b0 * x + z1; z1 = k.b1 * x - k.a1 * y + z2; z2 = k.b2 * x - k.a2 * y; return y; }
    };

    class Equalizer
    {
    public:
        void prepare (double sampleRate) { fs = sampleRate; for (auto& st : state) for (auto& ch : st) for (auto& s : ch) s.z1 = s.z2 = 0; for (auto& b : cur) b = {}; for (auto& b : tgt) b = {}; dirty = true; }

        void setBand (int i, const Band& b)
        {
            if (i < 0 || i >= kNumBands) return;
            if (cur[i] == b && ! dirty) return;
            const bool reshape = cur[i].type != b.type || cur[i].slope != b.slope || cur[i].on != b.on || cur[i].channel != b.channel;
            cur[i] = b;
            des[i] = design (b, fs);
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < 4; ++s)
                {
                    state[i][c][s].k = s < des[i].n ? des[i].s[s] : Coefs {};
                    if (reshape) state[i][c][s].z1 = state[i][c][s].z2 = 0;
                }
        }
        void doneUpdating() { dirty = false; for (int i = 0; i < kNumBands; ++i) tgt[i] = cur[i]; }

        // For automation: switches (on, type, slope, channel) jump, but frequency, gain and Q glide to the
        // new value (see glide()), so moving a band doesn't click or overshoot.
        void setTarget (int i, const Band& b)
        {
            if (i < 0 || i >= kNumBands) return;
            tgt[i] = b;
            const auto& c = cur[i];
            if (dirty || c.on != b.on || c.type != b.type || c.slope != b.slope || c.channel != b.channel) setBand (i, b);
        }

        // moves every band a step of `samples` toward its target (about 15 ms to get there); call it every few samples
        void glide (int samples)
        {
            const double a = 1.0 - std::exp (-(double) samples / (kGlideSeconds * fs));
            for (int i = 0; i < kNumBands; ++i)
            {
                const Band& t = tgt[i];
                if (cur[i] == t) continue;
                Band b = cur[i];
                const double lf = std::log (std::max (b.freq, 1.0)), tf = std::log (std::max (t.freq, 1.0));
                const double lq = std::log (std::max (b.q, 0.01)),  tq = std::log (std::max (t.q, 0.01));
                if (std::abs (tf - lf) < 1e-4 && std::abs (t.gainDb - b.gainDb) < 1e-3 && std::abs (tq - lq) < 1e-4) b = t;
                else
                {
                    b.freq = std::exp (lf + a * (tf - lf));
                    b.gainDb += a * (t.gainDb - b.gainDb);
                    b.q = std::exp (lq + a * (tq - lq));
                }
                setBand (i, b);
            }
        }
        static constexpr double kGlideSeconds = 0.015;
        static constexpr int kGlideStep = 16;

        const Design& bandDesign (int i) const { return des[std::clamp (i, 0, kNumBands - 1)]; }

        void process (float& lf, float& rf)
        {
            double l = lf, r = rf;
            for (int i = 0; i < kNumBands; ++i)
            {
                const int n = des[i].n;
                if (n == 0) continue;
                auto run = [&] (int c, double x) { for (int s = 0; s < n; ++s) x = state[i][c][s].process (x); return x; };
                switch (cur[i].channel)
                {
                    case stereo: l = run (0, l); r = run (1, r); break;
                    case left:   l = run (0, l); break;
                    case right:  r = run (1, r); break;
                    case mid:  { double m = 0.5 * (l + r), sd = 0.5 * (l - r); m = run (0, m); l = m + sd; r = m - sd; break; }
                    case side: { double m = 0.5 * (l + r), sd = 0.5 * (l - r); sd = run (1, sd); l = m + sd; r = m - sd; break; }
                    default: break;
                }
            }
            lf = (float) l; rf = (float) r;
        }

    private:
        double fs = 48000.0;
        Band cur[kNumBands], tgt[kNumBands];
        Design des[kNumBands];
        Section state[kNumBands][2][4];
        bool dirty = true;
    };
}
