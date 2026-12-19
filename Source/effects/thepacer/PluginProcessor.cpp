#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    float raw (const juce::AudioProcessorValueTreeState& a, const char* id) { return a.getRawParameterValue (id)->load(); }

    std::unique_ptr<juce::AudioParameterFloat> pct (const char* id, const char* name, float lo, float hi, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 1.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String ((int) v) + " %"; }));
    }
}

const juce::StringArray& ThePacerProcessor::machineNames()
{
    static const juce::StringArray n { "Rotation Table '58", "Space Desk '51", "Quad Joystick '67", "Pedal Pan '76", "Opto Pan", "VCA Pan '72", "Trigger Pan '81" };
    return n;
}

juce::AudioProcessorValueTreeState::ParameterLayout ThePacerProcessor::createLayout()
{
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;
    using APF = juce::AudioParameterFloat;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APC> (juce::ParameterID { "machine", 1 }, "Machine", machineNames(), (int) pacer::vca));

    juce::NormalisableRange<float> speed (0.02f, 20.0f, 0.001f);
    speed.setSkewForCentre (1.0f);
    l.add (std::make_unique<APF> (juce::ParameterID { "speed", 1 }, "Speed", speed, 1.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
            { return v < 1.0f ? juce::String (1.0f / v, 1) + " s" : juce::String (v, 2) + " Hz"; })));
    l.add (std::make_unique<APB> (juce::ParameterID { "sync", 1 }, "Sync", false));
    juce::StringArray divs; for (auto* d : pacer::kDivisionNames) divs.add (d);
    l.add (std::make_unique<APC> (juce::ParameterID { "division", 1 }, "Division", divs, 4));
    l.add (pct ("depth", "Depth", 0.f, 100.f, 100.f));
    l.add (std::make_unique<APC> (juce::ParameterID { "shape", 1 }, "Shape",
        juce::StringArray { "Sine", "Triangle", "Square", "Saw up", "Saw down", "Sample & hold", "Smooth random" }, 0));
    l.add (pct ("color", "Color", 0.f, 100.f, 50.f));
    l.add (pct ("character", "Character", 0.f, 100.f, 50.f));
    l.add (pct ("symmetry", "Symmetry", -100.f, 100.f, 0.f));
    l.add (pct ("offset", "Offset", -100.f, 100.f, 0.f));
    l.add (pct ("dance", "Dance", 0.f, 100.f, 0.f));
    l.add (std::make_unique<APB> (juce::ParameterID { "retrigger", 1 }, "Retrigger", false));
    l.add (std::make_unique<APB> (juce::ParameterID { "reverse", 1 }, "Reverse", false));
    l.add (std::make_unique<APF> (juce::ParameterID { "threshold", 1 }, "Threshold", juce::NormalisableRange<float> (-60.f, 0.f, 0.5f), -30.f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "counter", 1 }, "Counter", 1, 8, 1));
    l.add (std::make_unique<APB> (juce::ParameterID { "clamp", 1 }, "Clamp", true));
    l.add (std::make_unique<APC> (juce::ParameterID { "panlaw", 1 }, "Pan Law", juce::StringArray { "-3 dB", "-4.5 dB", "-6 dB" }, 0));
    l.add (std::make_unique<APC> (juce::ParameterID { "input", 1 }, "Input", juce::StringArray { "Mono sum", "Stereo balance", "Stereo rotate" }, 0));
    l.add (pct ("mix", "Mix", 0.f, 100.f, 100.f));
    l.add (std::make_unique<APF> (juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-12.f, 12.f, 0.1f), 0.f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    l.add (std::make_unique<APB> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

ThePacerProcessor::ThePacerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool ThePacerProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;          // a panner needs two outputs
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

pacer::Settings ThePacerProcessor::readSettings() const
{
    pacer::Settings s;
    s.machine = (int) raw (apvts, "machine");
    s.speedHz = raw (apvts, "speed");
    s.sync = raw (apvts, "sync") > 0.5f;
    s.division = (int) raw (apvts, "division");
    s.depth = raw (apvts, "depth") * 0.01;
    s.shape = (int) raw (apvts, "shape");
    s.color = raw (apvts, "color") * 0.01;
    s.character = raw (apvts, "character") * 0.01;
    s.symmetry = raw (apvts, "symmetry") * 0.01;
    s.offset = raw (apvts, "offset") * 0.01;
    s.dance = raw (apvts, "dance") * 0.01;
    s.retrigger = raw (apvts, "retrigger") > 0.5f;
    s.reverse = raw (apvts, "reverse") > 0.5f;
    s.thresholdDb = raw (apvts, "threshold");
    s.counter = (int) raw (apvts, "counter");
    s.clamp = raw (apvts, "clamp") > 0.5f;
    s.panLaw = (int) raw (apvts, "panlaw");
    s.input = (int) raw (apvts, "input");
    s.mix = raw (apvts, "mix") * 0.01;
    s.outputDb = raw (apvts, "output");
    return s;
}

void ThePacerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    pacerDsp.prepare (sampleRate);
    pacerDsp.setSettings (readSettings());
    dryL.assign ((size_t) juce::jmax (64, samplesPerBlock), 0.0f);
    dryR.assign (dryL.size(), 0.0f);
    bypassSm.reset (sampleRate, 0.02);
    bypassSm.setCurrentAndTargetValue (raw (apvts, "bypass") > 0.5f ? 1.0f : 0.0f);
}

void ThePacerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    pacerDsp.setSettings (readSettings());
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            pacerDsp.setTempo (pos->getBpm().orFallback (120.0), pos->getPpqPosition().orFallback (0.0), pos->getIsPlaying());

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    if ((int) dryL.size() < n) { dryL.resize ((size_t) n); dryR.resize ((size_t) n); }   // a host sending more than it announced
    std::copy (L, L + n, dryL.begin());
    std::copy (R, R + n, dryR.begin());

    bypassSm.setTargetValue (raw (apvts, "bypass") > 0.5f ? 1.0f : 0.0f);
    const bool bypassed = ! bypassSm.isSmoothing() && bypassSm.getTargetValue() > 0.5f;
    if (! bypassed) pacerDsp.process (L, R, n);
    float pk = level.load();
    for (int i = 0; i < n; ++i)
    {
        const float b = bypassSm.getNextValue();
        if (b > 0.0f) { L[i] = b * dryL[(size_t) i] + (1.0f - b) * L[i]; R[i] = b * dryR[(size_t) i] + (1.0f - b) * R[i]; }
        pk = juce::jmax (pk, std::abs (dryL[(size_t) i]), std::abs (dryR[(size_t) i]));
    }
    level.store (pk);
}

