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

juce::AudioProcessorValueTreeState::ParameterLayout TheWydeProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (fl ("width",  "Width",     { 0.f, 200.f, 0.1f }, 140.f, 0));
    l.add (fl ("mid",    "Mid",       { -12.f, 12.f, 0.1f }, 0.f, 1));
    l.add (fl ("side",   "Side",      { -12.f, 12.f, 0.1f }, 0.f, 1));
    l.add (fl ("bass",   "Bass Mono", { 20.f, 500.f, 1.f, 0.45f }, 20.f, 0));
    l.add (fl ("air",    "Air",       { 0.f, 9.f, 0.1f }, 0.f, 1));
    l.add (fl ("spread", "Spread",    { 0.f, 100.f, 0.1f }, 0.f, 0));
    l.add (fl ("output", "Output",    { -18.f, 18.f, 0.1f }, 0.f, 1));
    return l;
}

TheWydeProcessor::TheWydeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheWydeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    // a widener needs two channels out; a mono source is simply fed to both sides (and stays mono, as it has no side)
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void TheWydeProcessor::prepareToPlay (double sampleRate, int)
{
    widener.prepare (sampleRate);
    cIn.reset();
    cOut.reset();
}

void TheWydeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) return;

    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    wyde::Params p;
    p.width      = apvts.getRawParameterValue ("width")->load();
    p.midDb      = apvts.getRawParameterValue ("mid")->load();
    p.sideDb     = apvts.getRawParameterValue ("side")->load();
    p.bassMonoHz = apvts.getRawParameterValue ("bass")->load();
    p.airDb      = apvts.getRawParameterValue ("air")->load();
    p.spread     = apvts.getRawParameterValue ("spread")->load();
    p.outDb      = apvts.getRawParameterValue ("output")->load();
    widener.update (p);

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        cIn.push (l[i], r[i]);
        widener.processSample (l[i], r[i]);
        cOut.push (l[i], r[i]);
    }
    corrIn.store ((float) cIn.value());
    corrOut.store ((float) cOut.value());
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",             {} },
            { "Gentle Widen",        { { "width", 120.f }, { "bass", 120.f } } },
            { "Mix Bus Open",        { { "width", 130.f }, { "bass", 150.f }, { "air", 1.5f } } },
            { "Wide Pads",           { { "width", 170.f }, { "bass", 180.f }, { "spread", 60.f }, { "air", 2.f } } },
            { "Guitars Wider",       { { "width", 150.f }, { "bass", 200.f }, { "spread", 35.f } } },
            { "Vocal Air",           { { "width", 125.f }, { "bass", 250.f }, { "air", 4.f }, { "mid", 0.5f } } },
            { "Extra Wide",          { { "width", 200.f }, { "bass", 220.f }, { "spread", 100.f }, { "air", 3.f }, { "output", -2.f } } },
            { "Narrow And Solid",    { { "width", 70.f },  { "bass", 150.f } } },
            { "Mono",                { { "width", 0.f } } },
        };
        return t;
    }
}

int TheWydeProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheWydeProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheWydeProcessor::applyPreset (int index)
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

juce::AudioProcessorEditor* TheWydeProcessor::createEditor() { return new TheWydeEditor (*this); }

void TheWydeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TheWydeProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
