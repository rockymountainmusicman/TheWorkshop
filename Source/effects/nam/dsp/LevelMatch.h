#pragma once

// Finds the gain that makes the amp capture as loud as the guitar going in, so switching the effect on and off compares tone
// and not volume. It listens to the first seconds of playing, then holds: a gain that kept moving would undo the way an amp
// evens out loud and soft notes. Loudness is weighted as in ITU-R BS.1770, or a bassy guitar would come out too quiet.
#include <algorithm>
#include <cmath>

namespace nammatch
{
    constexpr double kListenSeconds = 4.0;      // of playing; rests don't count
    constexpr double kFirstSeconds  = 0.25;     // enough for a first answer
    constexpr double kGateDb = -55.0;           // quieter than this is a rest
    constexpr double kMaxDb = 30.0;

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

    // The two filters of BS.1770, worked out for any sample rate.
    struct Weighting
    {
        Biquad shelf, high;
        void prepare (double fs)
        {
            constexpr double pi = 3.14159265358979323846;
            {
                const double k = std::tan (pi * 1681.974450955533 / fs), q = 0.7071752369554196;
                const double vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416);
                const double a0 = 1 + k / q + k * k;
                shelf = { (vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                          2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
            }
            {
                const double k = std::tan (pi * 38.13547087602444 / fs), q = 0.5003270373238773;
                const double a0 = 1 + k / q + k * k;
                high = { 1, -2, 1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
            }
        }
        double power (double x) { const double y = high.run (shelf.run (x)); return y * y; }
    };

    class Listener
    {
    public:
        void prepare (double sampleRate) { fs = sampleRate; start(); }

        void start()
        {
            for (auto& w : dry) w.prepare (fs);
            wet.prepare (fs);
            sumDry = sumWet = chunkDry = chunkWet = 0.0;
            chunk = 0; heard = 0;
            busy = true;
        }
        void stop() { busy = false; }
        bool listening() const { return busy; }

        // One sample: the dry sound of each side, and the amp's sound (the same on every side). True when gainDb() is news.
        bool push (const float* dryIn, int sides, float wetIn)
        {
            if (! busy) return false;
            for (int c = 0; c < std::min (sides, 2); ++c) chunkDry += dry[c].power (dryIn[c]) / sides;
            chunkWet += wet.power (wetIn);
            if (++chunk < (int) (0.05 * fs)) return false;

            const bool playing = chunkDry / chunk > std::pow (10.0, kGateDb / 10.0) && std::isfinite (chunkWet);
            if (playing) { sumDry += chunkDry; sumWet += chunkWet; heard += chunk; }
            chunkDry = chunkWet = 0.0; chunk = 0;
            if (! playing || heard < kFirstSeconds * fs || sumWet <= 0.0) return false;
            if (heard >= kListenSeconds * fs) busy = false;
            return true;
        }
        double gainDb() const { return std::clamp (10.0 * std::log10 (sumDry / sumWet), -kMaxDb, kMaxDb); }

    private:
        double fs = 48000.0, sumDry = 0, sumWet = 0, chunkDry = 0, chunkWet = 0;
        double heard = 0;
        int chunk = 0;
        bool busy = false;
        Weighting dry[2], wet;
    };
}
