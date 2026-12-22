#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EffectCount.h"      // kNumEffects, written by cmake/WorkshopChain.cmake

// The built-in effects. Each one is a complete plugin processor (with its own editor) compiled into this program, so they run
// in-process without any plugin hosting. They are found when the build is configured: every folder in Source/effects with an
// effect.txt is one, see cmake/WorkshopChain.cmake.
enum class EffectType : int {};       // 0 .. kNumEffects - 1, in menu order; saved rigs store the id, not this number

struct EffectInfo
{
    const char* id;       // stored in saved rigs; never change these
    const char* name;
    const char* blurb;
};

const EffectInfo& effectInfo (EffectType);
bool effectFromId (const juce::String& id, EffectType& out);
std::unique_ptr<juce::AudioProcessor> createEffect (EffectType);
