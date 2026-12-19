#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;

namespace
{
    const double kLowFreqs[]     = { 20.0, 30.0, 60.0, 100.0 };
    const double kHiBoostFreqs[] = { 3000.0, 4000.0, 5000.0, 8000.0, 10000.0, 12000.0, 16000.0 };
    const double kHiAttenFreqs[] = { 5000.0, 10000.0, 20000.0 };
    const double kMidLowFreqs[]  = { 200.0, 300.0, 500.0, 700.0, 1000.0 };
    const double kDipFreqs[]     = { 200.0, 300.0, 500.0, 700.0, 1000.0, 1500.0, 2000.0, 3000.0, 4000.0, 5000.0, 7000.0 };
    const double kMidHighFreqs[] = { 1500.0, 2000.0, 3000.0, 4000.0, 5000.0 };

    std::unique_ptr<APF> fl (const char* id, const char* name, juce::NormalisableRange<float> range, float def, int decimals)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout PoolDeckProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    l.add (std::make_unique<APB> (juce::ParameterID { "passive", 1 }, "Low/High Section On", true));
    l.add (std::make_unique<APC> (juce::ParameterID { "lowfreq", 1 }, "Low Frequency",
                                  juce::StringArray { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2));
    l.add (fl ("lowboost", "Low Boost", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (fl ("lowatten", "Low Atten", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "hiboostfreq", 1 }, "High Boost Frequency",
                                  juce::StringArray { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 3));
    l.add (fl ("hiboost",  "High Boost", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (fl ("bw",       "Bandwidth",  { 0.f, 10.f, 0.1f }, 5.f, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "hiattenfreq", 1 }, "High Atten Frequency",
                                  juce::StringArray { "5 kHz", "10 kHz", "20 kHz" }, 1));
    l.add (fl ("hiatten",  "High Atten", { 0.f, 10.f, 0.1f }, 0.f, 1));

    l.add (std::make_unique<APB> (juce::ParameterID { "mids", 1 }, "Mid Section On", true));
    l.add (std::make_unique<APC> (juce::ParameterID { "midlowfreq", 1 }, "Low Peak Frequency",
                                  juce::StringArray { "200 Hz", "300 Hz", "500 Hz", "700 Hz", "1 kHz" }, 2));
    l.add (fl ("midlow",   "Low Peak", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "dipfreq", 1 }, "Dip Frequency",
                                  juce::StringArray { "200 Hz", "300 Hz", "500 Hz", "700 Hz", "1 kHz", "1.5 kHz", "2 kHz",
                                                      "3 kHz", "4 kHz", "5 kHz", "7 kHz" }, 4));
    l.add (fl ("dip",      "Dip", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "midhighfreq", 1 }, "High Peak Frequency",
                                  juce::StringArray { "1.5 kHz", "2 kHz", "3 kHz", "4 kHz", "5 kHz" }, 2));
    l.add (fl ("midhigh",  "High Peak", { 0.f, 10.f, 0.1f }, 0.f, 1));

    l.add (fl ("input",  "Input",  { -18.f, 18.f, 0.1f }, 0.f, 1));
    l.add (fl ("tube",   "Tube",   { 0.f, 100.f, 0.1f }, 0.f, 0));
    l.add (fl ("mix",    "Mix",    { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("output", "Output", { -18.f, 18.f, 0.1f }, 0.f, 1));
    return l;
}

PoolDeckProcessor::PoolDeckProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool PoolDeckProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

pooldeck::Settings PoolDeckProcessor::readSettings() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    auto pick = [] (const double* table, int count, double idx) { return table[juce::jlimit (0, count - 1, (int) idx)]; };

    pooldeck::Settings s;
    s.passiveOn   = get ("passive") > 0.5;
    s.lowFreq     = pick (kLowFreqs, 4, get ("lowfreq"));
    s.lowBoost    = get ("lowboost");
    s.lowAtten    = get ("lowatten");
    s.hiBoostFreq = pick (kHiBoostFreqs, 7, get ("hiboostfreq"));
    s.hiBoost     = get ("hiboost");
    s.bandwidth   = get ("bw");
    s.hiAttenFreq = pick (kHiAttenFreqs, 3, get ("hiattenfreq"));
    s.hiAtten     = get ("hiatten");
    s.midsOn      = get ("mids") > 0.5;
    s.midLowFreq  = pick (kMidLowFreqs, 5, get ("midlowfreq"));
    s.midLow      = get ("midlow");
    s.dipFreq     = pick (kDipFreqs, 11, get ("dipfreq"));
    s.dip         = get ("dip");
    s.midHighFreq = pick (kMidHighFreqs, 5, get ("midhighfreq"));
    s.midHigh     = get ("midhigh");
    return s;
}

void PoolDeckProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    eq.prepare (sampleRate);
    forceUpdate = true;
    auto dbGain = [this] (const char* id) { return juce::Decibels::decibelsToGain (apvts.getRawParameterValue (id)->load()); };
    inSm.reset (sampleRate, 0.03);  inSm.setCurrentAndTargetValue (dbGain ("input"));
    outSm.reset (sampleRate, 0.03); outSm.setCurrentAndTargetValue (dbGain ("output"));
    mixSm.reset (sampleRate, 0.03); mixSm.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
}

void PoolDeckProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = juce::jmin (buffer.getNumChannels(), 2);
    if (n == 0 || nch == 0) return;

    if (getTotalNumInputChannels() == 1 && nch == 2)          // mono in, stereo out: same signal on both sides
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const auto s = readSettings();
    if (forceUpdate || ! (s == lastSettings)) { eq.setSettings (s); lastSettings = s; forceUpdate = false; }
    const bool eqActive = pooldeck::isActive (s);
    const double drive = apvts.getRawParameterValue ("tube")->load() * 0.01;

    inSm.setTargetValue  (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));
    outSm.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    mixSm.setTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);

    float* d[2] = { buffer.getWritePointer (0), nch > 1 ? buffer.getWritePointer (1) : nullptr };
    for (int i = 0; i < n; ++i)
    {
        const float gi = inSm.getNextValue(), go = outSm.getNextValue(), m = mixSm.getNextValue();
        for (int c = 0; c < nch; ++c)
        {
            const double x = (double) d[c][i] * gi;
            double y = x;
            if (eqActive) y = eq.process (c, y);
            y = pooldeck::Tube::process (y, drive);
            d[c][i] = (float) ((x * (1.0 - m) + y * m) * go);
        }
    }
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",         {} },
            { "Low Thump",       { { "lowboost", 6.f }, { "lowatten", 4.f }, { "lowfreq", 2.f } } },
            { "Air Lift",        { { "hiboost", 4.f }, { "hiboostfreq", 4.f }, { "bw", 6.f } } },
            { "Silky Top",       { { "hiboost", 3.f }, { "hiboostfreq", 5.f }, { "bw", 8.f }, { "hiatten", 2.f }, { "hiattenfreq", 1.f } } },
            { "Smile Curve",     { { "lowboost", 4.f }, { "lowatten", 2.f }, { "hiboost", 4.f }, { "hiboostfreq", 3.f }, { "bw", 7.f }, { "tube", 15.f } } },
            { "Vocal Presence",  { { "midhigh", 5.f }, { "midhighfreq", 2.f }, { "dip", 3.f }, { "dipfreq", 2.f }, { "hiboost", 2.f }, { "hiboostfreq", 4.f }, { "bw", 7.f } } },
            { "Mud Cut",         { { "dip", 5.f }, { "dipfreq", 1.f }, { "lowboost", 2.f }, { "lowfreq", 1.f } } },
            { "Guitar Body",     { { "midlow", 4.f }, { "midlowfreq", 1.f }, { "dip", 3.f }, { "dipfreq", 6.f }, { "tube", 15.f } } },
            { "Snare Crack",     { { "midhigh", 6.f }, { "midhighfreq", 3.f }, { "midlow", 3.f }, { "midlowfreq", 0.f }, { "dip", 2.f }, { "dipfreq", 2.f } } },
            { "Warm Bus",        { { "lowboost", 3.f }, { "lowfreq", 2.f }, { "hiatten", 2.f }, { "hiattenfreq", 1.f }, { "dip", 1.5f }, { "dipfreq", 7.f }, { "tube", 25.f } } },
            { "Mid Forward",     { { "midlow", 4.f }, { "midlowfreq", 3.f }, { "midhigh", 4.f }, { "midhighfreq", 2.f }, { "tube", 10.f } } },
        };
        return t;
    }
}

int PoolDeckProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String PoolDeckProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void PoolDeckProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;

    const juce::StringArray keep { "input", "output" };
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (p->paramID))
                p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

//==============================================================================
juce::AudioProcessorEditor* PoolDeckProcessor::createEditor() { return new PoolDeckEditor (*this); }

void PoolDeckProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void PoolDeckProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

