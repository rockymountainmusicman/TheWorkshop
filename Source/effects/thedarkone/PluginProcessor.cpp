#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    float raw (const juce::AudioProcessorValueTreeState& a, const char* id) { return a.getRawParameterValue (id)->load(); }

    std::unique_ptr<juce::AudioParameterFloat> db (const char* id, const char* name, float lo, float hi, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.1f), def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout TheDarkOneProcessor::createLayout()
{
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APB> (juce::ParameterID { "optoOn", 1 }, "Optical In", true));
    l.add (db ("optoThr", "Optical Threshold", -40.f, 0.f, -18.f));
    l.add (db ("optoGain", "Optical Gain", 0.f, 20.f, 0.f));
    l.add (std::make_unique<APB> (juce::ParameterID { "discOn", 1 }, "Discrete In", true));
    l.add (db ("discThr", "Discrete Threshold", -40.f, 0.f, -12.f));
    l.add (std::make_unique<APC> (juce::ParameterID { "ratio", 1 }, "Ratio", juce::StringArray { "1.2:1", "2:1", "3:1", "4:1", "6:1", "Flood" }, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "attack", 1 }, "Attack", juce::StringArray { "0.1 ms", "0.5 ms", "1 ms", "5 ms", "10 ms", "30 ms" }, 3));
    l.add (std::make_unique<APC> (juce::ParameterID { "recover", 1 }, "Recover", juce::StringArray { "0.1 s", "0.25 s", "0.5 s", "0.8 s", "1.2 s", "Dual" }, 5));
    l.add (db ("discGain", "Discrete Gain", 0.f, 20.f, 0.f));
    l.add (std::make_unique<APC> (juce::ParameterID { "mode", 1 }, "Mode", juce::StringArray { "Stereo", "Dual mono" }, 0));
    l.add (std::make_unique<APC> (juce::ParameterID { "schpf", 1 }, "Sidechain HPF", juce::StringArray { "Off", "90 Hz", "150 Hz" }, 0));
    l.add (std::make_unique<APC> (juce::ParameterID { "xfmr", 1 }, "Transformer", juce::StringArray { "Nickel", "Iron", "Steel" }, 0));
    l.add (db ("input", "Input", -12.f, 12.f, 0.f));
    l.add (db ("output", "Output", -12.f, 12.f, 0.f));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0.f, 100.f, 1.f), 100.f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String ((int) v) + " %"; })));
    l.add (std::make_unique<APB> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

TheDarkOneProcessor::TheDarkOneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheDarkOneProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

dark::Settings TheDarkOneProcessor::readSettings() const
{
    dark::Settings s;
    s.optoOn = raw (apvts, "optoOn") > 0.5f;
    s.optoThresholdDb = raw (apvts, "optoThr");
    s.optoGainDb = raw (apvts, "optoGain");
    s.discreteOn = raw (apvts, "discOn") > 0.5f;
    s.discreteThresholdDb = raw (apvts, "discThr");
    s.ratio = (int) raw (apvts, "ratio");
    s.attack = (int) raw (apvts, "attack");
    s.recover = (int) raw (apvts, "recover");
    s.discreteGainDb = raw (apvts, "discGain");
    s.dualMono = (int) raw (apvts, "mode") == 1;
    s.sidechainHpf = (int) raw (apvts, "schpf");
    s.transformer = (int) raw (apvts, "xfmr");
    s.inputDb = raw (apvts, "input");
    s.outputDb = raw (apvts, "output");
    s.mix = raw (apvts, "mix") * 0.01;
    return s;
}

void TheDarkOneProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (64, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (2, oversampleLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing ((size_t) maxBlock);
    setLatencySamples ((int) std::ceil (oversampling->getLatencyInSamples()));
    comp.prepare (sampleRate * (1 << oversampleLog2));
    comp.setSettings (readSettings());
    for (auto* v : { &bufL, &bufR, &dryL, &dryR }) v->assign ((size_t) maxBlock << oversampleLog2, 0.0);
    bypassSm.reset (sampleRate * (1 << oversampleLog2), 0.02);
    bypassSm.setCurrentAndTargetValue (raw (apvts, "bypass") > 0.5f ? 1.0f : 0.0f);
}

void TheDarkOneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    if (numCh == 0 || oversampling == nullptr) return;
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    comp.setSettings (readSettings());
    bypassSm.setTargetValue (raw (apvts, "bypass") > 0.5f ? 1.0f : 0.0f);

    float pk = outPeak.load();
    juce::dsp::AudioBlock<float> full (buffer);
    for (size_t pos = 0; pos < full.getNumSamples(); pos += (size_t) maxBlock)
    {
        const size_t len = std::min ((size_t) maxBlock, full.getNumSamples() - pos);
        auto in = full.getSubsetChannelBlock (0, (size_t) numCh).getSubBlock (pos, len);
        auto up = oversampling->processSamplesUp (in);
        const size_t n = up.getNumSamples();
        for (size_t i = 0; i < n; ++i)
        {
            bufL[i] = dryL[i] = up.getSample (0, (int) i);
            bufR[i] = dryR[i] = up.getSample (numCh > 1 ? 1 : 0, (int) i);
        }

        // fully bypassed: the signal only passes the oversampler (same latency, so switching does not jump)
        const bool bypassed = ! bypassSm.isSmoothing() && bypassSm.getTargetValue() > 0.5f;
        if (! bypassed) comp.process (bufL.data(), bufR.data(), (int) n);
        for (size_t i = 0; i < n; ++i)
        {
            const float b = bypassSm.getNextValue();                  // the smoother runs at the oversampled rate
            const double l = b * dryL[i] + (1.0 - b) * bufL[i], r = b * dryR[i] + (1.0 - b) * bufR[i];
            up.setSample (0, (int) i, (float) l);
            if (numCh > 1) up.setSample (1, (int) i, (float) r);
        }
        oversampling->processSamplesDown (in);

        for (int c = 0; c < numCh; ++c)
        {
            const float* d = in.getChannelPointer ((size_t) c);
            for (size_t i = 0; i < len; ++i) pk = juce::jmax (pk, std::abs (d[i]));
        }
    }
    if (numCh == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    outPeak.store (pk);
    optoGr.store (juce::jmax (optoGr.load(), comp.optoGr.exchange (0.0f)));
    discreteGr.store (juce::jmax (discreteGr.load(), comp.discreteGr.exchange (0.0f)));
}

//==============================================================================
namespace
{
    struct Preset { const char* name; std::vector<std::pair<const char*, float>> v; };
    const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> t {
            { "Default",               {} },
            { "Two-Stage Master",      { { "optoThr", -20 }, { "optoGain", 1.5f }, { "discThr", -8 }, { "ratio", 0 }, { "attack", 4 }, { "recover", 5 }, { "discGain", 1.0f }, { "xfmr", 0 } } },
            { "Gentle Glue (Opto)",    { { "discOn", 0 }, { "optoThr", -16 }, { "optoGain", 2.0f }, { "xfmr", 0 } } },
            { "Mix Bus Nickel",        { { "optoThr", -14 }, { "optoGain", 1.0f }, { "discThr", -10 }, { "ratio", 1 }, { "attack", 4 }, { "recover", 3 }, { "discGain", 1.0f }, { "schpf", 1 } } },
            { "Iron Drums",            { { "optoOn", 0 }, { "discThr", -22 }, { "ratio", 3 }, { "attack", 3 }, { "recover", 1 }, { "discGain", 5.0f }, { "xfmr", 1 }, { "mix", 70 } } },
            { "Steel Rock Bus",        { { "optoThr", -18 }, { "optoGain", 2.0f }, { "discThr", -14 }, { "ratio", 2 }, { "attack", 4 }, { "recover", 2 }, { "discGain", 2.0f }, { "xfmr", 2 }, { "schpf", 2 } } },
            { "Vocal Smooth",          { { "optoThr", -24 }, { "optoGain", 4.0f }, { "discThr", -10 }, { "ratio", 3 }, { "attack", 2 }, { "recover", 3 }, { "discGain", 1.0f }, { "xfmr", 0 } } },
            { "Bass Control",          { { "optoThr", -20 }, { "optoGain", 3.0f }, { "discThr", -16 }, { "ratio", 3 }, { "attack", 5 }, { "recover", 4 }, { "discGain", 2.0f }, { "xfmr", 1 } } },
            { "Transparent Peaks",     { { "optoOn", 0 }, { "discThr", -6 }, { "ratio", 4 }, { "attack", 0 }, { "recover", 1 }, { "xfmr", 0 } } },
            { "Dark Pump",             { { "optoThr", -30 }, { "optoGain", 6.0f }, { "discThr", -24 }, { "ratio", 5 }, { "attack", 5 }, { "recover", 2 }, { "discGain", 6.0f }, { "xfmr", 2 }, { "mix", 60 } } },
            { "Transformer Only: Steel", { { "optoOn", 0 }, { "discOn", 0 }, { "xfmr", 2 }, { "input", 4.0f }, { "output", -4.0f } } },
        };
        return t;
    }
}

int TheDarkOneProcessor::getNumPresets() const { return (int) presets().size(); }
juce::String TheDarkOneProcessor::getPresetName (int i) const { return juce::isPositiveAndBelow (i, getNumPresets()) ? presets()[(size_t) i].name : ""; }

void TheDarkOneProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets())) return;
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (p->paramID != "bypass") p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].v)
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

juce::AudioProcessorEditor* TheDarkOneProcessor::createEditor() { return new TheDarkOneEditor (*this); }

void TheDarkOneProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TheDarkOneProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
