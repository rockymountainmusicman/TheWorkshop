#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout SparkProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "freq", 1 }, "Frequency",
        NormalisableRange<float> (500.0f, 12000.0f, 1.0f, 0.4f), 3000.0f,
        AudioParameterFloatAttributes().withLabel ("Hz")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Drive",
        NormalisableRange<float> (0.0f, 36.0f, 0.1f), 12.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "character", 1 }, "Character",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f,
        AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Amount",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
        AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-18.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "listen", 1 }, "Listen (exciter only)", false));

    return { p.begin(), p.end() };
}

SparkProcessor::SparkProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pFreq   = apvts.getRawParameterValue ("freq");
    pDrive  = apvts.getRawParameterValue ("drive");
    pChar   = apvts.getRawParameterValue ("character");
    pAmount = apvts.getRawParameterValue ("amount");
    pOut    = apvts.getRawParameterValue ("output");
    pListen = apvts.getRawParameterValue ("listen");
}

bool SparkProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()))
        || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());   // mono in, stereo out
}

void SparkProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (1, samplesPerBlock);

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, (juce::uint32) kMaxChannels };
    for (auto* f : { &hpIn, &hpOut })
    {
        f->prepare (spec);
        f->setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        f->reset();
    }
    lastFreq = -1.0f;

    // No oversampling: the saturator is alias-suppressed with ADAA (Adaa.h), so there is no latency either.
    setLatencySamples (0);
    satBias = *pChar * 0.01 * 0.9;
    for (int ch = 0; ch < kMaxChannels; ++ch)
    {
        sat[ch].curve.set (satBias);
        sat[ch].prepare (sr, kSplitHz, 1.0 + std::abs (sat[ch].curve.tb));
        dryMatch[ch].reset();
    }

    dryBuf.setSize (kMaxChannels, maxBlock);
    wetBuf.setSize (kMaxChannels, maxBlock);

    driveSm.reset (sr, 0.03);   driveSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((float) *pDrive));
    amountSm.reset (sr, 0.03);  amountSm.setCurrentAndTargetValue (*pAmount * 0.01f);
    outSm.reset (sr, 0.03);     outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((float) *pOut));
    biasSm.reset (sr, 0.03); biasSm.setCurrentAndTargetValue (*pChar * 0.01f * 0.9f);
}

void SparkProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int nch = juce::jmin (buffer.getNumChannels(), kMaxChannels);

    if (getTotalNumInputChannels() == 1 && nch == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, total);   // mono in, stereo out: same signal on both sides
    else
        for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
            buffer.clear (i, 0, total);
    if (nch == 0) return;

    // Targets for this block
    const float freq = juce::jlimit (20.0f, (float) (sr * 0.45), pFreq->load());
    if (freq != lastFreq)
    {
        hpIn.setCutoffFrequency (freq);
        hpOut.setCutoffFrequency (freq);
        lastFreq = freq;
    }
    driveSm.setTargetValue (juce::Decibels::decibelsToGain (pDrive->load()));
    amountSm.setTargetValue (pAmount->load() * 0.01f);
    outSm.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    biasSm.setTargetValue (pChar->load() * 0.01f * 0.9f);

    juce::dsp::AudioBlock<float> whole (buffer.getArrayOfWritePointers(), (size_t) nch, (size_t) total);
    for (int start = 0; start < total; start += maxBlock)
        processChunk (whole.getSubBlock ((size_t) start, (size_t) juce::jmin (maxBlock, total - start)));
}

