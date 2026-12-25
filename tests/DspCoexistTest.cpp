// All the effects live in one program. This checks that their JUCE-free DSP headers can be compiled together
// (no clashing names; the tremolo header needs JUCE and is covered by the real build) and that a few of their core pieces still behave.
#include "king/dsp/KingCircuit.h"
#include "octavefuzz/dsp/OctaveCircuit.h"
#include "horseman/dsp/GoldCircuit.h"
#include "uf76/dsp/FetComp.h"
#include "steward/dsp/LevelRider.h"
#include "sculptor/dsp/SculptDsp.h"
#include "pooldeck/dsp/PoolDeckDsp.h"
#include "bulbs/dsp/BulbsDsp.h"
#include "wyde/dsp/WydeDsp.h"
#include "mitch/dsp/MitchDsp.h"
#include "g7/dsp/G7Dsp.h"
#include "the80s/dsp/E80Vintage.h"
#include "thedarkone/dsp/DarkDsp.h"
#include "thepacer/dsp/PacerDsp.h"
#include "commander/dsp/CommanderDsp.h"
#include "oxyde/dsp/OxydeDsp.h"
#include "ufeq/dsp/UfeqDsp.h"
#include "sculptor/dsp/IrLibrary.h"
#include "spacewheel/dsp/WheelDsp.h"
#include "gatekeeper/dsp/GateDsp.h"
#include "quiet/dsp/QuietDsp.h"
#include "thebricklayer/dsp/WallLimiter.h"
#include "impy/dsp/StrikerDsp.h"
#include <cstdio>

int main()
{
    int failures = 0;
    auto check = [&] (bool ok, const char* msg) { if (! ok) { std::printf ("FAIL: %s\n", msg); ++failures; } };

    check (std::abs (sculpt::decayT60 (100.0) - 2.0) < 1e-9, "sculptor decay mapping");
    check (std::abs (sculpt::Tube::process (0.3, 0.0) - 0.3) < 1e-12, "tube bypass");

    check (std::abs (pooldeck::responseDb (pooldeck::Settings{}, 48000.0, 1000.0)) < 1e-9, "pool deck flat at zero");

    { wheel::Settings w; w.active.fill (true); wheel::Program prog; check (prog.blendAt (w, 1.25).from == 1, "spacewheel rotate"); }
    check (irlib::collate ({ "a/Hall_L.wav", "a/Hall_R.wav" }).size() == 1, "IR pairs");

    steward::Params p;
    check (p.autoLevel && p.refDbfs == -18.0, "steward defaults");

    std::printf (failures == 0 ? "All coexistence checks passed\n" : "Some checks failed\n");
    return failures == 0 ? 0 : 1;
}
