#pragma once

// The original's converters: a 12 kHz anti-alias filter, 31.25 kHz sampling, 16-bit A/D and D/A, and a 12 kHz smoothing filter
// after the D/A. Wraps the engine: host-rate mono in, host-rate stereo effect out. JUCE-free.
#include "E80Dsp.h"

namespace e80
{
    constexpr double kVintageRate = 31250.0;

    // 8th-order Butterworth low-pass as four biquads
    struct Lowpass8
    {
        std::array<Biquad, 4> s;
        void set (double fs, double f)
        {
            static const double q[4] = { 0.5098, 0.6013, 0.9000, 2.5629 };
            for (int k = 0; k < 4; ++k) s[(size_t) k].lowpass (fs, f, q[k]);
        }
        void reset() { for (auto& b : s) b.reset(); }
        float process (float x) { for (auto& b : s) x = b.process (x); return x; }
    };

    class VintageIO
    {
    public:
        // hostRate: the host's sampling rate; the engine is prepared here at 31.25 kHz
        void prepare (double hostRate, Engine& engine)
        {
            host = hostRate;
            step = kVintageRate / host;                 // internal samples per host sample
            const double fc = std::min (12000.0, host * 0.45);
            for (auto* f : { &aaf, &smoothL, &smoothR }) { f->set (host, fc); f->reset(); }
            engine.prepare (kVintageRate, true);
            hist.fill (0.0f);
            downPos = 0.0; downCount = 0;
            fifoL.assign (4096, 0.0f); fifoR.assign (4096, 0.0f);
            fifoW = 0;
            upPos = -kLead;                              // the output trails the input by a few internal samples
            inBlock.assign (8192, 0.0f); outL.assign (8192, 0.0f); outR.assign (8192, 0.0f);
        }

        // in: n host samples (mono). Writes the effect to wetL / wetR (n host samples).
        void process (Engine& engine, const float* in, float* wetL, float* wetR, int n)
        {
            for (int start = 0; start < n; start += 2048)
            {
                const int m = std::min (2048, n - start);

                // A/D: anti-alias filter, resample to 31.25 kHz (cubic), 16-bit
                int k = 0;
                for (int i = 0; i < m; ++i)
                {
                    const float x = aaf.process (in[start + i]);
                    hist[0] = hist[1]; hist[1] = hist[2]; hist[2] = hist[3]; hist[3] = x;
                    ++downCount;
                    // produce every internal sample whose time falls between hist[1] and hist[2]
                    while (downCount >= 3 && downPos < 1.0)
                    {
                        inBlock[(size_t) k++] = q16 (cubic (hist[0], hist[1], hist[2], hist[3], (float) downPos));
                        downPos += 1.0 / step;
                    }
                    downPos -= 1.0;
                }

                // the effect itself, at 31.25 kHz with 16-bit memory
                engine.process (inBlock.data(), outL.data(), outR.data(), k);

                // D/A: 16-bit, into the FIFO
                for (int j = 0; j < k; ++j)
                {
                    fifoL[(size_t) (fifoW & kMask)] = q16 (outL[(size_t) j]);
                    fifoR[(size_t) (fifoW & kMask)] = q16 (outR[(size_t) j]);
                    ++fifoW;
                }

                // back to the host rate (cubic), then the smoothing filter
                for (int i = 0; i < m; ++i)
                {
                    upPos += step;
                    double t = upPos;
                    const double newest = (double) fifoW - 3.0;          // the latest time with two samples after it
                    if (t > newest) { t = newest; upPos = newest; }     // never read past what has been made
                    if (t < 1.0) t = 1.0;
                    const long long i0 = (long long) std::floor (t);
                    const float f = (float) (t - (double) i0);
                    auto at = [this] (const std::vector<float>& b, long long idx) { return b[(size_t) (idx & kMask)]; };
                    const float l = cubic (at (fifoL, i0 - 1), at (fifoL, i0), at (fifoL, i0 + 1), at (fifoL, i0 + 2), f);
                    const float r = cubic (at (fifoR, i0 - 1), at (fifoR, i0), at (fifoR, i0 + 1), at (fifoR, i0 + 2), f);
                    wetL[start + i] = smoothL.process (l);
                    wetR[start + i] = smoothR.process (r);
                }
            }
        }

    private:
        static float cubic (float y0, float y1, float y2, float y3, float f)
        {
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        }

        static constexpr int kMask = 4095;
        static constexpr double kLead = 6.0;

        double host = 48000.0, step = 0.65;
        Lowpass8 aaf, smoothL, smoothR;
        std::array<float, 4> hist {};
        double downPos = 0.0;
        long long downCount = 0;
        std::vector<float> fifoL, fifoR;
        long long fifoW = 0;
        double upPos = 0.0;
        std::vector<float> inBlock, outL, outR;
    };
}
