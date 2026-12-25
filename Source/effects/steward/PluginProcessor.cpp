#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;

static const double kRefs[] = { -24.0, -20.0, -18.0, -16.0, -14.0 };

double TheStewardProcessor::referenceDbfsForIndex (int index)
{
    return kRefs[juce::jlimit (0, 4, index)];
}

juce::AudioProcessorValueTreeState::ParameterLayout TheStewardProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<APB> (juce::ParameterID { "active", 1 }, "On", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { "auto", 1 }, "Auto Level", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { "limiter", 1 }, "Limiter", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { "target", 1 }, "Target",
                                       juce::NormalisableRange<float> (-12.f, 6.f, 0.1f), 0.f));
    layout.add (std::make_unique<APC> (juce::ParameterID { "ref", 1 }, "0 VU Reference",
                                       juce::StringArray { "-24 dBFS", "-20 dBFS", "-18 dBFS", "-16 dBFS", "-14 dBFS" }, 2));
    layout.add (std::make_unique<APF> (juce::ParameterID { "speed", 1 }, "Speed",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.5f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "range", 1 }, "Range",
                                       juce::NormalisableRange<float> (3.f, 24.f, 0.1f), 12.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "manual", 1 }, "Manual Gain",
                                       juce::NormalisableRange<float> (-24.f, 24.f, 0.1f), 0.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "ceiling", 1 }, "Ceiling",
                                       juce::NormalisableRange<float> (-6.f, 0.f, 0.1f), -1.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "gate", 1 }, "Gate",
                                       juce::NormalisableRange<float> (-70.f, -30.f, 1.f), -50.f));
    return layout;
}

TheStewardProcessor::TheStewardProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheStewardProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    return in == out || (in == mono && out == stereo);
}

steward::Params TheStewardProcessor::readParams() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    steward::Params p;
    p.active    = get ("active") > 0.5;
    p.autoLevel = get ("auto") > 0.5;
    p.limiter   = get ("limiter") > 0.5;
    p.targetVu  = get ("target");
    p.refDbfs   = referenceDbfsForIndex ((int) get ("ref"));
    p.speed     = get ("speed");
    p.rangeDb   = get ("range");
    p.manualDb  = get ("manual");
    p.ceilingDb = get ("ceiling");
    p.gateLufs  = get ("gate");
    return p;
}

void TheStewardProcessor::prepareToPlay (double sampleRate, int)
{
    rider.setTarget (readParams());
    rider.prepare (sampleRate);
    setLatencySamples (rider.getLatencySamples());
    meterInterval = juce::jmax (64, (int) (sampleRate / 60.0));
    meterCounter = 0;
}

void TheStewardProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();

    // mono in, stereo out: feed the same signal to both channels
    if (getTotalNumInputChannels() == 1 && numCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    rider.setTarget (readParams());

    float* ch[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };
    double frame[2];
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < numCh; ++c) frame[c] = (double) ch[c][i];
        rider.processFrame (frame, numCh);
        for (int c = 0; c < numCh; ++c) ch[c][i] = (float) frame[c];

        if (++meterCounter >= meterInterval)
        {
            meterCounter = 0;
            inVu.store ((float) rider.getInputVu());
            outVu.store ((float) rider.getOutputVu());
            gainDb.store ((float) rider.getGainDb());
            limiterDb.store ((float) rider.getLimiterReductionDb());
            holding.store (rider.isHolding() ? 1.0f : 0.0f);
            loudness.store ((float) rider.getShortTermLufs());
        }
    }
    peakOutDb.store (juce::Decibels::gainToDecibels ((float) rider.takePeakOut(), -100.0f));
}

namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    Preset makeSteward (const char* name, bool autoOn, float target, float speed, float range, float ceiling,
                        float gate, bool limiter)
    {
        return { name, { { "auto", autoOn ? 1.0f : 0.0f }, { "target", target }, { "speed", speed },
                         { "range", range }, { "ceiling", ceiling }, { "gate", gate },
                         { "limiter", limiter ? 1.0f : 0.0f } } };
    }

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            makeSteward ("Default",          true,  0.0f, 0.50f, 12.0f, -1.0f, -50.0f, true),
            makeSteward ("Speech Leveler",   true,  0.0f, 0.70f, 18.0f, -1.0f, -45.0f, true),
            makeSteward ("Mix Bus Safety",   true,  0.0f, 0.20f,  6.0f, -1.0f, -55.0f, true),
            makeSteward ("Mastering Gentle", true,  0.0f, 0.10f,  3.0f, -0.3f, -60.0f, true),
            makeSteward ("Broadcast",        true,  1.0f, 0.60f, 12.0f, -2.0f, -50.0f, true),
            makeSteward ("Meter and Limiter Only", false, 0.0f, 0.50f, 12.0f, -1.0f, -50.0f, true),
            // Drums: slow, so a fill or a dropped beat keeps its dynamics. The bus one leans on the limiter for the peaks.
            makeSteward ("Drum Kit",         true, -3.0f, 0.10f,  9.0f, -1.0f, -45.0f, true),
            makeSteward ("Drum Bus, Hits Harder", true, 3.0f, 0.20f, 12.0f, -1.0f, -45.0f, true),
        };
        return t;
    }
}

int TheStewardProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheStewardProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheStewardProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* TheStewardProcessor::createEditor() { return new TheStewardEditor (*this); }

void TheStewardProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void TheStewardProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

