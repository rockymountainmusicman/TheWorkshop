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
    juce::StringArray names (int n, const char* (*f) (int)) { juce::StringArray a; for (int i = 0; i < n; ++i) a.add (f (i)); return a; }
}

juce::AudioProcessorValueTreeState::ParameterLayout OxydeProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "machine", 1 }, "Machine", names (oxyde::kNumMachines, oxyde::machineName), 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "speed", 1 }, "Tape Speed", names (oxyde::kNumSpeeds, oxyde::speedName), 2));
    l.add (fl ("drive",   "Drive",     { -12.f, 24.f, 0.1f }, 0.f, 1));
    l.add (fl ("bias",    "Bias",      { 0.f, 100.f, 0.1f }, 50.f, 0));
    l.add (fl ("bump",    "Head Bump", { 0.f, 200.f, 0.1f }, 100.f, 0));
    l.add (fl ("wow",     "Wow",       { 0.f, 300.f, 0.1f }, 100.f, 0));
    l.add (fl ("flutter", "Flutter",   { 0.f, 300.f, 0.1f }, 100.f, 0));
    l.add (fl ("hiss",    "Hiss",      { 0.f, 100.f, 0.1f }, 0.f, 0));
    l.add (fl ("output",  "Output",    { -24.f, 24.f, 0.1f }, 0.f, 1));
    l.add (fl ("mix",     "Mix",       { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "autogain", 1 }, "Auto Gain", true));
    return l;
}

OxydeProcessor::OxydeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool OxydeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && in == out;
}

oxyde::Params OxydeProcessor::readParams() const
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    oxyde::Params p;
    p.machine = (int) v ("machine");
    p.speed = (int) v ("speed");
    p.driveDb = v ("drive");
    p.bias = v ("bias") / 100.0;
    p.bump = v ("bump") / 100.0;
    p.wow = v ("wow") / 100.0;
    p.flutter = v ("flutter") / 100.0;
    p.hiss = v ("hiss") / 100.0;
    p.outputDb = v ("output");
    p.mix = v ("mix") / 100.0;
    p.autoGain = v ("autogain") > 0.5;
    return p;
}

void OxydeProcessor::prepareToPlay (double sampleRate, int)
{
    tape.prepare (sampleRate);
    tape.update (readParams());
    setLatencySamples (tape.latencySamples());
}

void OxydeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
    if (n == 0 || nch == 0) return;
    tape.update (readParams());

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (nch > 1 ? 1 : 0);
    float pin = 0.0f, pout = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float a = l[i], b = nch > 1 ? r[i] : l[i];
        pin = juce::jmax (pin, std::abs (a), std::abs (b));
        tape.process (a, b);
        l[i] = a;
        if (nch > 1) r[i] = b;
        pout = juce::jmax (pout, std::abs (a), std::abs (b));
    }
    inPeak.store (juce::jmax (inPeak.load(), pin));
    outPeak.store (juce::jmax (outPeak.load(), pout));
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default (Swiss Studio, 15 ips)", {} },
            { "Mix Bus Glue",          { { "machine", 0.f }, { "speed", 3.f }, { "drive", 3.f }, { "wow", 30.f }, { "flutter", 30.f } } },
            { "Warm Master 30 ips",    { { "machine", 4.f }, { "speed", 3.f }, { "drive", 4.f }, { "bump", 80.f }, { "wow", 20.f }, { "flutter", 20.f } } },
            { "Fat Drums",             { { "machine", 4.f }, { "speed", 2.f }, { "drive", 10.f }, { "bump", 150.f }, { "bias", 40.f } } },
            { "Compact Deck 7.5",      { { "machine", 1.f }, { "speed", 1.f }, { "drive", 5.f }, { "hiss", 20.f } } },
            { "Home Reel 3.75",        { { "machine", 2.f }, { "speed", 0.f }, { "drive", 6.f }, { "wow", 160.f }, { "hiss", 40.f } } },
            { "Hi-Fi Sparkle",         { { "machine", 3.f }, { "speed", 1.f }, { "drive", 4.f }, { "bias", 30.f } } },
            { "Lo-Fi Warble",          { { "machine", 2.f }, { "speed", 0.f }, { "drive", 12.f }, { "wow", 300.f }, { "flutter", 250.f }, { "hiss", 70.f }, { "bias", 80.f } } },
            { "Gritty Guitars",        { { "machine", 3.f }, { "speed", 2.f }, { "drive", 16.f }, { "bias", 15.f } } },
        };
        return t;
    }
}

int OxydeProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String OxydeProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void OxydeProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (p->paramID != "output") p->setValueNotifyingHost (p->getDefaultValue());
    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* OxydeProcessor::createEditor() { return new OxydeEditor (*this); }

void OxydeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void OxydeProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
