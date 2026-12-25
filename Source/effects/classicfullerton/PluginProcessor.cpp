#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout FullertonProcessor::createLayout()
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
    pick ("model", "Amp", { "Radio Shop '46", "Front Porch '55", "Juke Joint '55", "Fullerton '57", "Dance Hall '58", "Roadhouse '58", "Boardwalk '64", "Ballroom '65" }, 3);
    pick ("heart", "Heart", { "Tubes", "Fetzer" }, 1);
    pick ("jack", "Input Jack", { "1", "2" }, 0);
    add ("input", "Input", { -24.0f, 24.0f }, 0.0f, dB);
    add ("volume", "Volume", { 0.0f, 10.0f }, 5.0f, dial);
    add ("treble", "Treble", { 0.0f, 10.0f }, 5.0f, dial);
    add ("middle", "Middle", { 0.0f, 10.0f }, 5.0f, dial);
    add ("bass", "Bass", { 0.0f, 10.0f }, 5.0f, dial);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bright", 1 }, "Bright", false));
    pick ("kick", "Kick", { "Off", "Boost", "Push" }, 0);
    add ("kickdb", "Kick Amount", { 0.0f, 20.0f }, 10.0f, dB);
    add ("output", "Output", { -24.0f, 12.0f }, 0.0f, dB);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

FullertonProcessor::FullertonProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FULLERTON", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pInput = p ("input"); pModel = p ("model"); pHeart = p ("heart"); pJack = p ("jack"); pVolume = p ("volume"); pTreble = p ("treble"); pMiddle = p ("middle");
    pBass = p ("bass"); pBright = p ("bright"); pKick = p ("kick"); pKickDb = p ("kickdb"); pOut = p ("output"); pBypass = p ("bypass");
}

bool FullertonProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

fullerton::Params FullertonProcessor::params() const
{
    fullerton::Params p;
    p.model = juce::roundToInt (pModel->load()); p.fetzer = pHeart->load() > 0.5f; p.lowJack = pJack->load() > 0.5f;
    p.input = juce::Decibels::decibelsToGain ((double) pInput->load()); p.kick = juce::roundToInt (pKick->load()); p.kickDb = pKickDb->load();
    p.knobs.volume = pVolume->load() * 0.1; p.knobs.treble = pTreble->load() * 0.1; p.knobs.middle = pMiddle->load() * 0.1; p.knobs.bass = pBass->load() * 0.1;
    p.knobs.bright = pBright->load() > 0.5f;
    return p;
}

void FullertonProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void FullertonProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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
struct Factory { const char* name; float model, heart, volume, treble, middle, bass, bright, kick, kickDb; };
const Factory factory[] {
    { "The Classic Fullerton pedal",    3, 1, 5.0f, 5.0f, 5.0f, 5.0f, 0, 0, 10 },
    { "Fullerton pedal, kicked hard",   3, 1, 6.5f, 5.5f, 5.0f, 5.0f, 0, 2, 12 },
    { "Guitar: Small tweed, just warm", 3, 0, 4.0f, 5.5f, 5.0f, 5.0f, 0, 0, 10 },
    { "Guitar: Small tweed, dimed",     3, 0, 9.0f, 4.0f, 5.0f, 5.0f, 0, 0, 10 },
    { "Guitar: Juke joint crunch",      2, 0, 7.5f, 6.5f, 5.0f, 5.0f, 0, 0, 10 },
    { "Guitar: Juke joint on fire",     2, 0, 9.5f, 6.0f, 5.0f, 5.0f, 0, 2, 10 },
    { "Guitar: Dance hall rhythm",      4, 0, 6.0f, 6.0f, 5.0f, 4.5f, 1, 0, 10 },
    { "Guitar: Dance hall, pushed",     4, 0, 8.5f, 5.5f, 5.0f, 4.0f, 0, 2, 10 },
    { "Guitar: Boardwalk clean",        6, 0, 5.0f, 6.0f, 5.0f, 4.0f, 0, 0, 10 },
    { "Guitar: Boardwalk breaking up",  6, 0, 8.0f, 5.5f, 5.0f, 3.0f, 0, 2, 10 },
    { "Guitar: Ballroom sparkle",       7, 0, 4.5f, 6.0f, 5.5f, 4.0f, 1, 0, 10 },
    { "Guitar: Ballroom, solo lift",    7, 0, 5.5f, 5.5f, 6.5f, 4.0f, 0, 1, 6 },
    { "Guitar: Radio shop, sweet",      0, 0, 4.0f, 6.0f, 5.0f, 5.0f, 0, 0, 10 },
    { "Guitar: Radio shop, all in",     0, 0, 8.5f, 7.0f, 5.0f, 5.0f, 0, 0, 10 },
    { "Guitar: Front porch, evening",   1, 0, 4.0f, 5.0f, 5.0f, 5.0f, 0, 0, 10 },
    { "Guitar: Front porch, wide open", 1, 0, 10.0f, 5.0f, 5.0f, 5.0f, 0, 2, 8 },
    { "Guitar: Roadhouse clean",        5, 0, 4.0f, 6.0f, 5.5f, 4.5f, 1, 0, 10 },
    { "Guitar: Roadhouse, Saturday",    5, 0, 7.5f, 6.0f, 6.0f, 4.0f, 1, 2, 10 },
    { "Bass: Dance hall, round",        4, 0, 5.0f, 3.5f, 5.0f, 6.5f, 0, 0, 10 },
    { "Bass: Roadhouse, four tens",     5, 0, 5.0f, 4.5f, 6.0f, 6.0f, 0, 0, 10 },
    { "Bass: Ballroom, clean and deep", 7, 0, 4.0f, 4.0f, 6.5f, 6.0f, 0, 0, 10 },
    { "Bass: Small tweed growl",        3, 0, 7.0f, 3.0f, 5.0f, 5.0f, 0, 0, 10 },
    { "Bass: Fetzer, straight in",      4, 1, 6.0f, 4.0f, 5.0f, 6.0f, 0, 0, 10 } };
}

juce::StringArray FullertonProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void FullertonProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& f = factory[i]; set ("model", f.model); set ("heart", f.heart); set ("volume", f.volume); set ("treble", f.treble); set ("middle", f.middle);
    set ("bass", f.bass); set ("bright", f.bright); set ("kick", f.kick); set ("kickdb", f.kickDb);
}

void FullertonProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void FullertonProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* FullertonProcessor::createEditor() { return new FullertonEditor (*this); }
