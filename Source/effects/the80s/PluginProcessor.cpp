#include "PluginProcessor.h"
#include "PluginEditor.h"

const char* const The80sProcessor::paramIds[e80::kMaxParams] = { "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8", "p9" };

namespace
{
    float raw (const juce::AudioProcessorValueTreeState& a, const char* id) { return a.getRawParameterValue (id)->load(); }
}

juce::AudioProcessorValueTreeState::ParameterLayout The80sProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "program", 1 }, "Program", 1, e80::kNumPrograms, 1));
    // the nine parameter slots: what each one means depends on the program (0..1 here, the program's own range on the panel)
    for (int i = 0; i < e80::kMaxParams; ++i)
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { paramIds[i], 1 }, "Parameter " + juce::String (i + 1),
                                                            juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f));
    auto pct = [] (const char* id, const char* name)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.f, 100.f, 1.f), 100.f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String ((int) v) + "%"; }));
    };
    l.add (pct ("balance", "Balance"));
    l.add (pct ("outlvl", "Out Level"));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "input", 1 }, "Input", juce::NormalisableRange<float> (-24.f, 12.f, 0.1f), 0.f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "vintage", 1 }, "Vintage converters", true));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

The80sProcessor::The80sProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    loadMemories();
    // start on memory 1 with its preset values
    const auto d = e80::defaults (0);
    for (int i = 0; i < e80::kMaxParams; ++i)
        if (i < (int) program().params.size())
            if (auto* p = apvts.getParameter (paramIds[i])) p->setValueNotifyingHost ((float) program().params[(size_t) i].toNorm (d[(size_t) i]));
}

bool The80sProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void The80sProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (64, samplesPerBlock);
    io.prepare (sampleRate, vintageEngine);         // prepares the vintage engine at 31.25 kHz
    cleanEngine.prepare (sampleRate, false);
    mono.assign ((size_t) maxBlock, 0.0f); wetL.assign ((size_t) maxBlock, 0.0f); wetR.assign ((size_t) maxBlock, 0.0f);
    lastProgram = -1;
    lastVintage = raw (apvts, "vintage") > 0.5f;
    for (auto* s : { &balSm, &outSm, &bypassSm }) s->reset (sampleRate, 0.03);
    balSm.setCurrentAndTargetValue (getBalance() * 0.01f);
    outSm.setCurrentAndTargetValue (getOutLevel() * 0.01f);
    bypassSm.setCurrentAndTargetValue (raw (apvts, "bypass") > 0.5f ? 1.0f : 0.0f);
}

int The80sProcessor::programIndex() const { return juce::jlimit (0, e80::kNumPrograms - 1, (int) raw (apvts, "program") - 1); }
float The80sProcessor::getBalance() const { return raw (apvts, "balance"); }
float The80sProcessor::getOutLevel() const { return raw (apvts, "outlvl"); }

double The80sProcessor::paramValue (int i) const
{
    const auto& p = program();
    if (! juce::isPositiveAndBelow (i, (int) p.params.size())) return 0.0;
    return p.params[(size_t) i].fromNorm (raw (apvts, paramIds[i]));
}

void The80sProcessor::setParamValue (int i, double value)
{
    const auto& p = program();
    if (! juce::isPositiveAndBelow (i, (int) p.params.size())) return;
    if (auto* prm = apvts.getParameter (paramIds[i]))
        prm->setValueNotifyingHost ((float) p.params[(size_t) i].toNorm (p.params[(size_t) i].snap (value)));
}

void The80sProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = buffer.getNumChannels(), numIn = getTotalNumInputChannels();
    if (numCh == 0) return;
    if (numIn == 1 && numCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

    const bool vintage = raw (apvts, "vintage") > 0.5f;
    auto& engine = vintage ? vintageEngine : cleanEngine;
    const int prog = programIndex();
    if (prog != lastProgram || vintage != lastVintage)
    {
        engine.setProgram (prog, true);                      // a new program (or converter) starts from silence, as on the unit
        lastProgram = prog; lastVintage = vintage;
    }
    std::array<double, e80::kMaxParams> vals {};
    const auto& defs = e80::programs()[(size_t) prog].params;
    for (size_t i = 0; i < defs.size(); ++i) vals[i] = defs[i].fromNorm (raw (apvts, paramIds[i]));
    engine.setValues (vals);

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn()) engine.noteOn (msg.getNoteNumber());
        else if (msg.isNoteOff()) engine.noteOff (msg.getNoteNumber());
    }
    if (triggerFlag.exchange (false)) engine.trigger();
    switch (actionFlag.exchange (0))
    {
        case 1: engine.record(); break;
        case 2: engine.overdub(); break;
        case 3: engine.play(); break;
        default: break;
    }

    balSm.setTargetValue (getBalance() * 0.01f);
    outSm.setTargetValue (getOutLevel() * 0.01f);
    bypassSm.setTargetValue (raw (apvts, "bypass") > 0.5f ? 1.0f : 0.0f);
    const float inGain = juce::Decibels::decibelsToGain (raw (apvts, "input"));

    float pk = inputPeak.load();
    for (int start = 0; start < buffer.getNumSamples(); start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, buffer.getNumSamples() - start);
        float* L = buffer.getWritePointer (0) + start;
        float* R = buffer.getWritePointer (juce::jmin (1, numCh - 1)) + start;

        // the unit has one input: both sides summed
        for (int i = 0; i < n; ++i)
        {
            const float x = (numCh > 1 ? 0.5f * (L[i] + R[i]) : L[i]) * inGain;
            mono[(size_t) i] = vintage ? (float) engine.adcClip.process (x) : x;   // the A/D clips at full scale (alias-suppressed)
            pk = juce::jmax (pk, std::abs (x));
        }
        if (vintage) io.process (engine, mono.data(), wetL.data(), wetR.data(), n);
        else engine.process (mono.data(), wetL.data(), wetR.data(), n);

        // the direct signal is mixed in by Balance, then Out Level; Bypass crossfades to the direct signal
        for (int i = 0; i < n; ++i)
        {
            const float b = balSm.getNextValue(), o = outSm.getNextValue(), byp = bypassSm.getNextValue();
            const float l = ((1.0f - b) * L[i] + b * wetL[(size_t) i]) * o;
            const float r = ((1.0f - b) * R[i] + b * wetR[(size_t) i]) * o;
            L[i] = byp * L[i] + (1.0f - byp) * l;
            if (numCh > 1) R[i] = byp * R[i] + (1.0f - byp) * r;
        }
    }
    inputPeak.store (pk);
    freezeShown.store (engine.freezeState());
}

