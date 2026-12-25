#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout ImpyProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float, int)> text)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes()
            .withStringFromValueFunction (std::move (text)).withValueFromStringFunction ([] (const String& s) { return s.trim().getFloatValue(); })));
    };
    add ("boost", "Boost", { 0.0f, 100.0f }, 60.0f, [] (float v, int) { return String (roundToInt (v)) + " %"; });
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "wire", 1 }, "Hardwired", StringArray { "5K knob", "Hardwired" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "pickup", 1 }, "Pickup Loading", StringArray { "Off", "Single coil", "Humbucker" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "match", 1 }, "Match Loudness", StringArray { "Off", "On" }, 0));
    // -13 dB: the jump from bypass at the starting knob is about 10 dB, and even a stage run out of voltage stays near full scale
    add ("output", "Output", { -36.0f, 12.0f }, -13.0f, [] (float v, int) { return String (v, 1) + " dB"; });
    // ahead of the circuit: turned down, the transistor clips less and comes out quieter. Songs from before 0.1.3 open with it at 0
    add ("input", "Input", { -24.0f, 12.0f }, 0.0f, [] (float v, int) { return String (v, 1) + " dB"; });
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

ImpyProcessor::ImpyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "IMPY", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pBoost = p ("boost"); pWire = p ("wire"); pPickup = p ("pickup"); pMatch = p ("match"); pIn = p ("input"); pOut = p ("output"); pBypass = p ("bypass");
}

bool ImpyProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && o == mono) || (in == mono && o == stereo) || (in == stereo && o == stereo);
}

striker::Params ImpyProcessor::params() const
{
    striker::Params p;
    p.boost = pBoost->load() * 0.01; p.hardwired = pWire->load() > 0.5f; p.pickup = juce::roundToInt (pPickup->load()); p.match = pMatch->load() > 0.5f;
    return p;
}

void ImpyProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate, params()); dry.setSize (2, juce::jmax (1, block));
    wet.reset (rate, 0.01); wet.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f);
    drive.reset (rate, 0.02); drive.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pIn->load()));
    out.reset (rate, 0.02); out.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

void ImpyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), chans = juce::jmin (2, ins, buffer.getNumChannels());
    if (total == 0 || chans == 0) return;
    wet.setTargetValue (pBypass->load() > 0.5f ? 0.0f : 1.0f); drive.setTargetValue (juce::Decibels::decibelsToGain (pIn->load())); out.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const auto p = params(); float top = 0.0f;
    for (int at = 0; at < total; at += dry.getNumSamples())            // a host may send more than it promised
    {
        const int n = juce::jmin (dry.getNumSamples(), total - at);
        float* x[2] = { buffer.getWritePointer (0, at), buffer.getWritePointer (chans > 1 ? 1 : 0, at) };
        for (int c = 0; c < chans; ++c) dry.copyFrom (c, 0, x[c], n);
        for (int i = 0; i < n; ++i) { const float g = drive.getNextValue(); for (int c = 0; c < chans; ++c) x[c][i] *= g; }
        engine.process (x, chans, n, p); top = juce::jmax (top, (float) engine.lastSwing());
        for (int i = 0; i < n; ++i)
        {
            const float w = wet.getNextValue(), g = out.getNextValue();
            for (int c = 0; c < chans; ++c) x[c][i] = w >= 1.0f ? x[c][i] * g : w <= 0.0f ? dry.getSample (c, i) : dry.getSample (c, i) * (1.0f - w) + x[c][i] * g * w;
        }
    }
    if (chans == 1 && getMainBusNumOutputChannels() > 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, total);
    if (pBypass->load() > 0.5f) top = 0.0f;
    if (top > swing.load()) swing.store (top);
}

namespace
{
struct Factory { const char* name; float boost, wire, pickup; };
const Factory factory[] { { "Clean and Loud", 60, 0, 0 }, { "Just the Transistor", 0, 0, 0 }, { "Sweeten", 22, 0, 0 }, { "Lean on It", 75, 0, 0 },
    { "Ring the Bell", 90, 0, 0 }, { "Straight to Ground", 100, 1, 0 }, { "Hardwire, Single Coil", 100, 1, 1 }, { "Hardwire, Humbucker", 100, 1, 2 } };
}

juce::StringArray ImpyProcessor::factoryNames() { juce::StringArray n; for (auto& f : factory) n.add (f.name); return n; }

void ImpyProcessor::applyFactory (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) std::size (factory))) return;
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
    set ("boost", factory[i].boost); set ("wire", factory[i].wire); set ("pickup", factory[i].pickup);
}

void ImpyProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void ImpyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* ImpyProcessor::createEditor() { return new ImpyEditor (*this); }
