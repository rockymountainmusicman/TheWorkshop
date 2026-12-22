#pragma once
// WheelMotion: SpaceWheel's motion, made small enough to sit under any modulation effect.
// JUCE-free, no allocation after prepare(), at most a fraction of a millisecond of delay. Matches Wheel() in the 3D effects demo page.
//
// Five tiny spaces sit on a wheel. The sound is always moving from one to the next with an equal-power fade, and the
// right ear runs ahead of the left, as in SpaceWheel. Around it blows a breeze: slow waves whose lengths never line up,
// so the pattern doesn't repeat. It changes the wheel's pace, the distance to each ear (a trace of Doppler), the treble
// the air takes away, the level, the balance of near and room sound, and, through drift(), the host effect's own speed.
//
// Use:  prepare (sampleRate);
//       each block:  lfoRate *= motion.drift (amount);          // before the effect
//                    motion.process (l, r, n, amount, 2.5f);    // on the wet signal, after the effect
// amount 0 is an exact bypass once the short fade has finished, so an "off" default leaves finished songs unchanged.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

class WheelMotion
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        int need = 1; while (need < (int) (0.033 * sr) + 4) need <<= 1;
        mask = need - 1; bl.assign ((size_t) need, 0.0f); br.assign ((size_t) need, 0.0f);
        static const float ms[5][3] = { { 3.1f, 7.9f, 13.7f }, { 4.3f, 11.3f, 17.9f }, { 5.9f, 9.7f, 23.3f }, { 2.3f, 14.9f, 19.1f }, { 6.7f, 12.1f, 26.9f } };
        static const float skew[5] = { 1.13f, 0.91f, 1.07f, 0.87f, 1.19f };
        for (int s = 0; s < 5; ++s) for (int t = 0; t < 3; ++t)
        {
            tapL[s][t] = (int) std::lround (ms[s][t] * sr / 1000.0);
            tapR[s][t] = (int) std::lround (ms[s][t] * skew[s] * sr / 1000.0);
        }
        static const float tone48[5] = { 0.62f, 0.3f, 0.45f, 0.8f, 0.22f };       // set at 48 kHz, kept the same in Hz elsewhere
        for (int s = 0; s < 5; ++s) tone[s] = (float) (1.0 - std::pow (1.0 - tone48[s], 48000.0 / sr));
        air = (float) (1.0 - std::pow (1.0 - 0.45, 48000.0 / sr));
        reset();
    }

    void reset()
    {
        std::fill (bl.begin(), bl.end(), 0.0f); std::fill (br.begin(), br.end(), 0.0f); lp.fill (0.0f);
        w = 0; units = time = 0.0; level = airL = airR = 0.0f; left = 0; gl = gainsAt (0.0); gr = gainsAt (0.5); ear = earsAt (0.0f);
    }

    // Speed multiplier for the host effect: 1 = unchanged, at most 25 % either way at full amount.
    float drift (float amount) const { return (float) (1.0 + amount * 0.25 * breeze (4)); }

    void process (float* l, float* r, int n, float amount, float stepSeconds, float spread = 0.5f)
    {
        if (amount <= 0.0f && level < 1.0e-5f) { level = 0.0f; left = 0; return; }   // exact bypass
        for (int i = 0; i < n; ++i)
        {
            if (left == 0)                                                          // new targets every 128 samples, whatever the host's block size
            {
                left = chunk;
                time += chunk / sr; units += chunk / sr / stepSeconds * (1.0 + 0.45 * breeze (5)); if (units > 5.0e5) units -= 5.0e5;
                gl0 = gl; gr0 = gr; gl = gainsAt (units); gr = gainsAt (units + spread);
                level += (amount - level) * 0.05f; ear0 = ear; ear = earsAt (level);
            }
            const float f = (float) (chunk - left) / (float) chunk; --left;
            bl[(size_t) w] = l[i]; br[(size_t) w] = r[i];
            const auto e = [&] (size_t k) { return ear0[k] + (ear[k] - ear0[k]) * f; };
            float x = read (bl, e (0)), y = read (br, e (1)), L = 0.0f, R = 0.0f;
            airL += (x - airL) * air; airR += (y - airR) * air;
            x = (x - (x - airL) * e (2)) * e (4); y = (y - (y - airR) * e (3)) * e (5);
            for (int s = 0; s < 5; ++s)
            {
                const float gL = gl0[(size_t) s] + (gl[(size_t) s] - gl0[(size_t) s]) * f, gR = gr0[(size_t) s] + (gr[(size_t) s] - gr0[(size_t) s]) * f;
                if (gL + gR <= 0.0f) continue;
                const float p = at (bl, tapL[s][0]) * 0.7f + at (br, tapL[s][1]) * 0.5f - at (bl, tapL[s][2]) * 0.4f;
                const float q = at (br, tapR[s][0]) * 0.7f + at (bl, tapR[s][1]) * 0.5f - at (br, tapR[s][2]) * 0.4f;
                float& a = lp[(size_t) s * 2]; float& b = lp[(size_t) s * 2 + 1];
                a += (p - a) * tone[s]; b += (q - b) * tone[s];
                L += a * gL; R += b * gR;
            }
            const float am = e (6), norm = 1.0f / std::sqrt (1.0f + 0.9f * am * am);
            l[i] = (x + L * am) * norm; r[i] = (y + R * am) * norm;
            w = (w + 1) & mask;
        }
    }

