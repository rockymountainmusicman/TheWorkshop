#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
struct DialInfo { const char* id; const char* name; float start; double bumblebee::Knobs::* at; };
const DialInfo dialInfo[BumblebeeProcessor::Dials] {
    { "volume", "Volume", 5.0f, &bumblebee::Knobs::volume }, { "treble", "Treble", 5.0f, &bumblebee::Knobs::treble }, { "mid", "Middle", 5.0f, &bumblebee::Knobs::mid }, { "bass", "Bass", 5.0f, &bumblebee::Knobs::bass },
    { "trim", "Trim", 3.0f, &bumblebee::Knobs::trim }, { "drive", "Drive", 5.0f, &bumblebee::Knobs::drive }, { "ratio", "Ratio", 5.0f, &bumblebee::Knobs::ratio }, { "master", "Master", 5.0f, &bumblebee::Knobs::master }, { "presence", "Presence", 5.0f, &bumblebee::Knobs::presence },
    { "treble2", "After-Drive Treble", 5.0f, &bumblebee::Knobs::treble2 }, { "mid2", "After-Drive Middle", 5.0f, &bumblebee::Knobs::mid2 }, { "bass2", "After-Drive Bass", 5.0f, &bumblebee::Knobs::bass2 } };
}

juce::AudioProcessorValueTreeState::ParameterLayout BumblebeeProcessor::createLayout()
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
    pick ("model", "Amp", { "Hive '84 Clean", "Hive '84 Drive", "Hive '97 Clean", "Hive '97 Drive", "Meadow '76" }, 1);
    pick ("power", "Power", { "Preamp", "50 W", "100 W" }, 0);
    add ("input", "Input", { -24.0f, 24.0f }, 0.0f, dB);
    for (const auto& d : dialInfo) add (d.id, d.name, { 0.0f, 10.0f }, d.start, dial);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "low", 1 }, "Low Filter", 1, 7, 7)); l.add (std::make_unique<AudioParameterInt> (ParameterID { "high", 1 }, "High Filter", 1, 7, 3));
    for (auto [id, name] : { std::pair<const char*, const char*> { "bright", "Bright" }, { "deep", "Deep" }, { "jazz", "Jazz" }, { "lift", "Lift" } }) l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, false));
    pick ("kick", "Kick", { "Off", "Boost", "Push" }, 0);
    add ("kickdb", "Kick Amount", { 0.0f, 20.0f }, 10.0f, dB);
    add ("output", "Output", { -24.0f, 12.0f }, 0.0f, dB);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

BumblebeeProcessor::BumblebeeProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BUMBLEBEE", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pInput = p ("input"); pModel = p ("model"); pPower = p ("power"); for (size_t i = 0; i < Dials; ++i) pDial[i] = p (dialInfo[i].id);
    pLow = p ("low"); pHigh = p ("high"); pBright = p ("bright"); pDeep = p ("deep"); pJazz = p ("jazz"); pLift = p ("lift");
    pKick = p ("kick"); pKickDb = p ("kickdb"); pOut = p ("output"); pBypass = p ("bypass");
}

bool BumblebeeProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

bumblebee::Params BumblebeeProcessor::params() const
{
    bumblebee::Params p;
    p.model = juce::roundToInt (pModel->load()); p.input = juce::Decibels::decibelsToGain ((double) pInput->load()); p.kick = juce::roundToInt (pKick->load()); p.kickDb = pKickDb->load();
    p.power = juce::roundToInt (pPower->load()); auto& k = p.knobs; for (size_t i = 0; i < Dials; ++i) k.*dialInfo[i].at = pDial[i]->load() * 0.1;
    k.low = juce::roundToInt (pLow->load()) - 1; k.high = juce::roundToInt (pHigh->load()) - 1; k.bright = pBright->load() > 0.5f; k.deep = pDeep->load() > 0.5f; k.jazz = pJazz->load() > 0.5f; k.lift = pLift->load() > 0.5f;
    return p;
}

void BumblebeeProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void BumblebeeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), given = juce::jmin (2, ins, buffer.getNumChannels()); const int chans = given;
    if (total == 0 || given == 0) return;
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
struct Factory { const char* name; int model, power; float dial[BumblebeeProcessor::Dials]; int low, high; bool bright, deep, jazz, lift; int kick; float kickDb; };
// dials in order: Volume, Treble, Middle, Bass, Trim, Drive, Ratio, Master, Presence, then Treble, Middle and Bass after the drive
const Factory factory[] {
    { "First flight",                     1, 0, { 5.0f, 5.5f, 5.0f, 4.5f, 3.0f, 5.0f, 5.0f, 4.9f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, false, false, false, false, 0, 10 },
    { "Guitar: Hive clean, honey",        0, 0, { 5.0f, 5.5f, 6.0f, 5.0f, 3.0f, 5.0f, 5.0f, 3.2f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, false, true,  false, false, 0, 10 },
    { "Guitar: Jazz box, after dark",     0, 2, { 5.0f, 3.5f, 6.0f, 5.5f, 3.0f, 5.0f, 5.0f, 7.6f, 3.5f, 5.0f, 5.0f, 5.0f }, 7, 3, false, false, true,  false, 0, 10 },
    { "Guitar: Hive clean, edge of sting", 0, 2, { 7.0f, 6.0f, 6.5f, 4.0f, 3.0f, 5.0f, 5.0f, 1.8f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, true, true, false, false, 0, 10 },
    { "Guitar: Smooth sustain",           1, 0, { 6.0f, 6.0f, 6.0f, 3.5f, 3.5f, 6.0f, 5.0f, 3.8f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, false, true,  false, false, 0, 10 },
    { "Guitar: Four tubes, singing",      1, 2, { 6.0f, 6.0f, 6.0f, 3.5f, 3.5f, 6.0f, 6.0f, 3.5f, 5.5f, 5.0f, 5.0f, 5.0f }, 7, 3, false, true,  false, false, 0, 10 },
    { "Guitar: Lift off",                 1, 0, { 5.0f, 6.0f, 6.0f, 4.0f, 4.0f, 6.5f, 5.0f, 3.8f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, false, false, false, true,  0, 10 },
    { "Guitar: Low gain, lots of touch",  1, 1, { 5.0f, 5.5f, 5.5f, 4.0f, 2.0f, 4.0f, 6.0f, 5.8f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, true,  false, false, false, 0, 10 },
    { "Guitar: Later Hive, sparkling",    2, 0, { 5.0f, 6.0f, 5.0f, 4.5f, 3.0f, 5.0f, 5.0f, 4.3f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, true,  false, false, false, 0, 10 },
    { "Guitar: Later Hive, thick lead",   3, 0, { 6.0f, 6.0f, 6.0f, 3.5f, 3.5f, 6.5f, 5.0f, 3.3f, 5.0f, 5.5f, 8.0f, 4.0f }, 7, 3, false, false, false, false, 0, 10 },
    { "Guitar: Later Hive, through 50",   3, 1, { 5.5f, 6.0f, 6.0f, 3.5f, 3.0f, 6.0f, 5.0f, 3.9f, 5.5f, 5.0f, 7.0f, 5.0f }, 7, 3, false, false, false, false, 0, 10 },
    { "Guitar: Meadow, wide and clean",   4, 2, { 6.0f, 6.0f, 6.0f, 7.0f, 3.0f, 5.0f, 5.0f, 4.2f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, false, true,  false, false, 0, 10 },
    { "Guitar: Meadow, glass bells",      4, 0, { 6.0f, 6.0f, 5.0f, 7.0f, 3.0f, 5.0f, 5.0f, 4.9f, 5.0f, 5.0f, 5.0f, 5.0f }, 6, 4, true,  false, false, false, 0, 10 },
    { "Guitar: Meadow, pushed hard",      4, 2, { 8.5f, 6.0f, 8.0f, 6.5f, 3.0f, 5.0f, 5.0f, 1.8f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, false, true,  false, false, 2, 8 },
    { "Bass: Meadow, big and even",       4, 2, { 6.0f, 5.0f, 8.0f, 8.0f, 3.0f, 5.0f, 5.0f, 3.3f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 2, false, true,  false, false, 0, 10 },
    { "Bass: Hive, warm growl",           1, 0, { 5.0f, 4.0f, 7.0f, 6.0f, 2.0f, 4.0f, 5.0f, 5.1f, 5.0f, 5.0f, 5.0f, 5.0f }, 7, 3, false, true,  false, false, 0, 10 } };
}

juce::StringArray BumblebeeProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void BumblebeeProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& f = factory[i]; set ("model", (float) f.model); set ("power", (float) f.power); for (int k = 0; k < Dials; ++k) set (dialInfo[k].id, f.dial[k]);
    set ("low", (float) f.low); set ("high", (float) f.high); set ("bright", f.bright); set ("deep", f.deep); set ("jazz", f.jazz); set ("lift", f.lift); set ("kick", (float) f.kick); set ("kickdb", f.kickDb);
}

void BumblebeeProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void BumblebeeProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* BumblebeeProcessor::createEditor() { return new BumblebeeEditor (*this); }
