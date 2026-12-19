#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;

juce::AudioProcessorValueTreeState::ParameterLayout OctaveFuzzProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<APB> (juce::ParameterID { "active", 1 }, "On", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { "drive", 1 }, "Drive",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.3f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "volume", 1 }, "Volume",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.7f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "blend", 1 }, "Dry Blend",
                                       juce::NormalisableRange<float> (0.f, 1.f), 0.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "intrim", 1 }, "Input Trim",
                                       juce::NormalisableRange<float> (-12.f, 24.f, 0.1f), 6.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "outtrim", 1 }, "Output Trim",
                                       juce::NormalisableRange<float> (-12.f, 12.f, 0.1f), 0.f));
    return layout;
}

OctaveFuzzProcessor::OctaveFuzzProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool OctaveFuzzProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    // mono -> mono, stereo -> stereo, or mono -> stereo (one input feeds both channels)
    return in == out || (in == mono && out == stereo);
}

octave::ChannelParams OctaveFuzzProcessor::readParams() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    octave::ChannelParams p;
    p.active  = get ("active") > 0.5;
    p.drive   = get ("drive");
    p.volume  = get ("volume");
    p.blend   = get ("blend");
    p.inGain  = juce::Decibels::decibelsToGain (get ("intrim"));
    p.outGain = juce::Decibels::decibelsToGain (get ("outtrim"));
    return p;
}

void OctaveFuzzProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        2, oversampleFactorLog2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    maxBlock = juce::jmax (64, samplesPerBlock);
    oversampling->initProcessing ((size_t) maxBlock);
    setLatencySamples ((int) std::ceil (oversampling->getLatencyInSamples()));

    const auto p = readParams();
    for (auto& ch : channels)
    {
        ch.setTarget (p);
        ch.prepare (sampleRate * (1 << oversampleFactorLog2));
    }
}

void OctaveFuzzProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);

    // mono in, stereo out: feed the same signal to both channels
    if (getTotalNumInputChannels() == 1 && numCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    const auto p = readParams();
    for (auto& ch : channels)
        ch.setTarget (p);

    if (oversampling == nullptr || numCh == 0)
        return;

    // The host (or a plugin host wrapped around us) may send blocks larger than the size announced in
    // prepareToPlay, so the oversampler is fed in chunks it is guaranteed to have room for.
    juce::dsp::AudioBlock<float> fullBlock (buffer);
    for (size_t pos = 0; pos < fullBlock.getNumSamples(); pos += (size_t) maxBlock)
    {
        const size_t len = std::min ((size_t) maxBlock, fullBlock.getNumSamples() - pos);
        auto in = fullBlock.getSubsetChannelBlock (0, (size_t) numCh).getSubBlock (pos, len);
        auto up = oversampling->processSamplesUp (in);

        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* d = up.getChannelPointer ((size_t) ch);
            const size_t n = up.getNumSamples();
            for (size_t i = 0; i < n; ++i)
            {
                if ((i % subBlock) == 0) channels[ch].updateCoefficients();
                d[i] = (float) channels[ch].process ((double) d[i]);
            }
        }

        oversampling->processSamplesDown (in);
    }
}

namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    Preset makeOct (const char* name, float drive, float volume, float blend)
    {
        return { name, { { "drive", drive }, { "volume", volume }, { "blend", blend } } };
    }

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            makeOct ("Default",         0.30f, 0.70f, 0.00f),
            makeOct ("Pure Octave",     0.10f, 0.80f, 0.00f),
            makeOct ("Octave + Dry",    0.20f, 0.65f, 0.50f),
            makeOct ("Fuzzy Octave",    0.50f, 0.60f, 0.15f),
            makeOct ("Wall of Fuzz",    0.90f, 0.55f, 0.30f),
        };
        return t;
    }
}

int OctaveFuzzProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String OctaveFuzzProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void OctaveFuzzProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* OctaveFuzzProcessor::createEditor() { return new OctaveFuzzEditor (*this); }

void OctaveFuzzProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void OctaveFuzzProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

