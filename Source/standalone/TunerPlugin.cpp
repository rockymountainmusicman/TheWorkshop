// The Tuner on its own, as a VST3 and a standalone app ("uFx Tuner"). The same processor and editor run inside The Workshop;
// the copy there has no createPluginFilter(), so this file provides it for the separate plugin.
#include "../effects/tuner/PluginProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TunerFxProcessor(); }
