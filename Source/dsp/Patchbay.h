#pragma once

// TheVirtualPatchbay: ready-made routing configurations for the four lanes (JUCE-free).
// A configuration sets each lane's source, input side, out and pan. Levels, mute, solo and polarity are left as they are.
#include "LaneMix.h"

namespace wspatch
{
    struct LaneRoute { int source = -1; int input = wslane::both; int out = wslane::outAuto; float pan = 0.0f; };
    struct Config { const char* name; const char* description; LaneRoute lane[wslane::kNumLanes]; };

    constexpr int kNumConfigs = 8;

    inline const Config& config (int i)
    {
        using namespace wslane;
        static const Config c[kNumConfigs] = {
            { "Parallel", "Every lane hears the input on its own and the lanes are mixed. Nothing in one lane reaches another.",
              { { -1, both, outAuto, 0 }, { -1, both, outAuto, 0 }, { -1, both, outAuto, 0 }, { -1, both, outAuto, 0 } } },
            { "Series  A > B > C > D", "One long chain across the lanes: each lane works on the one before it, only the last is heard.",
              { { -1, both, outAuto, 0 }, { 0, both, outAuto, 0 }, { 1, both, outAuto, 0 }, { 2, both, outAuto, 0 } } },
            { "L / R captures", "Lane A hears the left input and plays left, lane B the right input and plays right: load the L capture "
                                "(NAM, IR) in A and the R capture in B. Lanes C and D run in parallel on both sides.",
              { { -1, leftIn, outAuto, -1 }, { -1, rightIn, outAuto, 1 }, { -1, both, outAuto, 0 }, { -1, both, outAuto, 0 } } },
            { "L / R rigs in series", "Two chains side by side: A > B on the left input, played left; C > D on the right input, played right.",
              { { -1, leftIn, outAuto, -1 }, { 0, both, outAuto, -1 }, { -1, rightIn, outAuto, 1 }, { 2, both, outAuto, 1 } } },
            { "Wide double", "Lanes A and B both hear the mono input, A plays left and B right: two amps or two captures spread wide.",
              { { -1, monoSum, outAuto, -1 }, { -1, monoSum, outAuto, 1 }, { -1, both, outAuto, 0 }, { -1, both, outAuto, 0 } } },
            { "Split after A", "Lane A (say, a drive or preamp) feeds both B and C: B plays left, C right. D runs in parallel.",
              { { -1, both, outAuto, 0 }, { 0, both, outAuto, -1 }, { 0, both, outAuto, 1 }, { -1, both, outAuto, 0 } } },
            { "Wet / dry", "Lane A is heard dry and also feeds B, C and D as sends: put reverbs and delays in B to D at 100% wet.",
              { { -1, both, outMix, 0 }, { 0, both, outAuto, 0 }, { 0, both, outAuto, 0 }, { 0, both, outAuto, 0 } } },
            { "Dry + effect sends", "Lane A plays the input as it is (put nothing in it, or a clean tool); B, C and D hear the input "
                                    "on their own: parallel compression, parallel drive, parallel reverb.",
              { { -1, both, outMix, 0 }, { -1, both, outAuto, 0 }, { -1, both, outAuto, 0 }, { -1, both, outAuto, 0 } } },
        };
        return c[i < 0 || i >= kNumConfigs ? 0 : i];
    }
}