//==============================================================================
namespace
{
    struct Preset { const char* name; std::vector<std::pair<const char*, float>> v; };
    const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> t {
            { "Default (VCA sine, 1 Hz)",   {} },
            { "Turning Table",              { { "machine", 0 }, { "speed", 0.6f }, { "color", 45 }, { "character", 60 } } },
            { "Table at Full Spin",         { { "machine", 0 }, { "speed", 7.0f }, { "color", 60 }, { "character", 100 } } },
            { "Hand in the Air",            { { "machine", 1 }, { "speed", 0.7f }, { "color", 40 }, { "character", 45 } } },
            { "Restless Conductor",         { { "machine", 1 }, { "speed", 2.5f }, { "color", 70 }, { "character", 15 }, { "dance", 50 } } },
            { "Quad Circle",                { { "machine", 2 }, { "speed", 0.25f }, { "shape", 0 }, { "color", 60 } } },
            { "Figure 8 Behind You",        { { "machine", 2 }, { "speed", 0.18f }, { "shape", 1 }, { "color", 90 } } },
            { "Flying Pedal",               { { "machine", 3 }, { "speed", 3.0f }, { "color", 50 }, { "character", 70 } } },
            { "Pedal Pan, Dry",             { { "machine", 3 }, { "speed", 1.2f }, { "character", 0 } } },
            { "Lazy Bulb",                  { { "machine", 4 }, { "speed", 1.5f }, { "shape", 2 }, { "color", 90 }, { "character", 60 } } },
            { "LED Shimmer",                { { "machine", 4 }, { "speed", 6.0f }, { "shape", 1 }, { "color", 5 }, { "character", 20 } } },
            { "Synced 1/8 Square",          { { "machine", 5 }, { "sync", 1 }, { "division", 5 }, { "shape", 2 }, { "color", 15 } } },
            { "Random Steps",               { { "machine", 5 }, { "speed", 4.0f }, { "shape", 5 }, { "color", 10 }, { "depth", 80 } } },
            { "Drifting Clouds",            { { "machine", 5 }, { "speed", 0.08f }, { "shape", 6 }, { "color", 30 }, { "input", 2 } } },
            { "Lopsided Swing",             { { "machine", 5 }, { "sync", 1 }, { "division", 4 }, { "shape", 1 }, { "symmetry", 65 } } },
            { "Every Hit Flips",            { { "machine", 6 }, { "counter", 1 }, { "character", 2 }, { "threshold", -24 } } },
            { "Four Hits Then Glide",       { { "machine", 6 }, { "counter", 4 }, { "character", 30 }, { "threshold", -24 }, { "symmetry", -40 } } },
            { "Played Panner",              { { "machine", 6 }, { "clamp", 0 }, { "speed", 0.6f }, { "color", 80 }, { "character", 20 } } },
            { "Dance Floor",                { { "machine", 5 }, { "speed", 0.5f }, { "dance", 100 }, { "retrigger", 1 }, { "threshold", -20 }, { "shape", 1 } } },
        };
        return t;
    }
}

int ThePacerProcessor::getNumPresets() const { return (int) presets().size(); }
juce::String ThePacerProcessor::getPresetName (int i) const { return juce::isPositiveAndBelow (i, getNumPresets()) ? presets()[(size_t) i].name : ""; }

void ThePacerProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets())) return;
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (p->paramID != "bypass") p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].v)
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

juce::AudioProcessorEditor* ThePacerProcessor::createEditor() { return new ThePacerEditor (*this); }

void ThePacerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void ThePacerProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

