#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout GoldenBeastProcessor::createLayout()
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
    pick ("model", "Amp", { "Hanwell '64", "Bletchley '68", "Milton Keynes '82" }, 1);
    pick ("plug", "Plug", { "Bright", "Normal", "Both" }, 0);
    pick ("jack", "Input Jack", { "1", "2" }, 0);
    add ("input", "Input", { -24.0f, 24.0f }, 0.0f, dB);
    add ("bright", "Bright Volume", { 0.0f, 10.0f }, 5.0f, dial);
    add ("normal", "Normal Volume", { 0.0f, 10.0f }, 5.0f, dial);
    add ("gain", "Gain", { 0.0f, 10.0f }, 5.0f, dial);
    add ("master", "Master", { 0.0f, 10.0f }, 5.0f, dial);
    add ("treble", "Treble", { 0.0f, 10.0f }, 5.0f, dial);
    add ("middle", "Middle", { 0.0f, 10.0f }, 5.0f, dial);
    add ("bass", "Bass", { 0.0f, 10.0f }, 5.0f, dial);
    pick ("kick", "Kick", { "Off", "Boost", "Push" }, 0);
    add ("kickdb", "Kick Amount", { 0.0f, 20.0f }, 10.0f, dB);
    add ("output", "Output", { -24.0f, 12.0f }, 0.0f, dB);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

GoldenBeastProcessor::GoldenBeastProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GOLDENBEAST", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pInput = p ("input"); pModel = p ("model"); pPlug = p ("plug"); pJack = p ("jack"); pBright = p ("bright"); pNormal = p ("normal"); pGain = p ("gain"); pMaster = p ("master");
    pTreble = p ("treble"); pMiddle = p ("middle"); pBass = p ("bass"); pKick = p ("kick"); pKickDb = p ("kickdb"); pOut = p ("output"); pBypass = p ("bypass");
}

bool GoldenBeastProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

goldenbeast::Params GoldenBeastProcessor::params() const
{
    goldenbeast::Params p;
    p.model = juce::roundToInt (pModel->load()); p.plug = juce::roundToInt (pPlug->load()); p.lowJack = pJack->load() > 0.5f;
    p.input = juce::Decibels::decibelsToGain ((double) pInput->load()); p.kick = juce::roundToInt (pKick->load()); p.kickDb = pKickDb->load();
    p.knobs.bright = pBright->load() * 0.1; p.knobs.normal = pNormal->load() * 0.1; p.knobs.gain = pGain->load() * 0.1; p.knobs.master = pMaster->load() * 0.1;
    p.knobs.treble = pTreble->load() * 0.1; p.knobs.middle = pMiddle->load() * 0.1; p.knobs.bass = pBass->load() * 0.1;
    return p;
}

void GoldenBeastProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void GoldenBeastProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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
// "one" and "two" are Bright and Normal Volume, or Gain and Master on the '82
struct Factory { const char* name; float model, plug, one, two, treble, middle, bass, kick, kickDb; };
const Factory factory[] {
    { "Top of the bill",                   1, 0, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f, 0, 10 },
    { "Guitar: '64, clean and woody",      0, 0, 2.5f, 5.0f, 5.5f, 5.0f, 5.0f, 0, 10 },
    { "Guitar: '64, blues in a pub",       0, 0, 5.5f, 5.0f, 5.5f, 6.0f, 4.0f, 0, 10 },
    { "Guitar: '64, both channels",        0, 2, 5.0f, 5.5f, 5.0f, 5.5f, 4.0f, 0, 10 },
    { "Guitar: '68, ringing rhythm",       1, 0, 2.0f, 5.0f, 4.0f, 6.0f, 6.0f, 0, 10 },
    { "Guitar: '68, two channels joined",  1, 2, 4.5f, 5.0f, 4.5f, 6.5f, 4.0f, 0, 10 },
    { "Guitar: '68, everything up",        1, 2, 9.0f, 9.0f, 4.0f, 7.0f, 2.0f, 0, 10 },
    { "Guitar: '68, Normal and fat",       1, 1, 5.0f, 6.5f, 7.0f, 6.0f, 3.5f, 0, 10 },
    { "Guitar: '82, tight crunch",         2, 0, 4.0f, 4.0f, 5.5f, 6.0f, 5.0f, 0, 10 },
    { "Guitar: '82, stage lead",           2, 0, 7.5f, 4.0f, 5.5f, 7.0f, 4.5f, 0, 10 },
    { "Guitar: '82, pedal in front",       2, 0, 5.0f, 4.0f, 6.0f, 6.0f, 4.0f, 2, 12 },
    { "Bass: '64, round and warm",         0, 1, 5.0f, 3.5f, 4.0f, 5.0f, 6.0f, 0, 10 },
    { "Bass: '68, Normal with growl",      1, 1, 5.0f, 5.5f, 6.0f, 6.0f, 5.0f, 0, 10 },
    { "Bass: '68, bright grind",           1, 2, 4.0f, 6.0f, 4.5f, 6.5f, 5.5f, 0, 10 } };
}

juce::StringArray GoldenBeastProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void GoldenBeastProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& f = factory[i]; const bool late = f.model > 1.5f; set ("model", f.model); set ("plug", f.plug); set (late ? "gain" : "bright", f.one); set (late ? "master" : "normal", f.two);
    set ("treble", f.treble); set ("middle", f.middle); set ("bass", f.bass); set ("kick", f.kick); set ("kickdb", f.kickDb);
}

void GoldenBeastProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void GoldenBeastProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* GoldenBeastProcessor::createEditor() { return new GoldenBeastEditor (*this); }