private:
    using Gains = std::array<float, 5>;
    static constexpr double pi = 3.14159265358979323846;
    static constexpr int chunk = 128;
    static Gains gainsAt (double u)
    {
        Gains g {}; const auto k = (long long) std::floor (u); const double f = u - (double) k;
        g[(size_t) (k % 5)] = (float) std::cos (0.5 * pi * f); g[(size_t) ((k + 1) % 5)] = (float) std::sin (0.5 * pi * f);
        return g;
    }
    // -1..1, three waves in golden-ratio proportion: it wanders and never settles into a loop
    double breeze (int k) const
    {
        const double t = 2.0 * pi * 0.071 * time;
        return 0.5 * std::sin (t + k * 1.7) + 0.3 * std::sin (t * 1.6180339887 + k * 2.9) + 0.2 * std::sin (t * 4.2360679775 + k * 4.1);
    }
    // distance left and right in samples, air left and right, level left and right, room
    // Both ears share most of every move, so it survives a mono sum; the differences between them are the extra layer.
    std::array<float, 7> earsAt (float am) const
    {
        const double c = breeze (0), d = breeze (1), e = breeze (2), g = 0.7 * e + 0.3 * breeze (3), v = 1.0 + am * 0.35 * breeze (6), ms = am * 0.0003 * sr;
        return { (float) (ms * (1.2 + c + 0.08 * d)), (float) (ms * (1.2 + c - 0.08 * d)), (float) (am * 0.45 * (0.5 + 0.5 * e)),
                 (float) (am * 0.45 * (0.5 + 0.5 * g)), (float) (v + am * 0.08 * d), (float) (v - am * 0.08 * d),
                 (float) (am * (1.0 + 0.5 * breeze (7))) };
    }
    // fractional delay from the newest sample back, exact at 0
    float read (const std::vector<float>& b, float d) const
    {
        const int k = (int) d; const float f = d - (float) k;
        return at (b, k) * (1.0f - f) * (2.0f - f) * 0.5f + at (b, k + 1) * f * (2.0f - f) - at (b, k + 2) * f * (1.0f - f) * 0.5f;
    }
    float at (const std::vector<float>& b, int d) const { return b[(size_t) ((w - d) & mask)]; }

    double sr = 48000.0, units = 0.0, time = 0.0;
    std::vector<float> bl, br; std::array<float, 10> lp {};
    int tapL[5][3] {}, tapR[5][3] {}, mask = 0, w = 0, left = 0;
    float tone[5] {}, level = 0.0f, air = 0.45f, airL = 0.0f, airR = 0.0f; std::array<float, 7> ear {}, ear0 {}; Gains gl {}, gr {}, gl0 {}, gr0 {};
};
