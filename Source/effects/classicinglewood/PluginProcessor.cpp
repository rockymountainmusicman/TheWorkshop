#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout InglewoodProcessor::createLayout()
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
    pick ("model", "Amp", { "Inglewood '57", "Torrance '59", "Lubbock '58" }, 2);
    add ("input", "Input", { -24.0f, 24.0f }, 0.0f, dB);
    add ("volume", "Volume", { 0.0f, 10.0f }, 5.0f, dial);
    add ("treble", "Treble", { 0.0f, 10.0f }, 5.0f, dial);
    add ("bass", "Bass", { 0.0f, 10.0f }, 5.0f, dial);
    add ("speed", "Speed", { 0.0f, 10.0f }, 5.0f, dial);
    add ("depth", "Depth", { 0.0f, 10.0f }, 7.0f, dial);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "mellow", 1 }, "Mellow", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "vibrato", 1 }, "Vibrato", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "stereo", 1 }, "Stereo", true));
    pick ("kick", "Kick", { "Off", "Boost", "Push" }, 0);
    add ("kickdb", "Kick Amount", { 0.0f, 20.0f }, 10.0f, dB);
    add ("output", "Output", { -24.0f, 12.0f }, 0.0f, dB);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

InglewoodProcessor::InglewoodProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "INGLEWOOD", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pInput = p ("input"); pModel = p ("model"); pVolume = p ("volume"); pTreble = p ("treble"); pBass = p ("bass"); pSpeed = p ("speed"); pDepth = p ("depth"); pMellow = p ("mellow"); pVibrato = p ("vibrato"); pStereo = p ("stereo");
    pKick = p ("kick"); pKickDb = p ("kickdb"); pOut = p ("output"); pBypass = p ("bypass");
}

bool InglewoodProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

inglewood::Params InglewoodProcessor::params() const
{
    inglewood::Params p;
    p.model = juce::roundToInt (pModel->load()); p.input = juce::Decibels::decibelsToGain ((double) pInput->load()); p.kick = juce::roundToInt (pKick->load()); p.kickDb = pKickDb->load();
    p.knobs.volume = pVolume->load() * 0.1; p.knobs.treble = pTreble->load() * 0.1; p.knobs.bass = pBass->load() * 0.1; 
    p.knobs.speed = pSpeed->load() * 0.1; p.knobs.depth = pDepth->load() * 0.1; p.knobs.mellow = pMellow->load() > 0.5f; p.knobs.vibrato = pVibrato->load() > 0.5f; p.knobs.stereo = pStereo->load() > 0.5f;
    return p;
}

void InglewoodProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void InglewoodProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), given = juce::jmin (2, ins, buffer.getNumChannels()); int chans = given;
    if (total == 0 || given == 0) return;
    wet.setTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f); out.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const auto p = params(); float top = 0.0f;
    if (chans == 1 && getMainBusNumOutputChannels() > 1 && buffer.getNumChannels() > 1 && inglewood::Channel::splits (p)) { buffer.copyFrom (1, 0, buffer, 0, 0, total); chans = 2; }      // one guitar in, two speakers out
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
    for (int c = 0; c < 2; ++c) sway[c].store (p.knobs.vibrato && pBypass->load() < 0.5f ? (float) engine.swayAt (c) : 0.0f);
}

namespace
{
struct Factory { const char* name; float model, volume, treble, bass, speed, depth, mellow, vibrato, stereo, kick, kickDb; };
const Factory factory[] {
    { "Two speakers, one tide",         2, 5.0f, 5.0f, 5.0f, 5.0f, 7.0f, 0, 1, 1, 0, 10 },
    { "Guitar: West Texas ballad",      2, 5.0f, 5.5f, 5.0f, 3.5f, 6.0f, 0, 1, 1, 0, 10 },
    { "Guitar: Wide and slow",          2, 4.0f, 6.0f, 4.5f, 0.0f, 9.0f, 0, 1, 1, 0, 10 },
    { "Guitar: Just a shimmer",         2, 5.0f, 6.0f, 4.5f, 6.0f, 2.5f, 0, 1, 1, 0, 10 },
    { "Guitar: Lubbock, no vibrato",    2, 5.0f, 5.5f, 5.0f, 5.0f, 7.0f, 0, 0, 1, 0, 10 },
    { "Guitar: Small combo sway",       0, 5.0f, 5.5f, 5.0f, 5.0f, 8.0f, 0, 1, 0, 0, 10 },
    { "Guitar: Small combo, turned up", 0, 9.0f, 5.5f, 5.0f, 4.0f, 6.0f, 0, 1, 0, 2, 10 },
    { "Guitar: Torrance deep water",    1, 5.0f, 5.5f, 5.0f, 4.0f, 10.0f, 0, 1, 0, 0, 10 },
    { "Guitar: Torrance rotary",        1, 5.5f, 5.0f, 5.5f, 10.0f, 7.0f, 0, 1, 0, 0, 10 },
    { "Guitar: Mellow and late",        1, 5.0f, 4.0f, 5.0f, 2.5f, 5.0f, 1, 1, 0, 0, 10 },
    { "Guitar: Steel on the pier",      2, 5.0f, 6.5f, 4.0f, 6.5f, 5.0f, 0, 1, 1, 1, 4 },
    { "Bass: Torrance, clean",          1, 5.0f, 4.0f, 6.0f, 5.0f, 7.0f, 0, 0, 0, 0, 10 },
    { "Bass: Slow undertow",            1, 5.0f, 4.0f, 6.0f, 1.0f, 3.5f, 1, 1, 0, 0, 10 } };
}

juce::StringArray InglewoodProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void InglewoodProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& f = factory[i]; set ("model", f.model); set ("volume", f.volume); set ("treble", f.treble); set ("bass", f.bass); set ("speed", f.speed); set ("depth", f.depth);
    set ("mellow", f.mellow); set ("vibrato", f.vibrato); set ("stereo", f.stereo); set ("kick", f.kick); set ("kickdb", f.kickDb);
}

void InglewoodProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void InglewoodProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* InglewoodProcessor::createEditor() { return new InglewoodEditor (*this); }
