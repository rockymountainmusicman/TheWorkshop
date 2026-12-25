#include "EffectFactory.h"
#include "EffectHeaders.inc"  // each effect's PluginProcessor.h, written by cmake/WorkshopChain.cmake

namespace
{
    const EffectInfo kInfo[kNumEffects] = {
       #define WORKSHOP_EFFECT(Class, id, name, blurb, category) { id, name, blurb, category },
        #include "EffectList.inc"
       #undef WORKSHOP_EFFECT
    };

    using Maker = std::unique_ptr<juce::AudioProcessor> (*)();
    const Maker kMake[kNumEffects] = {
       #define WORKSHOP_EFFECT(Class, id, name, blurb, category) [] () -> std::unique_ptr<juce::AudioProcessor> { return std::make_unique<Class>(); },
        #include "EffectList.inc"
       #undef WORKSHOP_EFFECT
    };
}

const EffectInfo& effectInfo (EffectType t) { return kInfo[juce::jlimit (0, kNumEffects - 1, (int) t)]; }

bool effectFromId (const juce::String& id, EffectType& out)
{
    for (int i = 0; i < kNumEffects; ++i)
        if (id == kInfo[i].id) { out = (EffectType) i; return true; }
    return false;
}

std::unique_ptr<juce::AudioProcessor> createEffect (EffectType t)
{
    return juce::isPositiveAndBelow ((int) t, kNumEffects) ? kMake[(int) t]() : nullptr;
}
