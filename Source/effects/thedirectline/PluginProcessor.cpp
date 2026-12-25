#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;

juce::AudioProcessorValueTreeState::ParameterLayout DirectLineProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<APB> (juce::ParameterID { "active", 1 }, "On", true));
    layout.add (std::make_unique<APC> (juce::ParameterID { "voice", 1 }, "Voice", juce::StringArray { "Tube", "Clean" }, dl::tube));
    layout.add (std::make_unique<APF> (juce::ParameterID { "gain", 1 }, "Gain", juce::NormalisableRange<float> (0.0f, 28.0f, 0.1f), 8.0f));
    layout.add (std::make_unique<APB> (juce::ParameterID { "pad", 1 }, "Pad", false));
    layout.add (std::make_unique<APB> (juce::ParameterID { "flip", 1 }, "Flip Polarity", false));
    layout.add (std::make_unique<APB> (juce::ParameterID { "match", 1 }, "Match Loudness", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));
    return layout;
}

DirectLineProcessor::DirectLineProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool DirectLineProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    // mono -> mono, stereo -> stereo, or mono -> stereo (one input feeds both channels)
    return in == out || (in == mono && out == stereo);
}

dl::Params DirectLineProcessor::readParams() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    dl::Params p;
    p.active   = get ("active") > 0.5;
    p.voice    = (int) get ("voice");
    p.gainDb   = get ("gain");
    p.pad      = get ("pad") > 0.5;
    p.flip     = get ("flip") > 0.5;
    p.match    = get ("match") > 0.5;
    p.outputDb = get ("output");
    return p;
}

void DirectLineProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate;
    engine = {};
    engine.prepare (sampleRate, readParams());
    setLatencySamples (engine.getLatency());
    average = held = 0.0; quiet = 0;
}

void DirectLineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)         { process (buffer, true); }
void DirectLineProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process (buffer, false); }

void DirectLineProcessor::process (juce::AudioBuffer<float>& buffer, bool active)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2), n = buffer.getNumSamples();
    if (numCh == 0 || n == 0) return;

    // mono in, stereo out: feed the same signal to both channels
    if (getTotalNumInputChannels() == 1 && numCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    quiet = buffer.getMagnitude (0, n) > 0.0005f ? 0 : juce::jmin (quiet + n, (int) rate * 4);

    auto p = readParams();
    p.active = p.active && active;
    float* data[2] = { buffer.getWritePointer (0), buffer.getWritePointer (numCh - 1) };
    engine.process (data, numCh, n, p);

    // the needle takes 0.3 s to follow, like the real thing; the louder channel moves it
    double loud = 0.0;
    for (int c = 0; c < numCh; ++c) loud = juce::jmax (loud, (double) buffer.getRMSLevel (c, 0, n));
    const double seconds = n / rate;
    average += (loud * loud - average) * (1.0 - std::exp (-seconds / 0.13));
    held = juce::jmax (engine.lastPush(), held * std::exp (-seconds / 1.5));
    vu.store ((float) std::sqrt (juce::jmax (0.0, average) * 2.0));
    push.store ((float) held);
    calling.store (quiet < (int) (rate * 1.5));
}

namespace
{
    struct Preset { const char* name; int voice; float gain; bool pad; };
    const Preset presetTable[] = {
        { "Clean Capture",         dl::clean,  0.0f, false },
        { "Clean, Loud Source",    dl::clean,  0.0f, true  },
        { "Tube, Barely There",    dl::tube,   2.0f, false },
        { "Tube Guitar",           dl::tube,   8.0f, false },
        { "Tube Bass, Round",      dl::tube,  12.0f, false },
        { "Tube Bass, Thick",      dl::tube,  18.0f, false },
        { "Tube Synth or Keys",    dl::tube,  10.0f, true  },
        { "Tube Pushed Hard",      dl::tube,  26.0f, false },
    };
}

int DirectLineProcessor::getNumPresets() const { return (int) std::size (presetTable); }
juce::String DirectLineProcessor::getPresetName (int i) const { return juce::isPositiveAndBelow (i, getNumPresets()) ? juce::String (presetTable[i].name) : juce::String(); }

void DirectLineProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets())) return;
    const auto& t = presetTable[index];
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    set ("voice", (float) t.voice); set ("gain", t.gain); set ("pad", t.pad ? 1.0f : 0.0f); set ("match", 1.0f); set ("output", 0.0f);
}

juce::AudioProcessorEditor* DirectLineProcessor::createEditor() { return new DirectLineEditor (*this); }

void DirectLineProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void DirectLineProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

