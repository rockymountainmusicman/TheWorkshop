#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout TunerFxProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "ref", 1 }, "Reference A",
        juce::NormalisableRange<float> (tunefx::kRefMin, tunefx::kRefMax, 0.1f), tunefx::kRefDefault,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); })));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "mute", 1 }, "Mute While Tuning", true));
    return l;
}

TunerFxProcessor::TunerFxProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TunerFxProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && in == out;
}

void TunerFxProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    ring.fill (0.0f);
    writePos = 0;
    muteSm.reset (sampleRate, 0.02);
    muteSm.setCurrentAndTargetValue (apvts.getRawParameterValue ("mute")->load() > 0.5f ? 0.0f : 1.0f);
}

void TunerFxProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
    if (n == 0 || nch == 0) return;

    int w = writePos.load();
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < nch; ++c) s += buffer.getReadPointer (c)[i];
        ring[(size_t) ((w + i) & (kBuf - 1))] = s / (float) nch;
    }
    writePos.store ((w + n) & (kBuf - 1));

    muteSm.setTargetValue (apvts.getRawParameterValue ("mute")->load() > 0.5f ? 0.0f : 1.0f);
    if (muteSm.isSmoothing() || muteSm.getTargetValue() < 0.5f)
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = muteSm.getNextValue();
            for (int c = 0; c < nch; ++c) buffer.getWritePointer (c)[i] *= g;
        }
    }
}

void TunerFxProcessor::copyLatest (float* dest, int n) const
{
    n = juce::jmin (n, kBuf);
    const int end = writePos.load();
    for (int i = 0; i < n; ++i)
        dest[i] = ring[(size_t) ((end - n + i + kBuf) & (kBuf - 1))];
}

juce::AudioProcessorEditor* TunerFxProcessor::createEditor() { return new TunerFxEditor (*this); }

void TunerFxProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TunerFxProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
