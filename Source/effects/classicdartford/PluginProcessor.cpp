#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout DartfordProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float, int)> text)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes()
            .withStringFromValueFunction (std::move (text)).withValueFromStringFunction ([] (const String& s) { return s.trim().getFloatValue(); })));
    };
    auto pick = [&l] (const char* id, const char* name, StringArray names, int def) { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, std::move (names), def)); };
    auto dial = [] (float v, int) { return String (v, 1); };
    auto dB = [] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; };
    pick ("plug", "Plug", { "Top Boost", "Normal", "Both" }, 0);
    pick ("jack", "Input Jack", { "1", "2" }, 0);
    add ("input", "Input", { -24.0f, 24.0f }, 0.0f, dB);
    add ("normal", "Normal Volume", { 0.0f, 10.0f }, 5.0f, dial);
    add ("boost", "Top Boost Volume", { 0.0f, 10.0f }, 5.0f, dial);
    add ("treble", "Treble", { 0.0f, 10.0f }, 5.0f, dial);
    add ("bass", "Bass", { 0.0f, 10.0f }, 5.0f, dial);
    add ("cut", "Cut", { 0.0f, 10.0f }, 3.0f, dial);
    pick ("kick", "Kick", { "Off", "Boost", "Push" }, 0);
    add ("kickdb", "Kick Amount", { 0.0f, 20.0f }, 10.0f, dB);
    add ("output", "Output", { -24.0f, 12.0f }, 0.0f, dB);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

DartfordProcessor::DartfordProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DARTFORD", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pInput = p ("input"); pPlug = p ("plug"); pJack = p ("jack"); pNormal = p ("normal"); pBoost = p ("boost"); pTreble = p ("treble"); pBass = p ("bass"); pCut = p ("cut");
    pKick = p ("kick"); pKickDb = p ("kickdb"); pOut = p ("output"); pBypass = p ("bypass");
}

bool DartfordProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

dartford::Params DartfordProcessor::params() const
{
    dartford::Params p;
    p.plug = juce::roundToInt (pPlug->load()); p.lowJack = pJack->load() > 0.5f;
    p.input = juce::Decibels::decibelsToGain ((double) pInput->load()); p.kick = juce::roundToInt (pKick->load()); p.kickDb = pKickDb->load();
    p.knobs.normal = pNormal->load() * 0.1; p.knobs.boost = pBoost->load() * 0.1; p.knobs.treble = pTreble->load() * 0.1; p.knobs.bass = pBass->load() * 0.1; p.knobs.cut = pCut->load() * 0.1;
    return p;
}

void DartfordProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void DartfordProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), chans = juce::jmin (2, ins, buffer.getNumChannels());
    if (total == 0 || chans == 0) return;
    wet.setTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f); out.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const auto p = params(); float top = 0.0f;
    for (int at = 0; at < total; at += dry.getNumSamples())            // a host may send more than it promised
    {
        const int n = juce::jmin (dry.getNumSamples(), total - at);
        float* x[2] = { buffer.getWritePointer (0, at), buffer.getWritePointer (chans > 1 ? 1 : 0, at) };
        for (int c = 0; c < chans; ++c) dry.copyFrom (c, 0, x[c], n);
        engine.process (x, chans, n, p); top = juce::jmax (top, (float) engine.lastHeat());
        for (int i = 0; i < n; ++i)
        {
            const float w = wet.getNextValue(), g = out.getNextValue();
            for (int c = 0; c < chans; ++c) x[c][i] = w >= 1.0f ? x[c][i] * g : w <= 0.0f ? dry.getSample (c, i) : dry.getSample (c, i) * (1.0f - w) + x[c][i] * g * w;
        }
    }
    if (chans == 1 && getMainBusNumOutputChannels() > 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, total);
    if (pBypass->load() > 0.5f) top = 0.0f;
    if (top > heat.load()) heat.store (top);
}

namespace
{
struct Factory { const char* name; float plug, normal, boost, treble, bass, cut, kick, kickDb; };
const Factory factory[] {
    { "Plug in and play",                0, 5.0f, 5.0f, 5.0f, 5.0f, 3.0f, 0, 10 },
    { "Guitar: Morning chime",           0, 5.0f, 3.5f, 6.0f, 5.0f, 2.0f, 0, 10 },
    { "Guitar: Jangle on twelve",        0, 5.0f, 4.5f, 6.5f, 3.5f, 2.5f, 0, 10 },
    { "Guitar: Edge of the platform",    0, 5.0f, 6.0f, 5.5f, 4.5f, 4.0f, 0, 10 },
    { "Guitar: Full steam",              0, 5.0f, 9.0f, 5.0f, 4.0f, 5.5f, 0, 10 },
    { "Guitar: Treble booster, all up",  0, 5.0f, 8.0f, 6.0f, 2.0f, 5.0f, 2, 12 },
    { "Guitar: Solo lift",               0, 5.0f, 5.5f, 5.5f, 5.0f, 4.0f, 1, 6 },
    { "Guitar: Normal, plain and warm",  1, 5.0f, 5.0f, 5.0f, 5.0f, 2.0f, 0, 10 },
    { "Guitar: Normal, pushed hard",     1, 9.0f, 5.0f, 5.0f, 5.0f, 4.0f, 2, 8 },
    { "Guitar: Both, thick rhythm",      2, 7.0f, 5.5f, 5.0f, 5.0f, 4.0f, 0, 10 },
    { "Guitar: Both, wide open",         2, 9.0f, 9.0f, 5.5f, 4.0f, 6.0f, 0, 10 },
    { "Bass: Normal, round and clean",   1, 5.0f, 5.0f, 5.0f, 5.0f, 6.0f, 0, 10 },
    { "Bass: Beat group thump",          1, 7.5f, 5.0f, 5.0f, 5.0f, 7.5f, 0, 10 },
    { "Bass: Top Boost growl",           0, 5.0f, 7.0f, 4.0f, 8.0f, 6.0f, 0, 10 } };
}

juce::StringArray DartfordProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void DartfordProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& f = factory[i]; set ("plug", f.plug); set ("normal", f.normal); set ("boost", f.boost); set ("treble", f.treble); set ("bass", f.bass);
    set ("cut", f.cut); set ("kick", f.kick); set ("kickdb", f.kickDb);
}

void DartfordProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void DartfordProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* DartfordProcessor::createEditor() { return new DartfordEditor (*this); }
