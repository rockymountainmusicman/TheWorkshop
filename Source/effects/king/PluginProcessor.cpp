#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;

juce::AudioProcessorValueTreeState::ParameterLayout TheKingProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const juce::StringArray clipModes { "Off", "Soft (1 diode)", "Hard (2 diodes)", "Asymmetric (1 + 2)" };

    layout.add (std::make_unique<APF> (juce::ParameterID { "intrim", 1 }, "Input Trim",
                                       juce::NormalisableRange<float> (-12.f, 24.f, 0.1f), 6.f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "outtrim", 1 }, "Output Trim",
                                       juce::NormalisableRange<float> (-12.f, 12.f, 0.1f), 0.f));

    for (int ch = 1; ch <= 2; ++ch)
    {
        const auto n = juce::String (ch);
        const auto label = "Ch" + n + " ";
        layout.add (std::make_unique<APB> (juce::ParameterID { "active" + n, 1 }, label + "On", true));
        layout.add (std::make_unique<APF> (juce::ParameterID { "gain" + n, 1 }, label + "Gain",
                                           juce::NormalisableRange<float> (0.f, 1.f), 0.5f));
        layout.add (std::make_unique<APF> (juce::ParameterID { "tone" + n, 1 }, label + "Tone",
                                           juce::NormalisableRange<float> (0.f, 1.f), 0.7f));
        layout.add (std::make_unique<APF> (juce::ParameterID { "pres" + n, 1 }, label + "Presence",
                                           juce::NormalisableRange<float> (0.f, 1.f), 0.5f));
        layout.add (std::make_unique<APF> (juce::ParameterID { "vol" + n, 1 }, label + "Volume",
                                           juce::NormalisableRange<float> (0.f, 1.f), 0.5f));
        layout.add (std::make_unique<APC> (juce::ParameterID { "clip" + n, 1 }, label + "Clipping",
                                           clipModes, 1));
    }
    return layout;
}

TheKingProcessor::TheKingProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheKingProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    // mono -> mono, stereo -> stereo, or mono -> stereo (one input feeds both channels)
    return in == out || (in == mono && out == stereo);
}

king::ChannelParams TheKingProcessor::readParams (int ch) const
{
    const auto n = juce::String (ch + 1);
    king::ChannelParams p;
    p.active   = apvts.getRawParameterValue ("active" + n)->load() > 0.5f;
    p.gain     = apvts.getRawParameterValue ("gain" + n)->load();
    p.tone     = apvts.getRawParameterValue ("tone" + n)->load();
    p.presence = apvts.getRawParameterValue ("pres" + n)->load();
    p.volume   = apvts.getRawParameterValue ("vol" + n)->load();
    p.clipMode = (int) apvts.getRawParameterValue ("clip" + n)->load();
    return p;
}

void TheKingProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        2, oversampleFactorLog2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    maxBlock = juce::jmax (64, samplesPerBlock);
    oversampling->initProcessing ((size_t) maxBlock);
    setLatencySamples ((int) std::ceil (oversampling->getLatencyInSamples()));

    for (int ch = 0; ch < 2; ++ch)
    {
        channels[ch].setTarget (readParams (ch));
        channels[ch].prepare (sampleRate * (1 << oversampleFactorLog2));
    }
}

void TheKingProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);

    // mono in, stereo out: feed the same signal to both channels
    if (getTotalNumInputChannels() == 1 && numCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    for (int ch = 0; ch < 2; ++ch)
        channels[ch].setTarget (readParams (ch));

    // The circuit works in volts: map +/-1 FS to roughly +/-0.5 V (guitar level).
    const float inScale  = 0.5f * juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("intrim")->load());
    const float outScale = 1.8f * juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("outtrim")->load());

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
                d[i] = (float) (channels[ch].process ((double) d[i] * inScale) * outScale);
            }
        }

        oversampling->processSamplesDown (in);
    }
}

namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    Preset makeKing (const char* name, float g1, float t1, float p1, float v1, int c1,
                                       float g2, float t2, float p2, float v2, int c2)
    {
        return { name, { { "gain1", g1 }, { "tone1", t1 }, { "pres1", p1 }, { "vol1", v1 }, { "clip1", (float) c1 },
                         { "gain2", g2 }, { "tone2", t2 }, { "pres2", p2 }, { "vol2", v2 }, { "clip2", (float) c2 } } };
    }

    // clip: 0 Off, 1 Soft, 2 Hard, 3 Asymmetric
    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            makeKing ("Default",          0.50f, 0.70f, 0.50f, 0.50f, 1,   0.50f, 0.70f, 0.50f, 0.50f, 1),
            makeKing ("Edge of Breakup",  0.30f, 0.60f, 0.50f, 0.60f, 1,   0.30f, 0.60f, 0.50f, 0.60f, 1),
            makeKing ("Crunch",           0.55f, 0.60f, 0.50f, 0.55f, 1,   0.55f, 0.60f, 0.50f, 0.55f, 1),
            makeKing ("Hard Rock",        0.70f, 0.65f, 0.60f, 0.50f, 2,   0.70f, 0.65f, 0.60f, 0.50f, 2),
            makeKing ("Asymmetric Fuzz",  0.85f, 0.55f, 0.40f, 0.45f, 3,   0.85f, 0.55f, 0.40f, 0.45f, 3),
            makeKing ("Clean Boost",      0.15f, 0.70f, 0.50f, 0.70f, 0,   0.15f, 0.70f, 0.50f, 0.70f, 0),
            makeKing ("Rhythm + Lead",    0.45f, 0.60f, 0.50f, 0.55f, 1,   0.80f, 0.70f, 0.65f, 0.50f, 2),
        };
        return t;
    }
}

int TheKingProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheKingProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheKingProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* TheKingProcessor::createEditor() { return new TheKingEditor (*this); }

void TheKingProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void TheKingProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

