#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout WorkshopProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "master", 1 }, "Master",
        juce::NormalisableRange<float> (-24.f, 12.f, 0.1f), 0.f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); })));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass All", false));

    // which of the two input channels feed the chain
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "inputsel", 1 }, "Input Select",
        juce::StringArray { "Input 1", "Input 2", "Inputs 1+2" }, 2));

    // input noise gate
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "gate", 1 }, "Gate On", false));
    auto gf = [] (const char* id, const char* name, juce::NormalisableRange<float> r, float def, const char* unit)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 0); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); })
                .withLabel (unit));
    };
    l.add (gf ("gatethr",  "Gate Threshold", { -90.f, -20.f, 0.5f }, -60.f, "dB"));
    l.add (gf ("gatehold", "Gate Hold",      { 0.f, 500.f, 1.f, 0.5f }, 60.f, "ms"));
    l.add (gf ("gaterel",  "Gate Release",   { 10.f, 1000.f, 1.f, 0.5f }, 150.f, "ms"));
    return l;
}

WorkshopProcessor::WorkshopProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    getRigFolder();                               // make sure Documents/The Workshop exists
}

WorkshopProcessor::~WorkshopProcessor()
{
    cancelPendingUpdate();
}

bool WorkshopProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());   // mono in is copied to both sides
}

//==============================================================================
void WorkshopProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    block = juce::jmax (64, samplesPerBlock);
    gate.prepare (sampleRate);
    masterSm.reset (sampleRate, 0.05);
    masterSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master")->load()));

    {
        const juce::ScopedLock sl (lock);
        for (auto& s : slots)
        {
            s->proc->setPlayConfigDetails (2, 2, sr, block);
            s->proc->prepareToPlay (sr, block);
        }
    }
    updateLatency();
}

void WorkshopProcessor::updateLatency()
{
    int total = 0;
    {
        const juce::ScopedLock sl (lock);
        for (auto& s : slots)
            if (s->proc != nullptr) total += s->proc->getLatencySamples();
    }
    setLatencySamples (total);
}

void WorkshopProcessor::runChain (juce::AudioBuffer<float>& b)
{
    const juce::ScopedTryLock tl (lock);
    if (! tl.isLocked()) return;                  // the chain is being edited: pass the audio through for this block

    auto* playHead = getPlayHead();
    for (auto& s : slots)
    {
        if (s->bypass.load()) continue;
        s->proc->setPlayHead (playHead);          // the tremolo's tempo sync needs the host's tempo
        s->proc->processBlock (b, emptyMidi);
    }
}

void WorkshopProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (total == 0 || buffer.getNumChannels() < 1) return;

    if (buffer.getNumChannels() < 2) return;      // layouts are stereo out only; nothing sensible to do otherwise
    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, total);   // mono in: same signal on both sides
    else
    {
        // Input select: 1 = left only on both sides, 2 = right only on both sides, 1+2 = both as they are
        const int sel = (int) apvts.getRawParameterValue ("inputsel")->load();
        if (sel == 0)      buffer.copyFrom (1, 0, buffer, 0, 0, total);
        else if (sel == 1) buffer.copyFrom (0, 0, buffer, 1, 0, total);
    }

    if (apvts.getRawParameterValue ("gate")->load() > 0.5f)
    {
        gate.setParams (apvts.getRawParameterValue ("gatethr")->load(),
                        apvts.getRawParameterValue ("gatehold")->load(),
                        apvts.getRawParameterValue ("gaterel")->load());
        gate.process (buffer.getWritePointer (0), buffer.getWritePointer (1), total);
        gateIsOpen.store (gate.isOpen());
    }
    else
    {
        gate.reset();
        gateIsOpen.store (true);
    }

    const bool bypassAll = apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    masterSm.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master")->load()));

    // Effects are prepared for blocks up to 'block' samples: hand them nothing larger.
    float* ptr[2] = { buffer.getWritePointer (0), buffer.getWritePointer (1) };
    for (int start = 0; start < total; start += block)
    {
        const int n = juce::jmin (block, total - start);
        float* p[2] = { ptr[0] + start, ptr[1] + start };
        juce::AudioBuffer<float> sub (p, 2, n);
        if (! bypassAll) runChain (sub);
    }

    float pl = 0.0f, pr = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        const float g = masterSm.getNextValue();
        ptr[0][i] *= g; ptr[1][i] *= g;
        pl = juce::jmax (pl, std::abs (ptr[0][i]));
        pr = juce::jmax (pr, std::abs (ptr[1][i]));
    }
    peakL.store (juce::jmax (pl, peakL.load()));
    peakR.store (juce::jmax (pr, peakR.load()));
}

//==============================================================================
std::unique_ptr<WorkshopProcessor::Slot> WorkshopProcessor::makeSlot (EffectType t, const juce::String* base64State, bool bypassed)
{
    auto s = std::make_unique<Slot>();
    s->type = t;
    s->proc = createEffect (t);
    if (s->proc == nullptr) return nullptr;

    if (base64State != nullptr && base64State->isNotEmpty())
    {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (*base64State) && mb.getSize() > 0)
            s->proc->setStateInformation (mb.getData(), (int) mb.getSize());
    }
    s->bypass = bypassed;
    s->proc->setPlayConfigDetails (2, 2, sr, block);
    s->proc->prepareToPlay (sr, block);
    return s;
}

