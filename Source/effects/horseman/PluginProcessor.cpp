#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;

juce::AudioProcessorValueTreeState::ParameterLayout TheHorsemanProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<APB> (juce::ParameterID { "active", 1 }, "On", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { "gain", 1 }, "Gain",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.3f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "volume", 1 }, "Level",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.38f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "treble", 1 }, "Treble",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.5f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "cleanfade", 1 }, "Clean Fade",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.7f));
    juce::NormalisableRange<float> clipRange (600.f, 6000.f, 1.f);
    clipRange.setSkewForCentre (1500.f);
    layout.add (std::make_unique<APF> (juce::ParameterID { "clipfreq", 1 }, "Clip Filter", clipRange, 1500.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "intrim", 1 }, "Input Trim",
                                       juce::NormalisableRange<float> (-12.f, 24.f, 0.1f), 0.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "outtrim", 1 }, "Output Trim",
                                       juce::NormalisableRange<float> (-12.f, 12.f, 0.1f), 0.f));
    return layout;
}

TheHorsemanProcessor::TheHorsemanProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheHorsemanProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    // mono -> mono, stereo -> stereo, or mono -> stereo (one input feeds both channels)
    return in == out || (in == mono && out == stereo);
}

gold::ChannelParams TheHorsemanProcessor::readParams() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    gold::ChannelParams p;
    p.active  = get ("active") > 0.5;
    p.gain   = get ("gain");
    p.volume  = get ("volume");
    p.treble   = get ("treble");
    p.cleanFade = get ("cleanfade");
    p.clipFreq  = get ("clipfreq");
    p.inGain  = juce::Decibels::decibelsToGain (get ("intrim"));
    p.outGain = juce::Decibels::decibelsToGain (get ("outtrim"));
    return p;
}

void TheHorsemanProcessor::prepareToPlay (double sampleRate, int)
{
    // No oversampling: every clipping stage is alias-suppressed with ADAA (dsp/Adaa.h), so there is no latency either.
    setLatencySamples (0);

    const auto p = readParams();
    for (auto& ch : channels)
    {
        ch.setTarget (p);
        ch.prepare (sampleRate);
    }
}

void TheHorsemanProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);

    // mono in, stereo out: feed the same signal to both channels
    if (getTotalNumInputChannels() == 1 && numCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    const auto p = readParams();
    for (auto& ch : channels)
        ch.setTarget (p);

    if (numCh == 0)
        return;

    const int n = buffer.getNumSamples();
    for (int ch = 0; ch < numCh; ++ch)
    {
        float* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            if ((i % subBlock) == 0) channels[ch].updateCoefficients();
            d[i] = (float) channels[ch].process ((double) d[i]);
        }
    }
}

namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    Preset makeHorse (const char* name, float gain, float level, float treble, float cleanFade, float clipFreq)
    {
        return { name, { { "gain", gain }, { "volume", level }, { "treble", treble },
                         { "cleanfade", cleanFade }, { "clipfreq", clipFreq } } };
    }

    // the levels keep every preset about 5 dB above the pedal switched off, on a typical guitar recording
    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            makeHorse ("Default",           0.40f, 0.38f, 0.50f, 0.70f, 1500.0f),
            makeHorse ("Transparent Boost", 0.20f, 0.38f, 0.55f, 0.70f, 2500.0f),
            makeHorse ("Light Crunch",      0.40f, 0.38f, 0.50f, 0.70f, 1500.0f),
            makeHorse ("Pushed Amp",        0.35f, 0.40f, 0.60f, 0.50f, 2000.0f),
            makeHorse ("Saturated Lead",    0.85f, 0.36f, 0.50f, 0.50f, 1200.0f),
            makeHorse ("Dark and Thick",    0.60f, 0.39f, 0.30f, 0.80f,  800.0f),
        };
        return t;
    }
}

int TheHorsemanProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheHorsemanProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheHorsemanProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* TheHorsemanProcessor::createEditor() { return new TheHorsemanEditor (*this); }

void TheHorsemanProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void TheHorsemanProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

