#include "PluginProcessor.h"
#if BULBS_TWO_PLAIN_PANEL
 #include "plain/PluginEditor.h"
#else
 #include "PluginEditor.h"
#endif

using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;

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

juce::AudioProcessorValueTreeState::ParameterLayout BulbsTwoProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APC> (juce::ParameterID { "tube", 1 }, "Tube",
                                  juce::StringArray { "12AY7", "6SL7", "EF86", "EL84", "6L6", "6550" }, 3));
    l.add (std::make_unique<APC> (juce::ParameterID { "mode", 1 }, "Wiring", juce::StringArray { "Triode", "Pentode" }, 0));
    l.add (fl ("drive",  "Drive",  { 0.f, 10.f, 0.01f }, 3.f, 1));
    l.add (fl ("bias",   "Bias",   { -5.f, 5.f, 0.01f }, 0.f, 1));
    l.add (fl ("mix",    "Mix",    { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("hp",     "High-pass", { 20.f, 1000.f, 1.f, 0.35f }, 20.f, 0));
    l.add (fl ("lp",     "Low-pass",  { 1000.f, 20000.f, 1.f, 0.35f }, 20000.f, 0));
    l.add (fl ("output", "Output", { -18.f, 18.f, 0.1f }, -3.8f, 1));
    return l;
}

BulbsTwoProcessor::BulbsTwoProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool BulbsTwoProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

bulbs2::Params BulbsTwoProcessor::readTubeParams() const
{
    bulbs2::Params p;
    p.tube    = (int) apvts.getRawParameterValue ("tube")->load();
    p.pentode = apvts.getRawParameterValue ("mode")->load() > 0.5f;
    p.drive   = apvts.getRawParameterValue ("drive")->load();
    p.bias    = apvts.getRawParameterValue ("bias")->load();
    return p;
}

void BulbsTwoProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (64, samplesPerBlock);

    // No oversampling: the tube curve is alias-suppressed with ADAA (dsp/Adaa.h), so there is no latency either.
    setLatencySamples (0);

    for (int c = 0; c < 2; ++c)
    {
        stage[c].prepare (sampleRate);
        stage[c].reset();
        stage[c].setCurve (&curveTable);
        hp[c].reset();
        post[c].reset();
        dryMatch[c].reset(); dryMatch2[c].reset();
    }
    lastHpHz = lastLpHz = -1.0;
    lastTube = -1;

    auto set = [&] (juce::SmoothedValue<float>& s, const char* id, float scale)
    {
        s.reset (sampleRate, 0.03);
        s.setCurrentAndTargetValue (apvts.getRawParameterValue (id)->load() * scale);
    };
    set (driveSm, "drive", 1.0f);
    set (biasSm, "bias", 1.0f);
    set (mixSm, "mix", 0.01f);
    outSm.reset (sampleRate, 0.03);
    outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

void BulbsTwoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    if (numCh == 0) return;

    if (getTotalNumInputChannels() == 1 && numCh == 2)       // mono in, stereo out: same signal on both sides
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    auto p = readTubeParams();
    const double hpHz = apvts.getRawParameterValue ("hp")->load();
    const double lpHz = apvts.getRawParameterValue ("lp")->load();
    if (hpHz != lastHpHz) { for (auto& f : hp) f.k = bulbs2::highPass (sr, hpHz); lastHpHz = hpHz; }
    if (lpHz != lastLpHz || p.tube != lastTube)
    {
        for (auto& f : post) f.set (sr, p.tube, lpHz);
        lastLpHz = lpHz; lastTube = p.tube;
    }
    const bool hpOn = hpHz > 21.0;

    driveSm.setTargetValue (p.drive);
    biasSm.setTargetValue (p.bias);
    mixSm.setTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    outSm.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    float peak = 0.0f;
    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += subBlock)
    {
        const int cnt = juce::jmin (subBlock, total - start);

        // the operating point follows the smoothed drive and bias every subBlock samples
        bulbs2::Params q = p;
        q.drive = driveSm.getCurrentValue();
        q.bias  = biasSm.getCurrentValue();
        const auto op = bulbs2::makeOperating (q);
        if (curveTable.update (op))
            for (auto& s : stage) s.curveChanged();

        float mixS[subBlock], outS[subBlock];
        for (int i = 0; i < cnt; ++i) { mixS[i] = mixSm.getNextValue(); outS[i] = outSm.getNextValue(); }

        for (int c = 0; c < numCh; ++c)
        {
            float* d = buffer.getWritePointer (c) + start;
            for (int i = 0; i < cnt; ++i)
            {
                const double x = (double) d[i];
                const double dry = dryMatch2[c].process (dryMatch[c].process (x));   // same (flat) linear response as the tube path
                const double h = hpOn ? hp[c].process (x) : x;          // high-pass before the tube
                const double wet = post[c].process (stage[c].process (h, op));   // tube, voicing, low-pass
                const float m = mixS[i], g = outS[i];
                const float v = (float) ((dry * (1.0f - m) + wet * m) * g);
                d[i] = v;
                peak = juce::jmax (peak, std::abs (v));
            }
        }
        driveSm.skip (cnt);
        biasSm.skip (cnt);
    }
    outPeak.store (peak);
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    // tube index: 0 12AY7, 1 6SL7, 2 EF86, 3 EL84, 4 6L6, 5 6550
    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",             {} },
            { "Tweed Front End",     { { "tube", 0 }, { "mode", 0 }, { "drive", 4.5f }, { "bias", 0.5f }, { "output", -7.2f } } },
            { "Old Radio Warmth",    { { "tube", 1 }, { "mode", 0 }, { "drive", 2.5f }, { "lp", 9000.f }, { "output", -3.6f } } },
            { "Forties Combo",       { { "tube", 1 }, { "mode", 0 }, { "drive", 6.f }, { "hp", 70.f }, { "lp", 6500.f }, { "output", -11.2f } } },
            { "Early British Lead",  { { "tube", 2 }, { "mode", 1 }, { "drive", 5.f }, { "hp", 120.f }, { "output", -12.8f } } },
            { "Chime",               { { "tube", 3 }, { "mode", 1 }, { "drive", 2.5f }, { "hp", 80.f }, { "output", -1.8f } } },
            { "Chime Pushed",        { { "tube", 3 }, { "mode", 1 }, { "drive", 6.f }, { "hp", 100.f }, { "lp", 10000.f }, { "output", -10.4f } } },
            { "Big American Clean",  { { "tube", 4 }, { "mode", 1 }, { "drive", 2.f }, { "output", 2.7f } } },
            { "Big American Dirty",  { { "tube", 4 }, { "mode", 1 }, { "drive", 7.f }, { "hp", 70.f }, { "lp", 9000.f }, { "output", -9.2f } } },
            { "Bass Stack",          { { "tube", 5 }, { "mode", 1 }, { "drive", 5.f }, { "lp", 7000.f }, { "output", -1.5f } } },
            { "Mix Bus Glow",        { { "tube", 5 }, { "mode", 0 }, { "drive", 2.f }, { "mix", 60.f }, { "output", 0.f } } },
        };
        return t;
    }
}

int BulbsTwoProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String BulbsTwoProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void BulbsTwoProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;

    // every preset sets the output too, so that they all come out about as loud: 3 dB over a dry Telecaster, or level with it for the mix bus
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* BulbsTwoProcessor::createEditor() { return new BulbsTwoEditor (*this); }

void BulbsTwoProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void BulbsTwoProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