int WorkshopProcessor::addEffect (EffectType t)
{
    if (getNumSlots() >= kMaxSlots) return -1;
    auto s = makeSlot (t, nullptr, false);       // built and prepared outside the lock
    if (s == nullptr) return -1;

    int index;
    {
        const juce::ScopedLock sl (lock);
        slots.push_back (std::move (s));
        index = (int) slots.size() - 1;
    }
    updateLatency();
    sendChangeMessage();
    return index;
}

void WorkshopProcessor::removeSlot (int index)
{
    std::unique_ptr<Slot> dead;
    {
        const juce::ScopedLock sl (lock);
        if (! juce::isPositiveAndBelow (index, (int) slots.size())) return;
        dead = std::move (slots[(size_t) index]);
        slots.erase (slots.begin() + index);
    }
    dead.reset();                                // destroyed outside the lock (the editor must already be closed)
    updateLatency();
    sendChangeMessage();
}

void WorkshopProcessor::moveSlot (int from, int to)
{
    {
        const juce::ScopedLock sl (lock);
        const int n = (int) slots.size();
        if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
        auto s = std::move (slots[(size_t) from]);
        slots.erase (slots.begin() + from);
        slots.insert (slots.begin() + to, std::move (s));
    }
    sendChangeMessage();
}

void WorkshopProcessor::setSlotBypass (int index, bool bypassed)
{
    if (auto* s = getSlot (index)) s->bypass = bypassed;
}

int WorkshopProcessor::getNumSlots() const { const juce::ScopedLock sl (lock); return (int) slots.size(); }

WorkshopProcessor::Slot* WorkshopProcessor::getSlot (int index) const
{
    const juce::ScopedLock sl (lock);
    return juce::isPositiveAndBelow (index, (int) slots.size()) ? slots[(size_t) index].get() : nullptr;
}

juce::AudioProcessor* WorkshopProcessor::getSlotProcessor (int index) const
{
    if (auto* s = getSlot (index)) return s->proc.get();
    return nullptr;
}

//==============================================================================
std::unique_ptr<juce::XmlElement> WorkshopProcessor::buildStateXml()
{
    auto root = std::make_unique<juce::XmlElement> ("WorkshopState");
    root->setAttribute ("selected", selectedSlot);
    if (auto params = apvts.copyState().createXml())
        root->addChildElement (params.release());

    const juce::ScopedLock sl (lock);
    for (auto& s : slots)
    {
        auto* e = root->createNewChildElement ("Slot");
        e->setAttribute ("type", effectInfo (s->type).id);
        e->setAttribute ("bypass", s->bypass.load() ? 1 : 0);
        juce::MemoryBlock mb;
        s->proc->getStateInformation (mb);
        e->setAttribute ("state", mb.toBase64Encoding());
    }
    return root;
}

void WorkshopProcessor::scheduleState (std::unique_ptr<juce::XmlElement> xml)
{
    { const juce::ScopedLock sl (pendingLock); pendingState = std::move (xml); }
    triggerAsyncUpdate();                         // the chain is rebuilt on the message thread
}

void WorkshopProcessor::handleAsyncUpdate()
{
    std::unique_ptr<juce::XmlElement> xml;
    { const juce::ScopedLock sl (pendingLock); xml = std::move (pendingState); }
    if (xml == nullptr) return;

    // build the new chain first, off the audio path
    std::vector<std::unique_ptr<Slot>> fresh;
    for (auto* e : xml->getChildWithTagNameIterator ("Slot"))
    {
        if ((int) fresh.size() >= kMaxSlots) break;
        EffectType t;
        if (! effectFromId (e->getStringAttribute ("type"), t)) continue;
        const auto state = e->getStringAttribute ("state");
        if (auto s = makeSlot (t, &state, e->getIntAttribute ("bypass", 0) != 0))
            fresh.push_back (std::move (s));
    }

    if (beforeChainChange) beforeChainChange();   // the editor closes the effect window it is showing

    std::vector<std::unique_ptr<Slot>> old;
    {
        const juce::ScopedLock sl (lock);
        old.swap (slots);
        slots.swap (fresh);
    }
    old.clear();

    if (auto* p = xml->getChildByName (apvts.state.getType().toString()))
        apvts.replaceState (juce::ValueTree::fromXml (*p));
    selectedSlot = juce::jlimit (-1, getNumSlots() - 1, xml->getIntAttribute ("selected", getNumSlots() > 0 ? 0 : -1));
    updateLatency();
    sendChangeMessage();
}

void WorkshopProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = buildStateXml()) copyXmlToBinary (*xml, dest);
}

void WorkshopProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName ("WorkshopState"))
            scheduleState (std::move (xml));
}

juce::File WorkshopProcessor::getRigFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("The Workshop");
    if (! dir.isDirectory()) dir.createDirectory();
    return dir;
}

juce::Array<juce::File> WorkshopProcessor::listRigs() const
{
    auto files = getRigFolder().findChildFiles (juce::File::findFiles, false, "*.wrig");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    return files;
}

bool WorkshopProcessor::saveRigFile (const juce::File& f)
{
    auto xml = buildStateXml();
    return xml != nullptr && xml->writeTo (f);
}

bool WorkshopProcessor::loadRigFile (const juce::File& f)
{
    if (auto xml = juce::XmlDocument::parse (f))
        if (xml->hasTagName ("WorkshopState"))
        {
            scheduleState (std::move (xml));
            return true;
        }
    return false;
}

juce::AudioProcessorEditor* WorkshopProcessor::createEditor() { return new WorkshopEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WorkshopProcessor(); }
