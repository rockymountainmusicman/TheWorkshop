#include "EffectFactory.h"

#include "effects/king/PluginProcessor.h"
#include "effects/octavefuzz/PluginProcessor.h"
#include "effects/horseman/PluginProcessor.h"
#include "effects/uf76/PluginProcessor.h"
#include "effects/steward/PluginProcessor.h"
#include "effects/sculptor/PluginProcessor.h"
#include "effects/tremgem/PluginProcessor.h"
#include "effects/magvibe/PluginProcessor.h"
#include "effects/spark/PluginProcessor.h"

namespace
{
    const EffectInfo kInfo[kNumEffects] = {
        { "king",       "The King",       "Dual-channel op-amp overdrive" },
        { "octavefuzz", "Octave Fuzz",    "Octave-up fuzz with a full-wave rectifier" },
        { "horseman",   "The Horseman",   "Clean-blend transparent overdrive" },
        { "uf76",       "uF76",           "Optical compressor with a fast-attack panel" },
        { "steward",    "The Steward",    "VU meter with automatic gain staging and limiter" },
        { "sculptor",   "The Sculptor",   "IR loader with attack/decay shaping and passive-style EQ" },
        { "tremgem",    "Trem~Gem",       "Two overlapping, panned tremolos" },
        { "magvibe",    "MagVibe",        "Optical LED/LDR vibrato and tremolo" },
        { "spark",      "Spark Exciter",  "Harmonic exciter" },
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
        case EffectType::King:       return std::make_unique<TheKingProcessor>();
        case EffectType::OctaveFuzz: return std::make_unique<OctaveFuzzProcessor>();
        case EffectType::Horseman:   return std::make_unique<TheHorsemanProcessor>();
        case EffectType::Uf76:       return std::make_unique<Uf76Processor>();
        case EffectType::Steward:    return std::make_unique<TheStewardProcessor>();
        case EffectType::Sculptor:   return std::make_unique<SculptorProcessor>();
        case EffectType::TremGem:    return std::make_unique<TremProcessor>();
        case EffectType::MagVibe:    return std::make_unique<MagVibeProcessor>();
        case EffectType::Spark:      return std::make_unique<SparkProcessor>();
    }
    return nullptr;
}
