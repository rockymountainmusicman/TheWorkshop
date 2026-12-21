#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;

namespace
{
    juce::StringArray names (int n, const char* (*f) (int)) { juce::StringArray a; for (int i = 0; i < n; ++i) a.add (f (i)); return a; }
    juce::StringArray slopeNames() { juce::StringArray a; for (int i = 0; i < ufeq::kNumSlopes; ++i) a.add (juce::String (ufeq::slopeDb (i)) + " dB/oct"); return a; }
    juce::String hzText (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " k" : juce::String (v, v < 100.0f ? 1 : 0); }
}

juce::AudioProcessorValueTreeState::ParameterLayout UfeqProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < ufeq::kNumBands; ++i)
    {
        const juce::String n = "Band " + juce::String (i + 1) + " ";
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { pid (i, "on"), 1 }, n + "On", false));
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid (i, "type"), 1 }, n + "Type", names (ufeq::kNumTypes, ufeq::typeName), 0));
        l.add (std::make_unique<APF> (juce::ParameterID { pid (i, "freq"), 1 }, n + "Freq", juce::NormalisableRange<float> (10.f, 22000.f, 0.01f, 0.25f),
                                      (float) ufeq::defaultFreq (i), juce::AudioParameterFloatAttributes()
                                          .withStringFromValueFunction ([] (float v, int) { return hzText (v); })
                                          .withValueFromStringFunction ([] (const juce::String& t)
                                          { const auto s = t.toLowerCase(); return (float) (s.retainCharacters ("0123456789.").getDoubleValue() * (s.containsChar ('k') ? 1000.0 : 1.0)); })));
        l.add (std::make_unique<APF> (juce::ParameterID { pid (i, "gain"), 1 }, n + "Gain", juce::NormalisableRange<float> (-30.f, 30.f, 0.01f), 0.f,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2); })));
        l.add (std::make_unique<APF> (juce::ParameterID { pid (i, "q"), 1 }, n + "Q", juce::NormalisableRange<float> (0.1f, 40.f, 0.001f, 0.3f), 1.f,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 3); })));
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid (i, "slope"), 1 }, n + "Slope", slopeNames(), 1));
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid (i, "chan"), 1 }, n + "Channel", names (ufeq::kNumChannels, ufeq::channelName), 0));
    }
    l.add (std::make_unique<APF> (juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-24.f, 24.f, 0.01f), 0.f,
                                  juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2); })));
    return l;
}

UfeqProcessor::UfeqProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool UfeqProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && in == out;
}

ufeq::Band UfeqProcessor::readBand (int i) const
{
    auto v = [this, i] (const char* w) { return (double) apvts.getRawParameterValue (pid (i, w))->load(); };
    ufeq::Band b;
    b.on = v ("on") > 0.5;
    b.type = (int) v ("type");
    b.freq = v ("freq");
    b.gainDb = v ("gain");
    b.q = v ("q");
    b.slope = (int) v ("slope");
    b.channel = (int) v ("chan");
    return b;
}

void UfeqProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    eq.prepare (sampleRate);
    for (int i = 0; i < ufeq::kNumBands; ++i) eq.setBand (i, readBand (i));
    eq.doneUpdating();
    glidePos = 0;
    outSm.reset (sampleRate, 0.03);
    outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

void UfeqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
    if (n == 0 || nch == 0) return;
    for (int i = 0; i < ufeq::kNumBands; ++i) eq.setTarget (i, readBand (i));
    outSm.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (nch > 1 ? 1 : 0);
    for (int i = 0; i < n; ++i)
    {
        if (glidePos++ % ufeq::Equalizer::kGlideStep == 0) eq.glide (ufeq::Equalizer::kGlideStep);   // frequency, gain and Q glide, no zipper
        float a = l[i], b = nch > 1 ? r[i] : l[i];
        eq.process (a, b);
        const float g = outSm.getNextValue();
        l[i] = a * g;
        if (nch > 1) r[i] = b * g;
    }
}

//==============================================================================
namespace
{
    struct PB { int band; int type; float freq, gain, q; int chan; int slope = 1; };
    struct Preset { juce::String name; std::vector<PB> bands; };

    const std::vector<Preset>& presetTable()
    {
        using namespace ufeq;
        static const std::vector<Preset> t {
            { "Flat (all off)", {} },
            { "Vocal Polish",   { { 0, highPass, 80, 0, 0.707f, stereo, 3 }, { 1, bell, 250, -2.5f, 1.4f, stereo }, { 2, bell, 3200, 2.0f, 0.9f, stereo },
                                  { 3, highShelf, 10000, 2.5f, 0.7f, stereo }, { 4, notch, 6500, 0, 8, stereo } } },
            { "Mix Bus M/S",    { { 0, highPass, 30, 0, 0.707f, mid, 3 }, { 1, highPass, 150, 0, 0.707f, side, 1 }, { 2, bell, 3000, 1.0f, 0.7f, mid },
                                  { 3, highShelf, 9000, 2.0f, 0.7f, side } } },
            { "Guitar Clean-Up", { { 0, highPass, 90, 0, 0.707f, stereo, 3 }, { 1, bell, 400, -3, 1.2f, stereo }, { 2, analogBell, 2500, 3, 1.0f, stereo },
                                   { 3, lowPass, 9000, 0, 0.707f, stereo, 2 } } },
            { "Bass Tight",     { { 0, highPass, 35, 0, 0.9f, stereo, 3 }, { 1, lowShelf, 90, 2, 0.7f, stereo }, { 2, bell, 250, -3, 1.5f, stereo },
                                  { 3, bell, 900, 2, 1.2f, stereo } } },
            { "Tilt Brighter",  { { 0, tilt, 1000, 3, 0.7f, stereo } } },
            { "Kill Side Lows", { { 0, highPass, 200, 0, 0.707f, side, 3 } } },
        };
        return t;
    }
}

int UfeqProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String UfeqProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void UfeqProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (p->paramID != "output") p->setValueNotifyingHost (p->getDefaultValue());
    auto set = [this] (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    for (const auto& b : t[(size_t) index].bands)
    {
        set (pid (b.band, "on"), 1.0f);
        set (pid (b.band, "type"), (float) b.type);
        set (pid (b.band, "freq"), b.freq);
        set (pid (b.band, "gain"), b.gain);
        set (pid (b.band, "q"), b.q);
        set (pid (b.band, "chan"), (float) b.chan);
        set (pid (b.band, "slope"), (float) b.slope);
    }
}

juce::AudioProcessorEditor* UfeqProcessor::createEditor() { return new UfeqEditor (*this); }

void UfeqProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void UfeqProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
