// Oxyde on its own, as a VST3 and a standalone app. The same processor and editor run inside The Workshop;
// the copy there has no createPluginFilter(), so this file provides it for the separate plugin.
#include "../effects/oxyde/PluginProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OxydeProcessor(); }
