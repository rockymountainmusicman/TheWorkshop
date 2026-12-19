#pragma once

#include <algorithm>
#include <cmath>

// JUCE-free stereo-linked noise gate for the Workshop's input. Fast peak detector, hysteresis, hold time and a smoothed
// gain so it never clicks: it opens in about half a millisecond and closes over the release time.
namespace wsgate
{
    class InputGate
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            detDecay = std::exp (-1.0 / (0.020 * sr));
            openCoef = 1.0f - (float) std::exp (-1.0 / (0.0005 * sr));
            setParams (-60.0f, 60.0f, 150.0f);
            reset();
        }

        void reset() { env = 0.0f; gain = 0.0f; holdLeft = 0; open = false; }

        void setParams (float thresholdDb, float holdMs, float releaseMs)
        {
            openLevel  = std::pow (10.0f, thresholdDb / 20.0f);
            closeLevel = std::pow (10.0f, (thresholdDb - hysteresisDb) / 20.0f);
            holdSamples = (int) (holdMs * 0.001 * sr);
            relCoef = 1.0f - (float) std::exp (-1.0 / (std::max (1.0f, releaseMs) * 0.001 * sr));
        }

        bool isOpen() const { return open; }

        void process (float* l, float* r, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const float level = std::max (std::abs (l[i]), std::abs (r != nullptr ? r[i] : l[i]));
                env = level > env ? level : (float) (env * detDecay);

                if (env >= openLevel) { open = true; holdLeft = holdSamples; }
                else if (open && env < closeLevel)
                {
                    if (holdLeft > 0) --holdLeft; else open = false;
                }

                const float target = open ? 1.0f : 0.0f;
                gain += (target - gain) * (open ? openCoef : relCoef);
                l[i] *= gain;
                if (r != nullptr) r[i] *= gain;
            }
        }

    private:
        static constexpr float hysteresisDb = 4.0f;
        double sr = 44100.0, detDecay = 0.999;
        float openCoef = 0.05f, relCoef = 0.001f;
        float openLevel = 0.001f, closeLevel = 0.0006f;
        float env = 0.0f, gain = 0.0f;
        int holdSamples = 0, holdLeft = 0;
        bool open = false;
    };
}
