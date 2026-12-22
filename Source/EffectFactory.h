#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// The twenty-eight built-in effects. Each one is a complete plugin processor (with its own editor) compiled into this program,
// so they run in-process without any plugin hosting.
enum class EffectType { Nam, Tuner, King, OctaveFuzz, Horseman, Uf76, Steward, Sculptor, PoolDeck, TremGem, MagVibe, Spark,
                        Bulbs, Wyde, Mitch, G7, The80s, DarkOne, Pacer, Commander, Oxyde, Ufeq, SpaceWheel, GateKeeper, Quiet, Dynamo, Raq, UltimateFx };   // new effects go at the end

struct EffectInfo
{
    const char* id;       // stored in saved rigs; never change these
    const char* name;
    const char* blurb;
};

constexpr int kNumEffects = 28;

const EffectInfo& effectInfo (EffectType);
bool effectFromId (const juce::String& id, EffectType& out);
std::unique_ptr<juce::AudioProcessor> createEffect (EffectType);
