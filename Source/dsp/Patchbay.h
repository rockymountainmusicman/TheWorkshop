#pragma once

// TheVirtualPatchbay: ready-made routing configurations for the four lanes (JUCE-free).
// A configuration sets each lane's cables, input side, out, pan and send point. Levels, mute, solo and polarity are left as
// they are.
#include "LaneMix.h"

namespace wspatch
{
    struct LaneRoute { unsigned from = wslane::kFromInput; int input = wslane::both; int out = wslane::outAuto; float pan = 0.0f; bool postFader = false; };
    struct Config { const char* name; const char* description; LaneRoute lane[wslane::kNumLanes]; };

    constexpr int kNumConfigs = 9;

    inline const Config& config (int i)
    {
        using namespace wslane;
        static const Config c[kNumConfigs] = {
            { "Parallel", "Every lane hears the input on its own and the lanes are mixed. Nothing in one lane reaches another.",
              { { fromSource (-1), both, outAuto, 0 }, { fromSource (-1), both, outAuto, 0 }, { fromSource (-1), both, outAuto, 0 }, { fromSource (-1), both, outAuto, 0 } } },
            { "Series  A > B > C > D", "One long chain across the lanes: each lane works on the one before it, only the last is heard.",
              { { fromSource (-1), both, outAuto, 0 }, { fromSource (0), both, outAuto, 0 }, { fromSource (1), both, outAuto, 0 }, { fromSource (2), both, outAuto, 0 } } },
            { "L / R captures", "Lane A hears the left input and plays left, lane B the right input and plays right: load the L capture "
                                "(NAM, IR) in A and the R capture in B. Lanes C and D run in parallel on both sides.",
              { { fromSource (-1), leftIn, outAuto, -1 }, { fromSource (-1), rightIn, outAuto, 1 }, { fromSource (-1), both, outAuto, 0 }, { fromSource (-1), both, outAuto, 0 } } },
            { "L / R rigs in series", "Two chains side by side: A > B on the left input, played left; C > D on the right input, played right.",
              { { fromSource (-1), leftIn, outAuto, -1 }, { fromSource (0), both, outAuto, -1 }, { fromSource (-1), rightIn, outAuto, 1 }, { fromSource (2), both, outAuto, 1 } } },
            { "Wide double", "Lanes A and B both hear the mono input, A plays left and B right: two amps or two captures spread wide.",
              { { fromSource (-1), monoSum, outAuto, -1 }, { fromSource (-1), monoSum, outAuto, 1 }, { fromSource (-1), both, outAuto, 0 }, { fromSource (-1), both, outAuto, 0 } } },
            { "Split after A", "Lane A (say, a drive or preamp) feeds both B and C: B plays left, C right. D runs in parallel.",
              { { fromSource (-1), both, outAuto, 0 }, { fromSource (0), both, outAuto, -1 }, { fromSource (0), both, outAuto, 1 }, { fromSource (-1), both, outAuto, 0 } } },
            { "Wet / dry", "Lane A is heard dry and also feeds B, C and D as sends: put reverbs and delays in B to D at 100% wet.",
              { { fromSource (-1), both, outMix, 0 }, { fromSource (0), both, outAuto, 0 }, { fromSource (0), both, outAuto, 0 }, { fromSource (0), both, outAuto, 0 } } },
            { "Dry + effect sends", "Lane A plays the input as it is (put nothing in it, or a clean tool); B, C and D hear the input "
                                    "on their own: parallel compression, parallel drive, parallel reverb.",
              { { fromSource (-1), both, outMix, 0 }, { fromSource (-1), both, outAuto, 0 }, { fromSource (-1), both, outAuto, 0 }, { fromSource (-1), both, outAuto, 0 } } },
            { "Split A > B + C > D", "Input 1 into lane A (tuner, drive, amp); A splits into B and C, sent post-fader and panned L64 / R64; "
                                     "B and C are summed into D (time effects, width), and D goes to the mix. The bus finishes it.",
              { { kFromInput, leftIn, outSend, 0 }, { fromLane (0), both, outSend, -0.64f, true }, { fromLane (0), both, outSend, 0.64f, true },
                { fromLane (1) | fromLane (2), both, outMix, 0 } } },
        };
        return c[i < 0 || i >= kNumConfigs ? 0 : i];
    }
}
