#pragma once

// Rests a built-in effect while it has nothing to do (JUCE-free so it can be tested on its own).
//
// An effect costs as much on silence as on music. Once BOTH its input and its output have stayed silent for kAfterSound, its
// block is skipped and silence goes on in its place. That is longer than any echo, reverb tail or slow optical release here, so
// everything has settled by then, and a tail or self-noise (tape hiss) that is still there keeps the effect running. The first
// block with sound in it, or any control that moves, wakes the effect at once. An effect that has not heard anything since it was
// prepared, or whose control moved in silence, only needs kSettle. Free-running wobbles (tremolo, tape wow) stand still meanwhile.
// Hosted VST3 plugins never rest: they may start making sound by themselves.
#include <cmath>

namespace wssleep
{
    constexpr double kAfterSound = 60.0, kSettle = 2.0;      // seconds
    constexpr float  kSilence = 1.0e-7f;                     // -140 dBFS

    inline bool silent (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
            if (! (std::abs (x[i]) <= kSilence)) return false;      // most blocks with sound end this at the first sample
        return true;
    }

    class Sleeper
    {
    public:
        void prepared() { heard = false; quiet = still = 0; }       // nothing in it yet

        // before the effect: true = leave it out and put out silence
        bool skip (bool inputSilent, bool controlMoved, double sampleRate)
        {
            inSilent = inputSilent;
            if (! inputSilent) { heard = true; quiet = 0; }
            if (controlMoved) still = 0;
            return quiet >= (long long) ((heard ? kAfterSound : kSettle) * sampleRate) && still >= (long long) (kSettle * sampleRate);
        }

        // after the effect ran
        void ran (bool outputSilent, int n)
        {
            quiet = inSilent && outputSilent ? quiet + n : 0;
            still += n;
        }

    private:
        long long quiet = 0, still = 0;     // samples since the last sound, and since a control moved
        bool inSilent = false, heard = false;
    };
}
