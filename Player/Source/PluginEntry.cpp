#include "PlayerEditor.h"

juce::AudioProcessorEditor* PlayerProcessor::createEditor() { return new PlayerEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PlayerProcessor(); }
