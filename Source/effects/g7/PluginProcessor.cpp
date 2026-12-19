#include "PluginProcessor.h"
#include "PluginEditor.h"

const char* const TheG7Processor::sliderIds[g7::kNumSliders] = { "b100", "b200", "b400", "b800", "b1k6", "b3k2", "b6k4", "level" };

juce::AudioProcessorValueTreeState::ParameterLayout TheG7Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    const char* names[g7::kNumSliders] = { "100 Hz", "200 Hz", "400 Hz", "800 Hz", "1.6 kHz", "3.2 kHz", "6.4 kHz", "Level" };
    for (int i = 0; i < g7::kNumSliders; ++i)
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { sliderIds[i], 1 }, names[i],
            juce::NormalisableRange<float> (-15.f, 15.f, 0.1f), 0.f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); })));
    return l;
}

TheG7Processor::TheG7Processor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool TheG7Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

std::array<double, g7::kNumSliders> TheG7Processor::readPositions() const
{
    std::array<double, g7::kNumSliders> p {};
    for (int i = 0; i < g7::kNumSliders; ++i)
        p[(size_t) i] = g7::positionFromMark (apvts.getRawParameterValue (sliderIds[i])->load());
    return p;
}

void TheG7Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (64, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        2, oversampleLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing ((size_t) maxBlock);
    setLatencySamples ((int) std::ceil (oversampling->getLatencyInSamples()));

    current = readPositions();
    eq.prepare (sampleRate * (1 << oversampleLog2));
    eq.setPositions (current);
    eq.reset();
    smoothCoeff = 1.0 - std::exp (-(double) subBlock / (0.03 * sampleRate));   // about 30 ms to follow a slider
}

void TheG7Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    if (numCh == 0 || oversampling == nullptr) return;

    if (getTotalNumInputChannels() == 1 && numCh == 2)       // mono in, stereo out: same signal on both sides
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    const auto target = readPositions();
    eq.drive = 0.0;
    const size_t os = (size_t) 1 << oversampleLog2;

    // never hand the oversampler more than it was prepared for
    juce::dsp::AudioBlock<float> full (buffer);
    for (size_t pos = 0; pos < full.getNumSamples(); pos += (size_t) maxBlock)
    {
        const size_t len = std::min ((size_t) maxBlock, full.getNumSamples() - pos);
        auto in = full.getSubsetChannelBlock (0, (size_t) numCh).getSubBlock (pos, len);
        auto up = oversampling->processSamplesUp (in);

        for (size_t start = 0; start < up.getNumSamples(); start += (size_t) subBlock * os)
        {
            // sliders glide to where they were moved (the circuit is rebuilt only when something actually changed)
            bool moving = false;
            for (int i = 0; i < g7::kNumSliders; ++i)
            {
                auto& c = current[(size_t) i];
                const double t = target[(size_t) i];
                if (c == t) continue;
                c += (t - c) * smoothCoeff;
                if (std::abs (t - c) < 1.0e-4) c = t;
                moving = true;
            }
            if (moving) eq.setPositions (current);

            const size_t end = std::min (up.getNumSamples(), start + (size_t) subBlock * os);
            for (int c = 0; c < numCh; ++c)
            {
                auto* d = up.getChannelPointer ((size_t) c);
                for (size_t i = start; i < end; ++i) d[i] = (float) eq.processSample (c, (double) d[i]);
            }
        }
        oversampling->processSamplesDown (in);
    }

    if (numCh == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    drive.store ((float) eq.drive);
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::array<float, g7::kNumSliders> marks; };   // 100 200 400 800 1.6k 3.2k 6.4k Level

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Flat",                 {   0,   0,   0,   0,   0,   0,   0,  0 } },
            { "Lead Mid Push",        {   0,   0,   4,   8,   4,   0,  -2,  2 } },
            { "Clean Boost",          {   0,   0,   0,   2,   0,   0,   0, 10 } },
            { "Scooped Rhythm",       {   5,   2,  -4,  -8,  -3,   4,   3,  2 } },
            { "Clean Sparkle",        {  -2,   0,   0,   0,   2,   5,   6,  0 } },
            { "Tight Low End",        { -10,  -4,   0,   2,   0,   0,   0,  1 } },
            { "Neck Pickup Clarity",  {   0,  -3,  -4,   0,   3,   3,   0,  1 } },
            { "Fuzz Tamer",           {   0,   2,   3,   0,  -2,  -6, -10,  0 } },
            { "Before The Amp",       {  -6,  -2,   2,   6,   4,   0,  -4,  4 } },
            { "Old Radio",            { -15, -15,  -6,  10,   8, -10, -15,  6 } },
        };
        return t;
    }
}

int TheG7Processor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TheG7Processor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TheG7Processor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (int i = 0; i < g7::kNumSliders; ++i)
        if (auto* p = apvts.getParameter (sliderIds[i]))
            p->setValueNotifyingHost (p->convertTo0to1 (t[(size_t) index].marks[(size_t) i]));
}

juce::AudioProcessorEditor* TheG7Processor::createEditor() { return new TheG7Editor (*this); }

void TheG7Processor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TheG7Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
