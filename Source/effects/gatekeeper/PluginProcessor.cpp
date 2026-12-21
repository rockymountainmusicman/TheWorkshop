#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;

namespace
{
    std::unique_ptr<APF> fl (const char* id, const char* name, juce::NormalisableRange<float> range, float def, int decimals)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    }
    juce::StringArray modeNames() { juce::StringArray a; for (int i = 0; i < gk::kNumModes; ++i) a.add (gk::modeName (i)); return a; }
}

juce::AudioProcessorValueTreeState::ParameterLayout GateKeeperProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Mode", modeNames(), 0));
    l.add (fl ("threshold",  "Threshold",  { -80.f, 0.f, 0.1f }, -40.f, 1));
    l.add (fl ("hysteresis", "Hysteresis", { 0.f, 20.f, 0.1f }, 4.f, 1));
    l.add (std::make_unique<APF> (juce::ParameterID { "range", 1 }, "Range", juce::NormalisableRange<float> { 0.f, 100.f, 0.1f }, 100.f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return v >= 99.95f ? juce::String ("-inf") : juce::String (-v, 1); })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.containsIgnoreCase ("inf") ? 100.0f : std::abs (t.getFloatValue()); })));
    l.add (fl ("ratio",      "Ratio",      { 1.f, 20.f, 0.01f, 0.4f }, 4.f, 2));
    l.add (fl ("knee",       "Knee",       { 0.f, 24.f, 0.1f }, 0.f, 1));
    l.add (fl ("attack",     "Attack",     { 0.01f, 250.f, 0.01f, 0.3f }, 1.f, 2));
    l.add (fl ("hold",       "Hold",       { 0.f, 500.f, 0.1f, 0.4f }, 20.f, 0));
    l.add (fl ("release",    "Release",    { 5.f, 4000.f, 0.1f, 0.3f }, 120.f, 0));
    l.add (fl ("lookahead",  "Lookahead",  { 0.f, (float) gk::kMaxLookaheadMs, 0.01f }, 0.f, 2));
    l.add (fl ("scgain",     "Sidechain Gain", { -24.f, 24.f, 0.1f }, 0.f, 1));
    l.add (fl ("schpf",      "Sidechain HPF",  { 20.f, 2000.f, 1.f, 0.3f }, 20.f, 0));
    l.add (fl ("sclpf",      "Sidechain LPF",  { 200.f, 20000.f, 1.f, 0.3f }, 20000.f, 0));
    l.add (fl ("link",       "Stereo Link",    { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("mix",        "Mix",            { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("output",     "Output",         { -24.f, 24.f, 0.1f }, 0.f, 1));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "key", 1 }, "Key", juce::StringArray { "Internal", "External" }, 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "listen", 1 }, "Sidechain Listen", false));
    return l;
}

GateKeeperProcessor::GateKeeperProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool GateKeeperProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (! ((out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && in == out)) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! (sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo())) return false;
    }
    return true;
}

gk::Params GateKeeperProcessor::readParams() const
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    gk::Params p;
    p.mode = (int) v ("mode");
    p.thresholdDb = v ("threshold");
    p.hysteresisDb = v ("hysteresis");
    p.rangeDb = v ("range");
    p.ratio = v ("ratio");
    p.kneeDb = v ("knee");
    p.attackMs = v ("attack");
    p.holdMs = v ("hold");
    p.releaseMs = v ("release");
    p.lookaheadMs = v ("lookahead");
    p.scGainDb = v ("scgain");
    p.scHpfHz = v ("schpf");
    p.scLpfHz = v ("sclpf");
    p.link = v ("link") / 100.0;
    p.mix = v ("mix") / 100.0;
    p.outputDb = v ("output");
    p.listen = v ("listen") > 0.5;
    return p;
}

void GateKeeperProcessor::prepareToPlay (double sampleRate, int)
{
    gate.update (readParams());
    gate.prepare (sampleRate);
    setLatencySamples (gate.latencySamples());
    frameLen = juce::jmax (1, (int) std::lround (sampleRate * 0.010));
    frameCount = 0; fIn = fOut = fGr = 0; fKey = -140.0;
}

void GateKeeperProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto main = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), nch = main.getNumChannels();
    if (n == 0 || nch == 0) return;

    gate.update (readParams());
    if (gate.latencySamples() != getLatencySamples()) setLatencySamples (gate.latencySamples());

    // the external key, when the host has the sidechain input switched on and Key is set to External
    const float* kl = nullptr; const float* kr = nullptr;
    const bool wantExternal = apvts.getRawParameterValue ("key")->load() > 0.5f;
    if (wantExternal && getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            auto sc = getBusBuffer (buffer, true, 1);
            if (sc.getNumChannels() > 0)
            {
                kl = sc.getReadPointer (0);
                kr = sc.getReadPointer (sc.getNumChannels() > 1 ? 1 : 0);
            }
        }
    externalKeyActive.store (kl != nullptr);

    auto* l = main.getWritePointer (0);
    auto* r = main.getWritePointer (nch > 1 ? 1 : 0);
    for (int i = 0; i < n; ++i)
    {
        float a = l[i], b = nch > 1 ? r[i] : l[i];
        fIn = juce::jmax (fIn, std::abs (a), std::abs (b));
        gate.process (a, b, kl != nullptr ? kl[i] : a, kr != nullptr ? kr[i] : b);
        l[i] = a;
        if (nch > 1) r[i] = b;
        fOut = juce::jmax (fOut, std::abs (a), std::abs (b));
        fGr = juce::jmax (fGr, (float) gate.lastReductionDb());
        fKey = juce::jmax (fKey, gate.lastKeyLevelDb());
        if (++frameCount >= frameLen)
        {
            const int w = framesWritten.load (std::memory_order_relaxed);
            auto& f = frames[(size_t) (w % kFrames)];
            f.inDb.store ((float) gk::gainToDb (fIn), std::memory_order_relaxed);
            f.outDb.store ((float) gk::gainToDb (fOut), std::memory_order_relaxed);
            f.keyDb.store ((float) fKey, std::memory_order_relaxed);
            f.grDb.store (fGr, std::memory_order_relaxed);
            framesWritten.store (w + 1, std::memory_order_release);
            frameCount = 0; fIn = fOut = fGr = 0; fKey = -140.0;
        }
    }
    gateOpen.store (gate.isOpen());

    // a mono-in / stereo-out host layout never reaches here (in == out), but clear any extra outputs to be safe
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        // mode: 0 Classic, 1 Smooth, 2 Expander, 3 Ducker.  key: 1 = External sidechain.
        static const std::vector<Preset> t {
            { "Default",                {} },
            { "Kick Tight",             { { "threshold", -30.f }, { "attack", 0.05f }, { "hold", 10.f }, { "release", 60.f }, { "lookahead", 2.f }, { "sclpf", 250.f } } },
            { "Snare Gate",             { { "threshold", -28.f }, { "attack", 0.1f }, { "hold", 30.f }, { "release", 90.f }, { "lookahead", 1.5f }, { "schpf", 150.f }, { "sclpf", 8000.f } } },
            { "Toms Natural",           { { "mode", 1.f }, { "threshold", -35.f }, { "range", 30.f }, { "attack", 0.5f }, { "hold", 80.f }, { "release", 400.f }, { "lookahead", 2.f }, { "schpf", 60.f }, { "sclpf", 3000.f } } },
            { "Vocal Cleanup",          { { "mode", 1.f }, { "threshold", -45.f }, { "hysteresis", 6.f }, { "range", 20.f }, { "attack", 2.f }, { "hold", 40.f }, { "release", 200.f }, { "schpf", 100.f } } },
            { "High-Gain Guitar Noise", { { "mode", 1.f }, { "threshold", -55.f }, { "hysteresis", 8.f }, { "range", 40.f }, { "attack", 1.f }, { "hold", 50.f }, { "release", 150.f }, { "schpf", 80.f } } },
            { "Overheads Expand",       { { "mode", 2.f }, { "threshold", -45.f }, { "ratio", 2.f }, { "knee", 6.f }, { "range", 15.f }, { "attack", 5.f }, { "release", 250.f } } },
            { "Bass Expander",          { { "mode", 2.f }, { "threshold", -40.f }, { "ratio", 3.f }, { "knee", 4.f }, { "range", 24.f }, { "attack", 3.f }, { "hold", 30.f }, { "release", 180.f } } },
            { "Gated Reverb",           { { "threshold", -24.f }, { "hysteresis", 2.f }, { "attack", 0.1f }, { "hold", 250.f }, { "release", 30.f } } },
            { "Voice-Over Duck (key)",  { { "mode", 3.f }, { "key", 1.f }, { "threshold", -35.f }, { "range", 9.f }, { "attack", 10.f }, { "hold", 150.f }, { "release", 400.f } } },
            { "Sidechain Pump (key)",   { { "mode", 3.f }, { "key", 1.f }, { "threshold", -30.f }, { "range", 18.f }, { "attack", 1.f }, { "hold", 0.f }, { "release", 150.f }, { "sclpf", 150.f } } },
            { "Kick Trigger (key)",     { { "key", 1.f }, { "threshold", -30.f }, { "attack", 0.05f }, { "hold", 40.f }, { "release", 80.f }, { "sclpf", 200.f } } },
        };
        return t;
    }
}

int GateKeeperProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String GateKeeperProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void GateKeeperProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (p->paramID != "output") p->setValueNotifyingHost (p->getDefaultValue());
    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* GateKeeperProcessor::createEditor() { return new GateKeeperEditor (*this); }

void GateKeeperProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void GateKeeperProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