void SparkProcessor::processChunk (juce::dsp::AudioBlock<float> block)
{
    const int n = (int) block.getNumSamples();
    const int nch = (int) block.getNumChannels();
    const bool listen = pListen->load() > 0.5f;

    for (int ch = 0; ch < nch; ++ch)
    {
        juce::FloatVectorOperations::copy (dryBuf.getWritePointer (ch), block.getChannelPointer ((size_t) ch), n);
        juce::FloatVectorOperations::copy (wetBuf.getWritePointer (ch), block.getChannelPointer ((size_t) ch), n);
    }

    auto wet = juce::dsp::AudioBlock<float> (wetBuf).getSubsetChannelBlock (0, (size_t) nch).getSubBlock (0, (size_t) n);

    // 1) isolate the high band
    hpIn.process (juce::dsp::ProcessContextReplacing<float> (wet));

    // 2) drive
    for (int i = 0; i < n; ++i)
    {
        const float g = driveSm.getNextValue();
        for (int ch = 0; ch < nch; ++ch) wet.getChannelPointer ((size_t) ch)[i] *= g;
    }

    // 3) saturate, alias-suppressed without oversampling (ADAA keeps the new harmonics from folding back as aliasing)
    for (int i = 0; i < n; ++i)
    {
        const float b = biasSm.getNextValue();          // 0 = symmetric (odd harmonics), up = asymmetric (even harmonics)
        if (std::abs (b - satBias) > 1.0e-3 && (i & 31) == 0)   // the curve follows the knob every 32 samples
        {
            satBias = b;
            for (int ch = 0; ch < kMaxChannels; ++ch)
            {
                sat[ch].curve.set (b);
                sat[ch].curveChanged();
                sat[ch].setCeiling (1.0 + std::abs (sat[ch].curve.tb));
            }
        }
        const double tb = sat[0].curve.tb;
        const float norm = (float) (1.0 / (1.0 - tb * tb));   // keeps small-signal gain at 1
        for (int ch = 0; ch < nch; ++ch)
        {
            auto* d = wet.getChannelPointer ((size_t) ch);
            d[i] = (float) (sat[ch].process ((double) d[i]) * norm);
        }
    }

    // 4) remove DC and anything below the chosen frequency that the saturator created
    hpOut.process (juce::dsp::ProcessContextReplacing<float> (wet));

    // 5) mix: dry (phase-matched) + amount * exciter, then output gain
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float a = amountSm.getNextValue();
        const float o = outSm.getNextValue();
        for (int ch = 0; ch < nch; ++ch)
        {
            const float d = (float) dryMatch[ch].process (dryBuf.getReadPointer (ch)[i]);
            const float w = wet.getChannelPointer ((size_t) ch)[i] * a;
            peak = juce::jmax (peak, std::abs (w));
            block.getChannelPointer ((size_t) ch)[i] = (listen ? w : d + w) * o;
        }
    }
    wetPeak.store (juce::jmax (peak, wetPeak.load() * 0.9f));
}

namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
        { "Default", {  } },
        { "Air", { { "freq", 8000.0f }, { "drive", 12.0f }, { "character", 20.0f }, { "amount", 25.0f } } },
        { "Presence", { { "freq", 4000.0f }, { "drive", 10.0f }, { "character", 30.0f }, { "amount", 25.0f } } },
        { "Warm Sparkle", { { "freq", 3000.0f }, { "drive", 14.0f }, { "character", 80.0f }, { "amount", 30.0f } } },
        { "Vocal Bite", { { "freq", 3500.0f }, { "drive", 16.0f }, { "character", 25.0f }, { "amount", 35.0f } } },
        { "Subtle Gloss", { { "freq", 6000.0f }, { "drive", 8.0f }, { "character", 40.0f }, { "amount", 15.0f } } },
        { "Aggressive Edge", { { "freq", 2000.0f }, { "drive", 24.0f }, { "character", 10.0f }, { "amount", 50.0f } } }
        };
        return t;
    }
}

int SparkProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String SparkProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void SparkProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;

    // every parameter goes back to its default first, except the ones a preset should not change
    const juce::StringArray keep { "output" };
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (p->paramID))
                p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* SparkProcessor::createEditor() { return new SparkEditor (*this); }

void SparkProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void SparkProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

