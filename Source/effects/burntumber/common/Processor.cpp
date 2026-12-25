#include "Processor.h"

namespace burntumberpedal
{
juce::AudioProcessorValueTreeState::ParameterLayout Processor::layout (const Spec& s)
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l; const auto& p = s.presets.front();
    auto add = [&l] (const char* id, const char* name, NormalisableRange<float> r, float def, const char* unit)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([unit] (float v, int) { return (*unit != 0 && v > 0.04f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + unit; })
            .withValueFromStringFunction ([] (const String& t) { return t.trim().getFloatValue(); })));
    };
    add ("drive", s.knob[0], { 0.0f, 10.0f }, p.drive, ""); add ("tone", s.knob[1], { 0.0f, 10.0f }, p.tone, ""); add ("level", s.knob[2], { 0.0f, 10.0f }, p.level, "");
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "voice", 1 }, s.voice, s.voices, p.voice));
    add ("trim", "Input Trim", { -12.0f, 24.0f }, 0.0f, " dB");
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

Processor::Processor (Spec s)
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      spec (std::move (s)), apvts (*this, nullptr, "PEDAL", layout (spec))
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pDrive = p ("drive"); pTone = p ("tone"); pLevel = p ("level"); pVoice = p ("voice"); pTrim = p ("trim"); pBypass = p ("bypass");
}

bool Processor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet(); const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
}

Settings Processor::settings() const { return { pDrive->load() * 0.1, pTone->load() * 0.1, pLevel->load() * 0.1, pVoice->load() }; }

void Processor::prepareToPlay (double rate, int block)
{
    delay = juce::jmin (15, start (rate, settings())); setLatencySamples (delay); past = {}; at = 0; dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    trim.reset (rate, 0.02); trim.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pTrim->load()));
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), chans = juce::jmin (2, getMainBusNumInputChannels(), buffer.getNumChannels());
    if (total == 0 || chans == 0) return;
    wet.setTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f); trim.setTargetValue (juce::Decibels::decibelsToGain (pTrim->load()));
    const auto s = settings(); float top = 0.0f;
    for (int from = 0; from < total; from += dry.getNumSamples())                  // a host may send more than it promised
    {
        const int n = juce::jmin (dry.getNumSamples(), total - from);
        float* x[2] = { buffer.getWritePointer (0, from), buffer.getWritePointer (chans > 1 ? 1 : 0, from) };
        for (int i = 0; i < n; ++i)
        {
            const float g = trim.getNextValue();
            for (int c = 0; c < chans; ++c)
            {
                auto& line = past[(size_t) c]; line[(size_t) at] = x[c][i]; dry.setSample (c, i, line[(size_t) ((at - delay) & 15)]);
                x[c][i] *= g; top = juce::jmax (top, std::abs (x[c][i]));
            }
            at = (at + 1) & 15;
        }
        run (x, chans, n, s);
        for (int i = 0; i < n; ++i)
        {
            const float w = wet.getNextValue();
            if (w < 1.0f) for (int c = 0; c < chans; ++c) x[c][i] = w <= 0.0f ? dry.getSample (c, i) : dry.getSample (c, i) * (1.0f - w) + x[c][i] * w;
        }
    }
    if (chans == 1 && getMainBusNumOutputChannels() > 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, total);
    if (pBypass->load() < 0.5f && top > loudest.load()) loudest.store (top);
}

juce::StringArray Processor::presetNames() const { juce::StringArray n; for (auto& p : spec.presets) n.add (p.name); return n; }

void Processor::applyPreset (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) spec.presets.size())) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& p = spec.presets[(size_t) i]; set ("drive", p.drive); set ("tone", p.tone); set ("level", p.level); set ("voice", (float) p.voice);
}

void Processor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
}