//==============================================================================
juce::File The80sProcessor::memoryFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("The80s").getChildFile ("memories.xml");
}

void The80sProcessor::loadMemories()
{
    for (auto& m : memories) m = {};
    auto xml = juce::XmlDocument::parse (memoryFile());
    if (xml == nullptr) return;
    for (auto* e : xml->getChildWithTagNameIterator ("Memory"))
    {
        const int n = e->getIntAttribute ("number");
        if (n < kFirstUser || n > kLastMemory) continue;
        auto& m = memories[(size_t) n];
        m.program = juce::jlimit (0, e80::kNumPrograms - 1, e->getIntAttribute ("program"));
        for (int i = 0; i < e80::kMaxParams; ++i) m.norm[(size_t) i] = (float) e->getDoubleAttribute (paramIds[i], 0.5);
        m.balance = (float) e->getDoubleAttribute ("balance", 100.0);
        m.out = (float) e->getDoubleAttribute ("out", 100.0);
    }
}

void The80sProcessor::saveMemories()
{
    juce::XmlElement root ("The80sMemories");
    for (int n = kFirstUser; n <= kLastMemory; ++n)
    {
        const auto& m = memories[(size_t) n];
        if (m.program < 0) continue;
        auto* e = root.createNewChildElement ("Memory");
        e->setAttribute ("number", n);
        e->setAttribute ("program", m.program);
        for (int i = 0; i < e80::kMaxParams; ++i) e->setAttribute (paramIds[i], m.norm[(size_t) i]);
        e->setAttribute ("balance", m.balance);
        e->setAttribute ("out", m.out);
    }
    memoryFile().getParentDirectory().createDirectory();
    root.writeTo (memoryFile());
}

juce::String The80sProcessor::memoryName (int memory) const
{
    if (memory >= 1 && memory <= e80::kNumPrograms) return e80::programs()[(size_t) memory - 1].name;
    if (memory >= kFirstUser && memory <= kLastMemory && memories[(size_t) memory].program >= 0)
        return e80::programs()[(size_t) memories[(size_t) memory].program].name;
    return {};
}

void The80sProcessor::recall (int memory)
{
    auto set = [this] (const char* id, float norm) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (norm); };
    auto setReal = [this] (const char* id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };

    if (memory >= 1 && memory <= e80::kNumPrograms)
    {
        const auto& pr = e80::programs()[(size_t) memory - 1];
        setReal ("program", (float) memory);
        for (int i = 0; i < e80::kMaxParams; ++i)
            set (paramIds[i], i < (int) pr.params.size() ? (float) pr.params[(size_t) i].toNorm (pr.params[(size_t) i].def) : 0.5f);
        setReal ("balance", (float) pr.balance);
        setReal ("outlvl", (float) pr.outLevel);
    }
    else if (memory >= kFirstUser && memory <= kLastMemory && memories[(size_t) memory].program >= 0)
    {
        const auto& m = memories[(size_t) memory];
        setReal ("program", (float) (m.program + 1));
        for (int i = 0; i < e80::kMaxParams; ++i) set (paramIds[i], m.norm[(size_t) i]);
        setReal ("balance", m.balance);
        setReal ("outlvl", m.out);
    }
    else return;
    currentMemory = memory;
}

bool The80sProcessor::store (int memory)
{
    if (memory < kFirstUser || memory > kLastMemory) return false;
    loadMemories();                                  // keep what other copies stored meanwhile
    auto& m = memories[(size_t) memory];
    m.program = programIndex();
    for (int i = 0; i < e80::kMaxParams; ++i) m.norm[(size_t) i] = raw (apvts, paramIds[i]);
    m.balance = getBalance();
    m.out = getOutLevel();
    saveMemories();
    currentMemory = memory;
    return true;
}

//==============================================================================
juce::AudioProcessorEditor* The80sProcessor::createEditor() { return new The80sEditor (*this); }

void The80sProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("memory", currentMemory, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void The80sProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto t = juce::ValueTree::fromXml (*xml);
            currentMemory = juce::jlimit (1, kLastMemory, (int) t.getProperty ("memory", 1));
            apvts.replaceState (t);
        }
}
