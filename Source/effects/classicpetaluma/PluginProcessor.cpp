#include "PluginProcessor.h"
#include "PluginEditor.h"

static const char* const bandIds[] = { "eq80", "eq240", "eq750", "eq2200", "eq6600" };
static const char* const bandNames[] = { "EQ 80 Hz", "EQ 240 Hz", "EQ 750 Hz", "EQ 2200 Hz", "EQ 6600 Hz" };

juce::AudioProcessorValueTreeState::ParameterLayout PetalumaProcessor::createLayout()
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
    pick ("model", "Voice", { "Depot Clean", "Depot Crunch", "Depot Blues", "Depot Burn", "River Rhythm 1", "River Rhythm 2", "River Lead" }, 1);
    pick ("power", "Power", { "Preamp", "5 W", "50 W" }, 0);
    add ("input", "Input", { -24.0f, 24.0f }, 0.0f, dB);
    for (auto [id, name] : { std::pair<const char*, const char*> { "gain", "Gain" }, { "treble", "Treble" }, { "mid", "Middle" }, { "bass", "Bass" }, { "master", "Master" }, { "drive", "Lead Drive" }, { "contour", "Contour" } }) add (id, name, { 0.0f, 10.0f }, 5.0f, dial);
    for (int i = 0; i < 5; ++i) add (bandIds[i], bandNames[i], { -10.0f, 10.0f }, 0.0f, [] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1); });
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "eq", 1 }, "Equalizer", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "fat", 1 }, "Fat", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bright", 1 }, "Bright", false));
    pick ("kick", "Kick", { "Off", "Boost", "Push" }, 0);
    add ("kickdb", "Kick Amount", { 0.0f, 20.0f }, 10.0f, dB);
    add ("output", "Output", { -24.0f, 12.0f }, 0.0f, dB);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

PetalumaProcessor::PetalumaProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PETALUMA", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pInput = p ("input"); pModel = p ("model"); pPower = p ("power"); pGain = p ("gain"); pTreble = p ("treble"); pMid = p ("mid"); pBass = p ("bass"); pMaster = p ("master"); pDrive = p ("drive"); pContour = p ("contour");
    for (int i = 0; i < 5; ++i) pBand[i] = p (bandIds[i]);
    pEq = p ("eq"); pFat = p ("fat"); pBright = p ("bright");
    pKick = p ("kick"); pKickDb = p ("kickdb"); pOut = p ("output"); pBypass = p ("bypass");
}

bool PetalumaProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

petaluma::Params PetalumaProcessor::params() const
{
    petaluma::Params p;
    p.model = juce::roundToInt (pModel->load()); p.input = juce::Decibels::decibelsToGain ((double) pInput->load()); p.kick = juce::roundToInt (pKick->load()); p.kickDb = pKickDb->load();
    p.power = juce::roundToInt (pPower->load()); auto& k = p.knobs; k.gain = pGain->load() * 0.1; k.treble = pTreble->load() * 0.1; k.mid = pMid->load() * 0.1; k.bass = pBass->load() * 0.1; k.master = pMaster->load() * 0.1; k.drive = pDrive->load() * 0.1; k.contour = pContour->load() * 0.1;
    for (size_t i = 0; i < 5; ++i) k.band[i] = 0.5 + 0.05 * pBand[i]->load();
    k.eq = pEq->load() > 0.5f; k.fat = pFat->load() > 0.5f; k.bright = pBright->load() > 0.5f;
    return p;
}

void PetalumaProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void PetalumaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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
struct Factory { const char* name; float model, power, gain, treble, mid, bass, master, drive, contour, band[5]; float eq, fat, bright, kick, kickDb; };
const Factory factory[] {
    { "First pick",                      1, 0, 5.0f, 5.5f, 5.0f, 4.5f, 5.0f, 5.0f, 5.0f, { 0, 0, 0, 0, 0 },     0, 0, 0, 0, 10 },
    { "Guitar: Depot, clean morning",    0, 2, 4.5f, 6.0f, 5.0f, 4.5f, 5.0f, 5.0f, 4.0f, { 0, 0, 0, 0, 0 },     0, 0, 0, 0, 10 },
    { "Guitar: Five watts after hours",  2, 1, 6.0f, 5.5f, 6.0f, 4.5f, 6.0f, 5.0f, 5.0f, { 0, 0, 0, 0, 0 },     0, 0, 0, 0, 10 },
    { "Guitar: Five watts, wide open",   1, 1, 7.0f, 5.5f, 6.0f, 3.5f, 8.0f, 5.0f, 5.0f, { 0, 0, 0, 0, 0 },     0, 0, 0, 0, 10 },
    { "Guitar: Fifty watt crunch",       1, 2, 6.5f, 6.0f, 5.0f, 4.0f, 5.5f, 5.0f, 3.5f, { 0, 0, 0, 0, 0 },     1, 0, 0, 0, 10 },
    { "Guitar: Blues with a lift",       2, 0, 6.5f, 5.5f, 6.0f, 4.0f, 5.0f, 5.0f, 5.0f, { 0, 0, 0, 0, 0 },     0, 0, 0, 1, 5 },
    { "Guitar: Burn, contoured",         3, 0, 6.0f, 6.0f, 5.0f, 4.0f, 4.5f, 5.0f, 6.5f, { 0, 0, 0, 0, 0 },     1, 0, 0, 0, 10 },
    { "Guitar: River clean, sparkling",  4, 0, 5.0f, 6.5f, 4.0f, 3.5f, 5.0f, 5.0f, 5.0f, { 2, 0, -2, 1, 2 },    1, 0, 1, 0, 10 },
    { "Guitar: River rhythm, on edge",   5, 0, 5.5f, 6.5f, 5.0f, 3.0f, 5.0f, 5.0f, 5.0f, { 0, 0, 0, 0, 0 },     0, 1, 0, 0, 10 },
    { "Guitar: Tight and scooped",       5, 0, 7.5f, 7.0f, 5.0f, 2.0f, 5.0f, 5.0f, 5.0f, { 5, 1, -5, 1, 4 },    1, 1, 0, 0, 10 },
    { "Guitar: Singing lead",            6, 0, 7.5f, 7.0f, 5.0f, 1.5f, 5.0f, 7.0f, 5.0f, { 2, 1, 1, 0, 0 },     1, 0, 0, 0, 10 },
    { "Guitar: Lead, five bands in a V", 6, 0, 7.5f, 7.5f, 4.0f, 1.0f, 5.0f, 7.0f, 5.0f, { 6, 1, -4, 2, 4 },    1, 0, 1, 0, 10 },
    { "Bass: Depot, clean and round",    0, 2, 4.0f, 5.0f, 6.0f, 6.0f, 5.0f, 5.0f, 3.0f, { 0, 0, 0, 0, 0 },     0, 0, 0, 0, 10 },
    { "Bass: River, a little growl",     4, 0, 7.0f, 5.0f, 7.0f, 5.0f, 5.0f, 5.0f, 5.0f, { 3, 2, 0, 1, -2 },    1, 1, 0, 0, 10 } };
}

juce::StringArray PetalumaProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void PetalumaProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    const auto& f = factory[i]; set ("model", f.model); set ("power", f.power); set ("gain", f.gain); set ("treble", f.treble); set ("mid", f.mid); set ("bass", f.bass); set ("master", f.master); set ("drive", f.drive); set ("contour", f.contour);
    for (int k = 0; k < 5; ++k) set (bandIds[k], f.band[k]);
    set ("eq", f.eq); set ("fat", f.fat); set ("bright", f.bright); set ("kick", f.kick); set ("kickdb", f.kickDb);
}

void PetalumaProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void PetalumaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* PetalumaProcessor::createEditor() { return new PetalumaEditor (*this); }
