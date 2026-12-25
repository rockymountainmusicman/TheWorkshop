#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;

juce::AudioProcessorValueTreeState::ParameterLayout BricklayerProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    juce::NormalisableRange<float> release (10.0f, 1000.0f, 1.0f);
    release.setSkewForCentre (120.0f);

    layout.add (std::make_unique<APB> (juce::ParameterID { "active", 1 }, "On", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { "input", 1 }, "Input", juce::NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "ceiling", 1 }, "Ceiling", juce::NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -1.0f));
    layout.add (std::make_unique<APF> (juce::ParameterID { "release", 1 }, "Release", release, 120.0f));
    layout.add (std::make_unique<APC> (juce::ParameterID { "character", 1 }, "Character", juce::StringArray { "Clean", "Punch", "Thick" }, wall::clean));
    layout.add (std::make_unique<APB> (juce::ParameterID { "truepeak", 1 }, "True Peak", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { "link", 1 }, "Stereo Link", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { "autorelease", 1 }, "Auto Release", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { "match", 1 }, "Match Loudness", false));
    layout.add (std::make_unique<APB> (juce::ParameterID { "rest", 1 }, "Hear the Rest", false,
                                       juce::AudioParameterBoolAttributes().withAutomatable (false)));
    return layout;
}

BricklayerProcessor::BricklayerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto& v : historyIn)  v.store (-100.0f);
    for (auto& v : historyCut) v.store (0.0f);
}

bool BricklayerProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    // mono -> mono, stereo -> stereo, or mono -> stereo (one input feeds both channels)
    return in == out || (in == mono && out == stereo);
}

wall::Params BricklayerProcessor::readParams() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    wall::Params p;
    p.active      = get ("active") > 0.5;
    p.inputDb     = get ("input");
    p.ceilingDb   = get ("ceiling");
    p.releaseMs   = get ("release");
    p.character   = (int) get ("character");
    p.truePeak    = get ("truepeak") > 0.5;
    p.link        = get ("link") > 0.5;
    p.autoRelease = get ("autorelease") > 0.5;
    p.match       = get ("match") > 0.5;
    p.hearRest    = get ("rest") > 0.5 && ! isNonRealtime();      // a listening aid: it must never end up in a bounce
    return p;
}

void BricklayerProcessor::prepareToPlay (double sampleRate, int)
{
    // Built aside and swapped in: some hosts still have a block running while the audio settings change.
    wall::Limiter fresh;
    fresh.setParams (readParams());
    fresh.prepare (sampleRate);
    const int latency = fresh.getLatency();
    {
        const juce::SpinLock::ScopedLockType wait (changing);
        std::swap (limiter, fresh);
        foreman.prepare (sampleRate);
        sliceLength = juce::jmax (1, juce::roundToInt (sampleRate * 0.01));
        sliceAt = 0; sliceIn = sliceCut = highest = 0.0;
        ready = true;
    }
    setLatencySamples (latency);
}

void BricklayerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)         { process (buffer, true); }
void BricklayerProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process (buffer, false); }

void BricklayerProcessor::process (juce::AudioBuffer<float>& buffer, bool active)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    if (numCh == 0) return;
    const juce::SpinLock::ScopedTryLockType turn (changing);
    if (! turn.isLocked() || ! ready) { buffer.clear(); return; }

    // mono in, stereo out: feed the same signal to both channels
    if (getTotalNumInputChannels() == 1 && numCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    auto p = readParams();
    p.active = p.active && active;
    limiter.setParams (p);
    if (resetHighest.exchange (false)) highest = 0.0;
    const double ceiling = wall::dbToLin (p.ceilingDb);

    float* data[2] = { buffer.getWritePointer (0), buffer.getWritePointer (numCh - 1) };
    double most = 0.0;
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        double frame[2] = { (double) data[0][i], (double) data[1][i] };
        limiter.setOutputFloor (highest);
        limiter.processFrame (frame, numCh);
        for (int c = 0; c < numCh; ++c) data[c][i] = (float) frame[c];

        const double cut = limiter.getReductionDb(), in = limiter.getInputPeak();
        foreman.process (cut, in);
        most = juce::jmax (most, cut);
        highest = juce::jmax (highest, limiter.getOutputTruePeak());
        sliceIn = juce::jmax (sliceIn, in); sliceCut = juce::jmax (sliceCut, cut);
        if (++sliceAt >= sliceLength)
        {
            const auto n = historyCount.load (std::memory_order_relaxed);
            historyIn[n % historySize].store ((float) wall::linToDb (sliceIn / ceiling), std::memory_order_relaxed);
            historyCut[n % historySize].store ((float) sliceCut, std::memory_order_relaxed);
            historyCount.store (n + 1, std::memory_order_release);
            sliceAt = 0; sliceIn = sliceCut = 0.0;
        }
    }
    reductionDb.store ((float) most);
    highestOutDb.store ((float) juce::jmax (-100.0, wall::linToDb (highest)));
    foremanState.store ((int) foreman.state());
    comeDownDb.store ((float) foreman.comeDownDb());
}

namespace
{
    struct Preset { const char* name; float input, ceiling, release; int character; bool autoRelease; };
    const Preset presetTable[] = {
        { "Just Catch the Peaks", 0.0f, -1.0f, 120.0f, wall::clean, true },
        { "Streaming Master",     3.0f, -1.0f, 150.0f, wall::clean, true },
        { "CD Master",            4.0f, -0.3f, 120.0f, wall::clean, true },
        { "Loud Rock Master",     6.0f, -1.0f, 100.0f, wall::thick, true },
        { "Acoustic, Gentle",     1.5f, -1.0f, 300.0f, wall::clean, true },
        { "Drum Bus Snap",        4.0f, -1.0f,  60.0f, wall::punch, true },
        { "Guitar Solo Holder",   5.0f, -3.0f, 180.0f, wall::thick, true },
        { "Voice, Steady",        4.0f, -3.0f, 200.0f, wall::clean, true },
        { "Live Safety Net",      0.0f, -3.0f,  80.0f, wall::punch, true },
    };
}

int BricklayerProcessor::getNumPresets() const { return (int) std::size (presetTable); }
juce::String BricklayerProcessor::getPresetName (int i) const { return juce::isPositiveAndBelow (i, getNumPresets()) ? juce::String (presetTable[i].name) : juce::String(); }

void BricklayerProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets())) return;
    const auto& t = presetTable[index];
    auto set = [this] (const char* id, float v) { auto* q = apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    set ("input", t.input); set ("ceiling", t.ceiling); set ("release", t.release); set ("character", (float) t.character);
    set ("autorelease", t.autoRelease ? 1.0f : 0.0f); set ("truepeak", 1.0f); set ("link", 1.0f); set ("rest", 0.0f);
}

juce::AudioProcessorEditor* BricklayerProcessor::createEditor() { return new BricklayerEditor (*this); }

void BricklayerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void BricklayerProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            auto rest = state.getChildWithProperty ("id", "rest");      // a session never opens on the listening aid
            if (rest.isValid()) rest.setProperty ("value", 0.0f, nullptr);
            apvts.replaceState (state);
        }
}

