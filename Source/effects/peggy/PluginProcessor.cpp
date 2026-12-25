#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout PeggyProcessor::createLayout()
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
    pick ("model", "Amp", { "Woodside '61", "Linden '68", "Flip Top '62" }, 1);
    add ("input", "Input", { -24.0f, 24.0f }, 0.0f, dB);
    add ("volume", "Volume", { 0.0f, 10.0f }, 5.0f, dial);
    add ("treble", "Treble", { 0.0f, 10.0f }, 5.0f, dial);
    add ("bass", "Bass", { 0.0f, 10.0f }, 5.0f, dial);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "high", 1 }, "Ultra High", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "low", 1 }, "Ultra Low", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "cut", 1 }, "Designer's Cut", false));
    pick ("kick", "Kick", { "Off", "Boost", "Push" }, 0);
    add ("kickdb", "Kick Amount", { 0.0f, 20.0f }, 10.0f, dB);
    add ("output", "Output", { -24.0f, 12.0f }, 0.0f, dB);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

PeggyProcessor::PeggyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PEGGY", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pInput = p ("input"); pModel = p ("model"); pVolume = p ("volume"); pTreble = p ("treble"); pBass = p ("bass"); pHigh = p ("high"); pLow = p ("low"); pCut = p ("cut");
    pKick = p ("kick"); pKickDb = p ("kickdb"); pOut = p ("output"); pBypass = p ("bypass");
}

bool PeggyProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

peggy::Params PeggyProcessor::params() const
{
    peggy::Params p;
    p.model = juce::roundToInt (pModel->load()); p.input = juce::Decibels::decibelsToGain ((double) pInput->load()); p.kick = juce::roundToInt (pKick->load()); p.kickDb = pKickDb->load(); p.cut = pCut->load() > 0.5f;
    p.knobs.volume = pVolume->load() * 0.1; p.knobs.treble = pTreble->load() * 0.1; p.knobs.bass = pBass->load() * 0.1; p.knobs.high = pHigh->load() > 0.5f; p.knobs.low = pLow->load() > 0.5f;
    return p;
}

void PeggyProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void PeggyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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
struct Factory { const char* name; float model, volume, treble, bass, high, low, kick, kickDb, cut = 0; };
const Factory factory[] {
    { "Curtain up",                        1, 5.0f, 5.0f, 5.0f, 0, 0, 0, 10 },
    { "Guitar: Woodside, after hours",       0, 4.0f, 4.5f, 5.0f, 0, 0, 0, 10 },
    { "Guitar: Woodside, warm rhythm",      0, 6.5f, 5.5f, 5.0f, 0, 0, 0, 10 },
    { "Guitar: Woodside, wide open",      0, 10.0f, 6.0f, 5.0f, 0, 0, 2, 10 },
    { "Guitar: Opening night clean",          1, 2.5f, 6.0f, 5.0f, 1, 0, 0, 10 },
    { "Guitar: Jazz, neck pickup",         1, 2.5f, 3.5f, 5.5f, 0, 0, 0, 10 },
    { "Guitar: Linden breaking up",        1, 6.5f, 6.0f, 4.0f, 0, 0, 0, 10 },
    { "Guitar: Linden, big finish",          1, 8.5f, 5.5f, 3.0f, 1, 0, 2, 12 },
    { "Bass: Flip Top, just plug in",      2, 5.0f, 5.0f, 5.0f, 0, 0, 0, 10 },
    { "Bass: Flip Top, soul session",      2, 5.0f, 3.5f, 5.5f, 0, 0, 0, 10 },
    { "Bass: Flip Top, upright thump",     2, 6.0f, 3.0f, 5.0f, 0, 1, 1, 4 },
    { "Bass: Flip Top, pick and bite",     2, 6.0f, 6.0f, 5.5f, 1, 0, 0, 10 },
    { "Bass: Flip Top, growling",          2, 8.5f, 5.0f, 4.5f, 0, 0, 2, 12 },
    { "Bass: Designer's Cut",             2, 5.0f, 5.0f, 6.0f, 0, 0, 0, 10, 1 },
    { "Bass: Designer's Cut, pushed",     2, 8.0f, 5.5f, 6.0f, 0, 0, 2, 8, 1 },
    { "Guitar: Designer's Cut, jazz box", 2, 5.0f, 5.5f, 4.0f, 1, 0, 0, 10, 1 },
    { "Bass: Linden, round and big",       1, 3.0f, 4.0f, 6.0f, 0, 0, 0, 10 } };
}

juce::StringArray PeggyProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void PeggyProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& f = factory[i]; set ("model", f.model); set ("cut", f.cut); set ("volume", f.volume); set ("treble", f.treble); set ("bass", f.bass); set ("high", f.high); set ("low", f.low); set ("kick", f.kick); set ("kickdb", f.kickDb);
}

void PeggyProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void PeggyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* PeggyProcessor::createEditor() { return new PeggyEditor (*this); }
