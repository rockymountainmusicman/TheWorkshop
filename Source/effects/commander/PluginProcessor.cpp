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

juce::AudioProcessorValueTreeState::ParameterLayout TheCommanderProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Mode", names (cmdr::kNumModes, cmdr::modeName), 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "ratio", 1 }, "Ratio", names (cmdr::kNumRatios, cmdr::ratioName), 1));
    l.add (fl ("input",     "Input",          { -12.f, 36.f, 0.1f }, 0.f, 1));
    l.add (fl ("threshold", "Threshold",      { -48.f, 0.f, 0.1f }, -18.f, 1));
    l.add (fl ("attack",    "Attack",         { 0.02f, 0.8f, 0.001f, 0.5f }, 0.2f, 3));
    l.add (fl ("release",   "Release",        { 50.f, 1100.f, 1.f, 0.5f }, 250.f, 0));
    l.add (fl ("output",    "Output",         { -24.f, 24.f, 0.1f }, 0.f, 1));
    l.add (fl ("colour",    "Colour",         { 0.f, 100.f, 0.1f }, 35.f, 0));
    l.add (fl ("mix",       "Mix",            { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("expthr",    "Expander Threshold", { -90.f, -10.f, 0.1f }, -50.f, 1));
    l.add (fl ("expratio",  "Expander Ratio", { 1.f, 8.f, 0.01f, 0.6f }, 2.f, 2));
    l.add (fl ("exprange",  "Expander Range", { 0.f, 80.f, 0.1f }, 40.f, 0));
    l.add (fl ("schpf",     "Sidechain HPF",  { 20.f, 500.f, 1.f, 0.4f }, 20.f, 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "link", 1 }, "Stereo Link", true));
    return l;
}

TheCommanderProcessor::TheCommanderProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheCommanderProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && in == out;
}

cmdr::Params TheCommanderProcessor::readParams() const
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    cmdr::Params p;
    p.mode = (int) v ("mode");
    p.ratio = (int) v ("ratio");
    p.inputDb = v ("input");
    p.thresholdDb = v ("threshold");
    p.attackMs = v ("attack");
    p.releaseMs = v ("release");
    p.outputDb = v ("output");
    p.colour = v ("colour") / 100.0;
    p.mix = v ("mix") / 100.0;
    p.expThresholdDb = v ("expthr");
    p.expRatio = v ("expratio");
    p.expRangeDb = v ("exprange");
    p.scHpfHz = v ("schpf");
    p.link = v ("link") > 0.5;
    return p;
}

void TheCommanderProcessor::prepareToPlay (double sampleRate, int)
{
    comp.prepare (sampleRate);
    comp.update (readParams());
}

void TheCommanderProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
    if (n == 0 || nch == 0) return;
    comp.update (readParams());

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (nch > 1 ? 1 : 0);
    float pin = 0.0f, pout = 0.0f, gr = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float a = l[i], b = nch > 1 ? r[i] : l[i];
        pin = juce::jmax (pin, std::abs (a), std::abs (b));
        comp.process (a, b);
        l[i] = a;
        if (nch > 1) r[i] = b;
        pout = juce::jmax (pout, std::abs (a), std::abs (b));
        gr = juce::jmin (gr, (float) comp.lastGrDb());
    }
    grDb.store (gr);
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
            { "Default",              {} },
            { "Vocal Leveler",        { { "ratio", 1.f }, { "input", 12.f }, { "threshold", -24.f }, { "attack", 0.3f }, { "release", 300.f }, { "colour", 30.f } } },
            { "Drum Smash (ALL)",     { { "ratio", 5.f }, { "input", 18.f }, { "attack", 0.05f }, { "release", 120.f }, { "colour", 70.f }, { "mix", 45.f }, { "schpf", 80.f } } },
            { "Bass Hold",            { { "ratio", 2.f }, { "input", 10.f }, { "attack", 0.6f }, { "release", 400.f }, { "schpf", 20.f } } },
            { "Guitar Squash",        { { "ratio", 3.f }, { "input", 20.f }, { "attack", 0.1f }, { "release", 200.f }, { "colour", 55.f } } },
            { "Noise Floor Cleaner",  { { "mode", 1.f }, { "expthr", -55.f }, { "expratio", 3.f }, { "exprange", 30.f } } },
            { "Compand: Tight Drums", { { "mode", 2.f }, { "ratio", 2.f }, { "input", 12.f }, { "expthr", -40.f }, { "expratio", 2.5f }, { "release", 150.f } } },
            { "Compand: Dense Vocal", { { "mode", 2.f }, { "ratio", 1.f }, { "input", 10.f }, { "expthr", -50.f }, { "expratio", 1.8f }, { "exprange", 20.f } } },
            { "Parallel Glue",        { { "ratio", 0.f }, { "input", 8.f }, { "attack", 0.6f }, { "release", 600.f }, { "mix", 50.f }, { "colour", 20.f } } },
        };
        return t;
    }
}

int TheCommanderProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheCommanderProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheCommanderProcessor::applyPreset (int index)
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

juce::AudioProcessorEditor* TheCommanderProcessor::createEditor() { return new TheCommanderEditor (*this); }

void TheCommanderProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TheCommanderProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
