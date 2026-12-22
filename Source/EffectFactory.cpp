#include "EffectFactory.h"

#include "effects/nam/PluginProcessor.h"
#include "effects/tuner/PluginProcessor.h"
#include "effects/king/PluginProcessor.h"
#include "effects/octavefuzz/PluginProcessor.h"
#include "effects/horseman/PluginProcessor.h"
#include "effects/uf76/PluginProcessor.h"
#include "effects/steward/PluginProcessor.h"
#include "effects/sculptor/PluginProcessor.h"
#include "effects/pooldeck/PluginProcessor.h"
#include "effects/tremgem/PluginProcessor.h"
#include "effects/magvibe/PluginProcessor.h"
#include "effects/spark/PluginProcessor.h"
#include "effects/bulbs/PluginProcessor.h"
#include "effects/wyde/PluginProcessor.h"
#include "effects/mitch/PluginProcessor.h"
#include "effects/g7/PluginProcessor.h"
#include "effects/the80s/PluginProcessor.h"
#include "effects/thedarkone/PluginProcessor.h"
#include "effects/thepacer/PluginProcessor.h"
#include "effects/commander/PluginProcessor.h"
#include "effects/oxyde/PluginProcessor.h"
#include "effects/ufeq/PluginProcessor.h"
#include "effects/spacewheel/PluginProcessor.h"
#include "effects/gatekeeper/PluginProcessor.h"
#include "effects/quiet/PluginProcessor.h"
#include "effects/dynamo/PluginProcessor.h"
#include "effects/raq/PluginProcessor.h"
#include "effects/ultimatefx/PluginProcessor.h"

namespace
{
    const EffectInfo kInfo[kNumEffects] = {
        { "nam",        "NAM Input",      "Neural Amp Modeler (.nam) capture loader" },
        { "tuner",      "Tuner",          "Chromatic tuner with micro-tune reference (A = 430-444 Hz)" },
        { "king",       "The King",       "Dual-channel op-amp overdrive" },
        { "octavefuzz", "Octave Fuzz",    "Octave-up fuzz with a full-wave rectifier" },
        { "horseman",   "The Horseman",   "Clean-blend transparent overdrive" },
        { "uf76",       "uF76",           "Optical compressor with a fast-attack panel" },
        { "steward",    "The Steward",    "VU meter with automatic gain staging and limiter" },
        { "sculptor",   "The Sculptor",   "IR loader with attack/decay shaping and passive-style EQ" },
        { "pooldeck",   "The Pool Deck EQ", "Passive-style low/high EQ plus tube mid-range EQ" },
        { "tremgem",    "Trem~Gem",       "Two overlapping, panned tremolos" },
        { "magvibe",    "MagVibe",        "Optical LED/LDR vibrato and tremolo" },
        { "spark",      "Spark Exciter",  "Harmonic exciter" },
        { "bulbs",      "TheBulbs",       "Tube saturator with six tube voicings, triode or pentode" },
        { "wyde",       "TheWyde",        "Mid/side stereo widener that stays mono safe" },
        { "mitch",      "TheMitch",       "Micro pitch-shift doubler" },
        { "g7",         "TheG7",          "7-band graphic EQ, vintage guitar layout (100 Hz - 6.4 kHz, +/-15)" },
        { "the80s",     "The80s",         "1986-style multi-effect: 30 programs of reverb, delay, modulation, pitch, freeze and more" },
        { "darkone",    "TheDarkOne",     "Optical + discrete mastering compressor with Nickel / Iron / Steel transformers" },
        { "pacer",      "ThePacer",       "Seven panning machines: rotation table, space desk, quad joystick, pedal, opto, VCA, triggered" },
        { "commander",  "TheCommander",   "FET compander: fast FET compressor (2:1 to ALL) and downward expander, alone or together" },
        { "oxyde",      "Oxyde",          "Vintage tape machine: five machine styles, 3.75 / 7.5 / 15 / 30 ips, bias, head bump, wow, flutter, hiss" },
        { "ufeq",       "uFEQ",           "32-band fine-tune parametric EQ, each band stereo / mid / side / left / right" },
        { "spacewheel", "SpaceWheel",     "Five IRs on a wheel: rotate, ping-pong, random, sequence or morph between spaces, tempo synced" },
        { "gatekeeper", "GateKeeper",     "Gate, expander and ducker: hysteresis, hold, lookahead, sidechain filters and listen, live display" },
        { "quiet",      "Quiet On The Set", "Noise suppression: learn the noise or let it adapt; hiss, hum, room tone, fans" },
        { "dynamo",     "TheDynamo",      "23 dynamics in one: tube, optical, FET, diode-bridge and VCA compressors, limiters, a gate and a transient shaper" },
        { "raq",        "RaQ",            "Twelve outboard EQs in a four-slot rack: inductor, passive tube, stepped, air, parametric and graphic" },
        { "ultimatefx", "UltimateFX",     "13 classic effects in one: digital reverbs and a plate, delays, a harmonizer, a spatial chorus and an enhancer" },
    };
}

