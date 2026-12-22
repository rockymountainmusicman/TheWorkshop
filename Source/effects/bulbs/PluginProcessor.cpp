#include "PluginProcessor.h"
#include "PluginEditor.h"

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

juce::AudioProcessorValueTreeState::ParameterLayout TheBulbsProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APC> (juce::ParameterID { "tube", 1 }, "Tube",
                                  juce::StringArray { "12AU7 / ECC82", "KT66", "ECC83 / 12AX7", "6V6", "KT88", "EL34" }, 2));
    l.add (std::make_unique<APC> (juce::ParameterID { "mode", 1 }, "Wiring", juce::StringArray { "Triode", "Pentode" }, 0));
    l.add (fl ("drive",  "Drive",  { 0.f, 10.f, 0.01f }, 3.f, 1));
    l.add (fl ("bias",   "Bias",   { -5.f, 5.f, 0.01f }, 0.f, 1));
    l.add (fl ("mix",    "Mix",    { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("hp",     "High-pass", { 20.f, 1000.f, 1.f, 0.35f }, 20.f, 0));
    l.add (fl ("lp",     "Low-pass",  { 1000.f, 20000.f, 1.f, 0.35f }, 20000.f, 0));
    l.add (fl ("output", "Output", { -18.f, 18.f, 0.1f }, 0.f, 1));
    return l;
}

TheBulbsProcessor::TheBulbsProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheBulbsProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

bulbs::Params TheBulbsProcessor::readTubeParams() const
{
    bulbs::Params p;
    p.tube    = (int) apvts.getRawParameterValue ("tube")->load();
    p.pentode = apvts.getRawParameterValue ("mode")->load() > 0.5f;
    p.drive   = apvts.getRawParameterValue ("drive")->load();
    p.bias    = apvts.getRawParameterValue ("bias")->load();
    return p;
}

void TheBulbsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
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

void TheBulbsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    if (numCh == 0) return;

    if (getTotalNumInputChannels() == 1 && numCh == 2)       // mono in, stereo out: same signal on both sides
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    auto p = readTubeParams();
    const double hpHz = apvts.getRawParameterValue ("hp")->load();
    const double lpHz = apvts.getRawParameterValue ("lp")->load();
    if (hpHz != lastHpHz) { for (auto& f : hp) f.k = bulbs::highPass (sr, hpHz); lastHpHz = hpHz; }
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
        bulbs::Params q = p;
        q.drive = driveSm.getCurrentValue();
        q.bias  = biasSm.getCurrentValue();
        const auto op = bulbs::makeOperating (q);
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

    // tube index: 0 12AU7, 1 KT66, 2 ECC83, 3 6V6, 4 KT88, 5 EL34
    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",             {} },
            { "Clean Warmth",        { { "tube", 0 }, { "mode", 0 }, { "drive", 2.f }, { "mix", 100.f } } },
            { "Preamp Push",         { { "tube", 2 }, { "mode", 0 }, { "drive", 4.f }, { "bias", 1.f } } },
            { "Smooth Saturation",   { { "tube", 1 }, { "mode", 0 }, { "drive", 4.5f }, { "lp", 12000.f } } },
            { "Small Amp Glue",      { { "tube", 3 }, { "mode", 1 }, { "drive", 3.5f }, { "bias", 1.5f } } },
            { "Big Clean",           { { "tube", 4 }, { "mode", 0 }, { "drive", 3.f } } },
            { "Crunch",              { { "tube", 5 }, { "mode", 1 }, { "drive", 6.f }, { "hp", 90.f }, { "lp", 9000.f } } },
            { "Bright Edge",         { { "tube", 2 }, { "mode", 1 }, { "drive", 5.f }, { "hp", 140.f } } },
            { "Parallel Heat",       { { "tube", 2 }, { "mode", 0 }, { "drive", 8.f }, { "mix", 30.f }, { "hp", 100.f } } },
            { "Tamed Fizz",          { { "tube", 5 }, { "mode", 1 }, { "drive", 9.f }, { "lp", 5500.f }, { "output", -4.f } } },
            { "Tape-ish Round",      { { "tube", 1 }, { "mode", 0 }, { "drive", 3.f }, { "bias", -1.f }, { "lp", 9000.f } } },
        };
        return t;
    }
}

int TheBulbsProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheBulbsProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheBulbsProcessor::applyPreset (int index)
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

juce::AudioProcessorEditor* TheBulbsProcessor::createEditor() { return new TheBulbsEditor (*this); }

void TheBulbsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TheBulbsProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
