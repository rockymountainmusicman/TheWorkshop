#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;

namespace
{
    std::unique_ptr<APF> fl (const char* id, const char* name, juce::NormalisableRange<float> range, float def, int decimals)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout TheMitchProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (fl ("detune", "Detune", { 0.f, 50.f, 0.1f }, 12.f, 1));
    l.add (fl ("delay",  "Delay",  { 0.f, 40.f, 0.1f }, 12.f, 1));
    l.add (fl ("width",  "Width",  { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("mix",    "Mix",    { 0.f, 100.f, 0.1f }, 50.f, 0));
    l.add (fl ("tone",   "Tone",   { 2000.f, 20000.f, 1.f, 0.4f }, 20000.f, 0));
    l.add (fl ("output", "Output", { -18.f, 18.f, 0.1f }, 0.f, 1));
    return l;
}

TheMitchProcessor::TheMitchProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheMitchProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void TheMitchProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    doubler.prepare (sampleRate);
    scratch.setSize (2, juce::jmax (64, samplesPerBlock));
}

void TheMitchProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numCh == 0) return;

    if (getTotalNumInputChannels() == 1 && numCh == 2)       // mono in, stereo out: both voices hear the same signal
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    mitch::Params p;
    p.cents   = apvts.getRawParameterValue ("detune")->load();
    p.delayMs = apvts.getRawParameterValue ("delay")->load();
    p.width   = apvts.getRawParameterValue ("width")->load();
    p.mix     = apvts.getRawParameterValue ("mix")->load();
    p.toneHz  = apvts.getRawParameterValue ("tone")->load();
    p.outDb   = apvts.getRawParameterValue ("output")->load();

    if (numCh >= 2)
    {
        doubler.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, p);
    }
    else
    {
        // mono output: run a stereo copy and fold it back to one channel
        if (scratch.getNumSamples() < n) scratch.setSize (2, n, false, false, true);
        scratch.copyFrom (0, 0, buffer, 0, 0, n);
        scratch.copyFrom (1, 0, buffer, 0, 0, n);
        doubler.process (scratch.getWritePointer (0), scratch.getWritePointer (1), n, p);
        auto* o = buffer.getWritePointer (0);
        for (int i = 0; i < n; ++i) o[i] = 0.5f * (scratch.getSample (0, i) + scratch.getSample (1, i));
    }
    level.store (buffer.getMagnitude (0, n));
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",          {} },
            { "Subtle Thickener", { { "detune", 7.f },  { "delay", 10.f }, { "mix", 40.f } } },
            { "Classic Double",   { { "detune", 12.f }, { "delay", 14.f }, { "mix", 50.f } } },
            { "Wide Vocal",       { { "detune", 15.f }, { "delay", 22.f }, { "mix", 45.f }, { "tone", 9000.f } } },
            { "Tight Guitars",    { { "detune", 10.f }, { "delay", 6.f },  { "mix", 55.f } } },
            { "Big Chorus-ish",   { { "detune", 25.f }, { "delay", 20.f }, { "mix", 60.f }, { "tone", 12000.f } } },
            { "Mono Safe Lift",   { { "detune", 9.f },  { "delay", 8.f },  { "width", 35.f }, { "mix", 40.f } } },
            { "Extreme Detune",   { { "detune", 45.f }, { "delay", 30.f }, { "mix", 70.f } } },
            { "Wet Only",         { { "detune", 14.f }, { "delay", 16.f }, { "mix", 100.f } } },
        };
        return t;
    }
}

int TheMitchProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheMitchProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheMitchProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;

    const juce::StringArray keep { "output" };
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (p->paramID))
                p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* TheMitchProcessor::createEditor() { return new TheMitchEditor (*this); }

void TheMitchProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TheMitchProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