const EffectInfo& effectInfo (EffectType t) { return kInfo[(int) t]; }

bool effectFromId (const juce::String& id, EffectType& out)
{
    for (int i = 0; i < kNumEffects; ++i)
        if (id == kInfo[i].id) { out = (EffectType) i; return true; }
    return false;
}

std::unique_ptr<juce::AudioProcessor> createEffect (EffectType t)
{
    switch (t)
    {
        case EffectType::Nam:        return std::make_unique<NamFxProcessor>();
        case EffectType::Tuner:      return std::make_unique<TunerFxProcessor>();
        case EffectType::King:       return std::make_unique<TheKingProcessor>();
        case EffectType::OctaveFuzz: return std::make_unique<OctaveFuzzProcessor>();
        case EffectType::Horseman:   return std::make_unique<TheHorsemanProcessor>();
        case EffectType::Uf76:       return std::make_unique<Uf76Processor>();
        case EffectType::Steward:    return std::make_unique<TheStewardProcessor>();
        case EffectType::Sculptor:   return std::make_unique<SculptorProcessor>();
        case EffectType::PoolDeck:   return std::make_unique<PoolDeckProcessor>();
        case EffectType::TremGem:    return std::make_unique<TremProcessor>();
        case EffectType::MagVibe:    return std::make_unique<MagVibeProcessor>();
        case EffectType::Spark:      return std::make_unique<SparkProcessor>();
        case EffectType::Bulbs:      return std::make_unique<TheBulbsProcessor>();
        case EffectType::Wyde:       return std::make_unique<TheWydeProcessor>();
        case EffectType::Mitch:      return std::make_unique<TheMitchProcessor>();
        case EffectType::G7:         return std::make_unique<TheG7Processor>();
        case EffectType::The80s:     return std::make_unique<The80sProcessor>();
        case EffectType::DarkOne:    return std::make_unique<TheDarkOneProcessor>();
        case EffectType::Pacer:      return std::make_unique<ThePacerProcessor>();
        case EffectType::Commander:  return std::make_unique<TheCommanderProcessor>();
        case EffectType::Oxyde:      return std::make_unique<OxydeProcessor>();
        case EffectType::Ufeq:       return std::make_unique<UfeqProcessor>();
        case EffectType::SpaceWheel: return std::make_unique<SpaceWheelProcessor>();
        case EffectType::GateKeeper: return std::make_unique<GateKeeperProcessor>();
        case EffectType::Quiet:      return std::make_unique<QuietProcessor>();
        case EffectType::Dynamo:     return std::make_unique<TheDynamoProcessor>();
        case EffectType::Raq:        return std::make_unique<RaqProcessor>();
        case EffectType::UltimateFx: return std::make_unique<UltimateFXProcessor>();
    }
    return nullptr;
}
