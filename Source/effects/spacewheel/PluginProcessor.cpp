#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;
using API = juce::AudioParameterInt;

namespace
{
    constexpr int chunkSize = 256;            // the motion is worked out at least this often (about 5 ms)

    std::unique_ptr<APF> fl (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> r, float def,
                             int decimals, const juce::String& suffix = {})
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, r, def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([decimals, suffix] (float v, int)
                { return juce::String (v, decimals) + suffix; }));
    }

    const juce::StringArray& divisionNames()
    {
        static const juce::StringArray d { "1/16", "1/8 T", "1/8", "1/4 T", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars" };
        return d;
    }
    // length of a division in quarter notes (bars use the host's time signature)
    double divisionQuarters (int index, double barQuarters)
    {
        static const double q[] = { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 1.0, 2.0 };
        if (index >= 0 && index < 6) return q[index];
        static const double bars[] = { 1.0, 2.0, 4.0, 8.0 };
        return bars[juce::jlimit (0, 3, index - 6)] * barQuarters;
    }
    constexpr int fadeSamples = 1024;         // from one kind of reverb to another in a slot
    juce::StringArray stepLengthNames() { return { "1/4", "1/2", "1", "1 1/2", "2", "3", "4" }; }
}

juce::StringArray SpaceWheelProcessor::sourceNames()
{
    juce::StringArray n { "Real IR", "Light IR", "Coded copy" };
    for (const auto& r : coded::rooms()) n.add (r.name);
    return n;
}

juce::AudioProcessorValueTreeState::ParameterLayout SpaceWheelProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    l.add (fl ("mix",    "Mix",    { 0.f, 100.f, 0.1f }, 50.f, 0, " %"));
    l.add (fl ("output", "Output", { -24.f, 12.f, 0.1f }, 0.f, 1, " dB"));

    // motion
    l.add (std::make_unique<APC> (juce::ParameterID { "mode", 1 }, "Mode",
                                  juce::StringArray { "Rotate", "Ping-pong", "Random", "Sequence", "Manual" }, 0));
    l.add (std::make_unique<APC> (juce::ParameterID { "curve", 1 }, "Fade Curve",
                                  juce::StringArray { "Linear", "Equal power", "S-curve", "Exponential" }, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "tails", 1 }, "Tails",
                                  juce::StringArray { "Ring out", "Follow" }, 0));
    l.add (std::make_unique<APB> (juce::ParameterID { "sync", 1 }, "Tempo Sync", true));
    l.add (std::make_unique<APF> (juce::ParameterID { "rate", 1 }, "Rate", juce::NormalisableRange<float> (0.05f, 60.f, 0.01f, 0.3f), 2.f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
            { return v < 1.f ? juce::String (juce::roundToInt (v * 1000.f)) + " ms" : juce::String (v, 2) + " s"; })));
    l.add (std::make_unique<APC> (juce::ParameterID { "division", 1 }, "Division", divisionNames(), 6));
    l.add (fl ("glide",  "Glide",  { 0.f, 100.f, 0.1f }, 50.f, 0, " %"));
    l.add (fl ("spread", "Spread", { 0.f, 100.f, 0.1f }, 0.f, 0, " %"));
    l.add (fl ("morph",  "Morph",  { 0.f, 100.f, 0.01f }, 0.f, 1, " %"));
    l.add (std::make_unique<API> (juce::ParameterID { "steps", 1 }, "Sequence Steps", 1, maxSteps, 8));

    // the five slots
    for (int s = 0; s < numSlots; ++s)
    {
        const auto n = "Slot " + juce::String (s + 1) + " ";
        l.add (std::make_unique<APB> (juce::ParameterID { slotId (s, "on"), 1 }, n + "On", true));
        l.add (fl (slotId (s, "level"), n + "Level", { -24.f, 12.f, 0.1f }, 0.f, 1, " dB"));
        l.add (fl (slotId (s, "pan"),   n + "Pan",   { -100.f, 100.f, 1.f }, 0.f, 0));
        l.add (fl (slotId (s, "start"), n + "Start", { 0.f, 500.f, 0.1f, 0.4f }, 0.f, 0, " ms"));
        l.add (std::make_unique<APF> (juce::ParameterID { slotId (s, "length"), 1 }, n + "Length",
            juce::NormalisableRange<float> (10.f, 20000.f, 1.f, 0.3f), 20000.f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return v >= 19999.f ? juce::String ("Full") : v >= 1000.f ? juce::String (v / 1000.f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms"; })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.trim().startsWithIgnoreCase ("f") ? 20000.f : t.containsIgnoreCase ("ms") ? t.getFloatValue() : t.containsIgnoreCase ("s") ? t.getFloatValue() * 1000.f : t.getFloatValue(); })));
        l.add (fl (slotId (s, "size"), n + "Size", { 50.f, 200.f, 0.1f, 0.6f }, 100.f, 0, " %"));
    }

    // the step sequence
    juce::StringArray slotNames;
    for (int s = 0; s < numSlots; ++s) slotNames.add (juce::String (s + 1));
    for (int i = 0; i < maxSteps; ++i)
    {
        const auto n = "Step " + juce::String (i + 1) + " ";
        l.add (std::make_unique<APC> (juce::ParameterID { stepId (i, "slot"), 1 }, n + "Slot", slotNames, i % numSlots));
        l.add (std::make_unique<APC> (juce::ParameterID { stepId (i, "len"), 1 }, n + "Length", stepLengthNames(), 2));
        l.add (fl (stepId (i, "glide"), n + "Glide", { 0.f, 100.f, 1.f }, 30.f, 0, " %"));
    }

    // what each slot plays. Sessions from before this existed have no value for it and get 0, the real IR.
    // Not for automation: a change builds a new reverb.
    for (int s = 0; s < numSlots; ++s)
        l.add (std::make_unique<APC> (juce::ParameterID { slotId (s, "source"), 1 }, "Slot " + juce::String (s + 1) + " Source",
                                      sourceNames(), 0, juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    return l;
}

SpaceWheelProcessor::SpaceWheelProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SPACEWHEEL", createLayout())
{
    auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pMix = raw ("mix"); pOut = raw ("output"); pMode = raw ("mode"); pCurve = raw ("curve"); pTails = raw ("tails");
    pSync = raw ("sync"); pRate = raw ("rate"); pDiv = raw ("division"); pGlide = raw ("glide"); pSpread = raw ("spread");
    pMorph = raw ("morph"); pSteps = raw ("steps");
    for (int s = 0; s < numSlots; ++s)
    {
        pOn[(size_t) s] = raw (slotId (s, "on")); pLevel[(size_t) s] = raw (slotId (s, "level")); pPan[(size_t) s] = raw (slotId (s, "pan"));
        pSource[(size_t) s] = raw (slotId (s, "source"));
        for (auto* what : { "start", "length", "size", "source" }) apvts.addParameterListener (slotId (s, what), this);
        slots[(size_t) s].conv = std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::NonUniform { 512 }, convQueue);
    }
    for (int i = 0; i < maxSteps; ++i)
    {
        pQSlot[(size_t) i] = raw (stepId (i, "slot")); pQLen[(size_t) i] = raw (stepId (i, "len")); pQGlide[(size_t) i] = raw (stepId (i, "glide"));
    }
    rebuildTimer.fn = [this]
    {
        for (int s = 0; s < numSlots; ++s)
            if (slots[(size_t) s].dirty.exchange (false)) rebuildSlot (s);
    };
}

SpaceWheelProcessor::~SpaceWheelProcessor()
{
    rebuildTimer.stopTimer();
    cancelPendingUpdate();
    for (int s = 0; s < numSlots; ++s)
        for (auto* what : { "start", "length", "size", "source" }) apvts.removeParameterListener (slotId (s, what), this);
}

bool SpaceWheelProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void SpaceWheelProcessor::parameterChanged (const juce::String& id, float)
{
    const int s = id.substring (1, 2).getIntValue() - 1;
    if (juce::isPositiveAndBelow (s, numSlots)) slots[(size_t) s].dirty = true;
    triggerAsyncUpdate();
}

void SpaceWheelProcessor::handleAsyncUpdate()
{
    std::array<juce::String, numSlots> path, pathR;
    juce::String folder;
    {
        const juce::ScopedLock sl (pendingLock);
        path = pendingPath; pathR = pendingPathR; folder = pendingFolder;
        for (auto& p : pendingPath) p = {};
        for (auto& p : pendingPathR) p = {};
        pendingFolder = {};
    }
    if (folder.isNotEmpty() && juce::File (folder).isDirectory())
    {
        // the list only: the slots keep what the session holds
        std::vector<std::string> paths;
        for (const auto& f : juce::File (folder).findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac"))
        {
            paths.push_back (f.getFullPathName().toStdString());
            if (paths.size() >= 5000) break;
        }
        irList = irlib::collate (paths);
        irFolder = juce::File (folder);
    }
    if (pendingRebuild.exchange (false))
        for (int s = 0; s < numSlots; ++s) { slots[(size_t) s].dirty = false; rebuildSlot (s); }

    const juce::ScopedValueSetter<bool> again (restoring, true);
    for (int s = 0; s < numSlots; ++s)
    {
        if (path[(size_t) s].isEmpty()) continue;
        juce::String err;
        const juce::File f (path[(size_t) s]), fr (pathR[(size_t) s]);
        if (f.existsAsFile() && pathR[(size_t) s].isNotEmpty() && fr.existsAsFile()) loadIrPair (s, f, fr, err);
        else if (f.existsAsFile() && pathR[(size_t) s].isEmpty()) loadIrFile (s, f, err);
        else
        {
            const juce::ScopedLock sl (irLock);
            slots[(size_t) s].status = "File not found: " + (f.existsAsFile() ? fr : f).getFullPathName();
            status = "Slot " + juce::String (s + 1) + ": " + slots[(size_t) s].status;
        }
    }
    // the folder position of each slot
    {
        const juce::ScopedLock sl (irLock);
        for (auto& slot : slots)
        {
            slot.listIndex = -1;
            for (size_t i = 0; i < irList.size(); ++i)
                if (slot.path.isNotEmpty() && juce::String (irList[i].left) == slot.path) slot.listIndex = (int) i;
        }
    }
    bool anyDirty = false;
    for (auto& slot : slots) anyDirty = anyDirty || slot.dirty.load();
    if (anyDirty) rebuildTimer.startTimer (80);      // wait for the knob to settle
    sendChangeMessage();
}

//==============================================================================
void SpaceWheelProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (64, samplesPerBlock);
    procChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());
    for (auto& s : slots)
    {
        s.conv->prepare ({ sampleRate, (juce::uint32) chunkSize, (juce::uint32) procChannels });
        s.conv->reset();
        s.asleep = true;
        s.silentFor = 1 << 30;
        // nothing is playing now, so the coded side starts afresh at this sample rate
        const juce::SpinLock::ScopedLockType sl (s.swap);
        s.now.reset(); s.fading.reset(); s.next.reset(); s.spent.reset();
        s.fadeLeft = 0; s.waited = 0; s.builtFor = {};
    }
    dryBuf.setSize (2, chunkSize);
    wetBuf.setSize (2, chunkSize);
    work.setSize (2, chunkSize);
    work2.setSize (2, chunkSize);
    headBuf.setSize (2, chunkSize);
    mixSm.reset (sampleRate, 0.03); mixSm.setCurrentAndTargetValue (pMix->load() * 0.01f);
    outSm.reset (sampleRate, 0.03); outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    lastL = {}; lastR = {};
    program.reset();
    for (int s = 0; s < numSlots; ++s) rebuildSlot (s);   // the channel count or rate may have changed
    setLatencySamples (0);
}

void SpaceWheelProcessor::readSettings (wheel::Settings& s) const
{
    s.mode = (wheel::Mode) juce::jlimit (0, 4, (int) pMode->load());
    s.curve = (wheel::Curve) juce::jlimit (0, 3, (int) pCurve->load());
    s.glide = pGlide->load() * 0.01;
    s.spread = procChannels > 1 ? pSpread->load() * 0.01 : 0.0;
    s.morph = pMorph->load() * 0.01;
    for (int i = 0; i < numSlots; ++i) s.active[(size_t) i] = slots[(size_t) i].loaded.load() && pOn[(size_t) i]->load() > 0.5f;
    s.numSteps = juce::jlimit (1, maxSteps, (int) pSteps->load());
    for (int i = 0; i < maxSteps; ++i)
        s.steps[(size_t) i] = { juce::jlimit (0, numSlots - 1, (int) pQSlot[(size_t) i]->load()),
                                juce::jlimit (0, 6, (int) pQLen[(size_t) i]->load()), pQGlide[(size_t) i]->load() * 0.01 };
}

void SpaceWheelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int chans = juce::jmin (procChannels, buffer.getNumChannels());
    if (n <= 0 || chans <= 0) return;

    // a mono input feeds both sides
    for (int c = juce::jmax (1, numIn); c < chans; ++c)
    {
        if (numIn > 0) buffer.copyFrom (c, 0, buffer, 0, 0, n);
        else buffer.clear (c, 0, n);
    }
    if (numIn == 0) buffer.clear (0, 0, n);

    readSettings (settings);
    mixSm.setTargetValue (pMix->load() * 0.01f);
    outSm.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));

    // timing: one 'unit' is one step of the Rate
    double bpm = 120.0, barQuarters = 4.0;
    bool playing = false, hasPpq = false;
    double ppq = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 999.0, *b);
            if (auto t = pos->getTimeSignature()) if (t->numerator > 0 && t->denominator > 0) barQuarters = 4.0 * t->numerator / t->denominator;
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) { ppq = *q; hasPpq = true; }
        }
    double unitsPerSample;
    if (pSync->load() > 0.5f)
    {
        const double divQ = divisionQuarters ((int) pDiv->load(), barQuarters);
        unitsPerSample = bpm / 60.0 / divQ / sr;
        if (playing && hasPpq) units = juce::jmax (0.0, ppq / divQ);          // locked to the host's timeline
    }
    else unitsPerSample = 1.0 / (juce::jmax (0.05f, pRate->load()) * sr);
    wasPlaying = playing;

    for (int start = 0; start < n; start += chunkSize)
    {
        const int len = juce::jmin (chunkSize, n - start);
        const double next = units + len * unitsPerSample;
        processChunk (buffer, start, len, units, next);
        units = next;
    }

    // display
    auto bl = program.blendAt (settings, units);
    auto rs = settings;
    double ur = units;
    if (settings.spread > 0.0)
    {
        int na = 0;
        for (bool a : settings.active) na += a ? 1 : 0;
        if (settings.mode == wheel::Mode::manual) rs.morph += settings.spread / juce::jmax (1, na);
        else ur += settings.spread;
    }
    auto br = settings.spread > 0.0 ? program.blendAt (rs, ur) : bl;
    vFromL = bl.from; vToL = bl.to; vXL = (float) bl.x;
    vFromR = br.from; vToR = br.to; vXR = (float) br.x;
    vStep = settings.mode == wheel::Mode::sequence ? bl.step : -1;
    for (int s = 0; s < numSlots; ++s) { vGL[(size_t) s] = lastL[(size_t) s]; vGR[(size_t) s] = lastR[(size_t) s]; }
}

// Audio thread: picks up a new kernel if there is one. Old ones go back to the message thread to be freed.
// False only if the message thread is handing one over right now.
bool SpaceWheelProcessor::takeNewKernel (Slot& s, bool audible)
{
    if (s.fadeLeft > 0 && audible) return true;
    const juce::SpinLock::ScopedTryLockType sl (s.swap);
    if (! sl.isLocked()) return false;
    if (! audible) s.fadeLeft = 0;
    if (s.fading != nullptr && s.spent == nullptr) s.spent = std::move (s.fading);
    if (s.next == nullptr || s.fading != nullptr) return true;
    if (s.next->space == nullptr && s.next->waitForIr > 0 && s.waited < (int) (2.0 * sr))
    {
        // the full convolver loads its IR in the background, and installs it when it is run
        headBuf.clear();
        juce::dsp::AudioBlock<float> quiet (headBuf.getArrayOfWritePointers(), (size_t) procChannels, (size_t) chunkSize);
        s.conv->process (juce::dsp::ProcessContextReplacing<float> (quiet));
        s.waited += chunkSize;
        if (std::abs (s.conv->getCurrentIRSize() - s.next->waitForIr) > 1) return true;
    }
    s.waited = 0;
    s.fading = std::move (s.now);
    s.now = std::move (s.next);
    if (s.now->space == nullptr) s.conv->reset();
    if (audible) s.fadeLeft = fadeSamples;            // (no kernel in 'fading' means the full convolver was playing)
    else if (s.spent == nullptr) s.spent = std::move (s.fading);
    return true;
}

void SpaceWheelProcessor::runKernel (Slot& s, Kernel* k, juce::dsp::AudioBlock<float> blk)
{
    if (k == nullptr || k->space == nullptr) { s.conv->process (juce::dsp::ProcessContextReplacing<float> (blk)); return; }
    const auto chans = blk.getNumChannels(), n = blk.getNumSamples();
    juce::dsp::AudioBlock<float> h (headBuf.getArrayOfWritePointers(), chans, n);
    if (k->head != nullptr)
    {
        h.copyFrom (blk);
        k->head->process (juce::dsp::ProcessContextReplacing<float> (h));
    }
    float* io[2] = { blk.getChannelPointer (0), blk.getChannelPointer (chans > 1 ? 1 : 0) };
    k->space->process (io, (int) n);
    if (k->head != nullptr) blk.add (h);
}

void SpaceWheelProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n, double, double unitsEnd)
{
    const int chans = juce::jmin (procChannels, buffer.getNumChannels());
    wheel::Gains gL {}, gR {};
    program.gains (settings, unitsEnd, gL, gR);
    if (chans == 1) gR = gL;
    const bool pre = pTails->load() < 0.5f;                  // Ring out: the motion feeds the spaces, their tails ring on

    for (int c = 0; c < chans; ++c)
    {
        dryBuf.copyFrom (c, 0, buffer, c, start, n);
        wetBuf.clear (c, 0, n);
    }

    for (int s = 0; s < numSlots; ++s)
    {
        auto& sl = slots[(size_t) s];
        const auto i = (size_t) s;
        if (! sl.loaded.load())
        {
            sl.asleep = true; sl.silentFor = 1 << 30;
            continue;
        }
        const float a0L = lastL[i], a1L = gL[i], a0R = lastR[i], a1R = gR[i];
        const bool audible = juce::jmax (a0L, a1L, juce::jmax (a0R, a1R)) > 1.0e-5f;
        if (audible) sl.silentFor = 0;
        else if (sl.silentFor < (1 << 29)) sl.silentFor += n;

        // a slot that has been silent for longer than its tail costs nothing
        const int tail = sl.irSamples.load() + 2 * chunkSize;
        if (! audible && sl.silentFor > tail) { sl.asleep = true; continue; }
        if (sl.asleep)
        {
            if (! takeNewKernel (sl, false)) continue;           // being handed over this very moment: next time round
            if (sl.now != nullptr) sl.now->reset();
            if (sl.now == nullptr || sl.now->space == nullptr) sl.conv->reset();
            sl.asleep = false;
        }
        else takeNewKernel (sl, true);

        for (int c = 0; c < chans; ++c) work.copyFrom (c, 0, dryBuf, c, 0, n);
        if (pre)
        {
            work.applyGainRamp (0, 0, n, a0L, a1L);
            if (chans > 1) work.applyGainRamp (1, 0, n, a0R, a1R);
        }
        float* ptrs[2] = { work.getWritePointer (0), work.getWritePointer (chans > 1 ? 1 : 0) };
        juce::dsp::AudioBlock<float> blk (ptrs, (size_t) chans, (size_t) n);
        if (sl.fadeLeft > 0)                                 // the slot has just changed from one kind of reverb to another
        {
            for (int c = 0; c < chans; ++c) work2.copyFrom (c, 0, work, c, 0, n);
            float* old[2] = { work2.getWritePointer (0), work2.getWritePointer (chans > 1 ? 1 : 0) };
            runKernel (sl, sl.fading.get(), juce::dsp::AudioBlock<float> (old, (size_t) chans, (size_t) n));
            runKernel (sl, sl.now.get(), blk);
            const float f0 = (float) sl.fadeLeft / (float) fadeSamples, f1 = (float) juce::jmax (0, sl.fadeLeft - n) / (float) fadeSamples;
            for (int c = 0; c < chans; ++c)
            {
                work.applyGainRamp (c, 0, n, 1.f - f0, 1.f - f1);
                work.addFromWithRamp (c, 0, work2.getReadPointer (c), n, f0, f1);
            }
            sl.fadeLeft = juce::jmax (0, sl.fadeLeft - n);
        }
        else runKernel (sl, sl.now.get(), blk);
        if (! pre)
        {
            work.applyGainRamp (0, 0, n, a0L, a1L);
            if (chans > 1) work.applyGainRamp (1, 0, n, a0R, a1R);
        }

        const float lv = juce::Decibels::decibelsToGain (pLevel[i]->load());
        const float pan = juce::jlimit (-1.f, 1.f, pPan[i]->load() * 0.01f);
        const float panL = chans > 1 && pan > 0.f ? 1.f - pan : 1.f;
        const float panR = pan < 0.f ? 1.f + pan : 1.f;
        wetBuf.addFromWithRamp (0, 0, work.getReadPointer (0), n, sl.lastLevel * sl.lastPanL, lv * panL);
        if (chans > 1) wetBuf.addFromWithRamp (1, 0, work.getReadPointer (1), n, sl.lastLevel * sl.lastPanR, lv * panR);
        sl.lastLevel = lv; sl.lastPanL = panL; sl.lastPanR = panR;
    }
    lastL = gL; lastR = gR;

    for (int k = 0; k < n; ++k)
    {
        const float m = mixSm.getNextValue(), o = outSm.getNextValue();
        for (int c = 0; c < chans; ++c)
            buffer.setSample (c, start + k, (dryBuf.getSample (c, k) * (1.f - m) + wetBuf.getSample (c, k) * m) * o);
    }
}

//==============================================================================
bool SpaceWheelProcessor::readIrFile (const juce::File& f, std::vector<std::vector<float>>& out, double& rate, bool& truncated, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) { error = "Could not read " + f.getFileName() + " (use a WAV, AIFF or FLAC file)"; return false; }

    const double maxSeconds = 20.0;
    const auto len = (int) juce::jmin ((juce::int64) (reader->sampleRate * maxSeconds), reader->lengthInSamples);
    if (len < 16) { error = f.getFileName() + " is too short to be an impulse response"; return false; }

    const int ch = (int) juce::jmin (2u, reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    reader->read (&buf, 0, len, 0, true, ch > 1);
    out.assign ((size_t) ch, std::vector<float> ((size_t) len));
    for (int c = 0; c < ch; ++c)
        std::copy (buf.getReadPointer (c), buf.getReadPointer (c) + len, out[(size_t) c].begin());
    rate = reader->sampleRate;
    truncated = reader->lengthInSamples > len;
    return true;
}

void SpaceWheelProcessor::setIr (int slot, std::vector<std::vector<float>> data, double rate, const juce::String& name,
                                 const juce::String& pathL, const juce::String& pathR, const juce::String& st)
{
    auto& s = slots[(size_t) slot];
    {
        const juce::ScopedLock sl (irLock);
        s.orig = std::move (data);
        s.rate = rate;
        s.path = pathL; s.pathR = pathR;
        s.name = name;
        s.status = st;
        s.fromState = false;
        s.listIndex = -1;
        ++s.version;
        status = st.isNotEmpty() ? "Slot " + juce::String (slot + 1) + ": " + st : juce::String();
    }
    apvts.state.setProperty ("irPath" + juce::String (slot + 1), pathL, nullptr);
    apvts.state.setProperty ("irPathR" + juce::String (slot + 1), pathR, nullptr);
    if (! restoring && getSource (slot) >= firstRoom) setSource (slot, realIr);      // a file was asked for: let it be heard
    rebuildSlot (slot);
}

bool SpaceWheelProcessor::loadIrFile (int slot, const juce::File& f, juce::String& error)
{
    if (! juce::isPositiveAndBelow (slot, numSlots)) return false;
    {
        std::vector<std::string> siblings;
        for (const auto& s : f.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac"))
            siblings.push_back (s.getFullPathName().toStdString());
        const auto partner = irlib::partnerOf (f.getFullPathName().toStdString(), siblings);
        if (! partner.empty())
        {
            std::string base;
            const bool isLeft = irlib::sideOf (f.getFileNameWithoutExtension().toStdString(), base) == 0;
            const juce::File other { juce::String (partner) };
            juce::String err;
            if (isLeft ? loadIrPair (slot, f, other, err) : loadIrPair (slot, other, f, err)) return true;
        }
    }
    std::vector<std::vector<float>> data;
    double rate = 48000.0;
    bool truncated = false;
    if (! readIrFile (f, data, rate, truncated, error)) return false;
    setIr (slot, std::move (data), rate, f.getFileNameWithoutExtension(), f.getFullPathName(), {},
           truncated ? "only the first 20 seconds were loaded" : juce::String());
    return true;
}

bool SpaceWheelProcessor::loadIrPair (int slot, const juce::File& left, const juce::File& right, juce::String& error)
{
    if (! juce::isPositiveAndBelow (slot, numSlots)) return false;
    std::vector<std::vector<float>> l, r;
    double rl = 48000.0, rr = 48000.0;
    bool tl = false, tr = false;
    if (! readIrFile (left, l, rl, tl, error) || ! readIrFile (right, r, rr, tr, error)) return false;

    auto toMono = [] (const std::vector<std::vector<float>>& x)
    {
        std::vector<float> m (x[0].size(), 0.0f);
        for (const auto& c : x) for (size_t i = 0; i < m.size(); ++i) m[i] += c[i] / (float) x.size();
        return m;
    };
    auto ml = toMono (l), mr = toMono (r);
    juce::String st;
    if (std::abs (rl - rr) > 0.5)
    {
        mr = wheel::stretch (mr, rl / rr);
        st = "R converted from " + juce::String (rr / 1000.0, 1) + " kHz";
    }
    const size_t n = std::max (ml.size(), mr.size());
    ml.resize (n, 0.0f); mr.resize (n, 0.0f);
    if (tl || tr) st = (st.isEmpty() ? juce::String() : st + ", ") + "only the first 20 seconds were loaded";

    std::vector<std::vector<float>> data { std::move (ml), std::move (mr) };
    std::string base;
    irlib::sideOf (left.getFileNameWithoutExtension().toStdString(), base);
    setIr (slot, std::move (data), rl, juce::String (base) + " (L+R)", left.getFullPathName(), right.getFullPathName(), st);
    return true;
}

bool SpaceWheelProcessor::loadEntry (int slot, const irlib::Entry& e, juce::String& error)
{
    if (e.isPair()) return loadIrPair (slot, juce::File (juce::String (e.left)), juce::File (juce::String (e.right)), error);
    std::vector<std::vector<float>> data;
    double rate = 48000.0;
    bool truncated = false;
    const juce::File f (juce::String (e.left));
    if (! readIrFile (f, data, rate, truncated, error)) return false;
    setIr (slot, std::move (data), rate, f.getFileNameWithoutExtension(), f.getFullPathName(), {},
           truncated ? "only the first 20 seconds were loaded" : juce::String());
    return true;
}

void SpaceWheelProcessor::clearIr (int slot)
{
    if (! juce::isPositiveAndBelow (slot, numSlots)) return;
    auto& s = slots[(size_t) slot];
    {
        const juce::ScopedLock sl (irLock);
        s.orig.clear(); s.path = {}; s.pathR = {}; s.name = {}; s.status = {}; s.fromState = false; s.listIndex = -1;
        ++s.version;
    }
    apvts.state.setProperty ("irPath" + juce::String (slot + 1), juce::String(), nullptr);
    apvts.state.setProperty ("irPathR" + juce::String (slot + 1), juce::String(), nullptr);
    setSource (slot, realIr);
    rebuildSlot (slot);
}

int SpaceWheelProcessor::loadFolder (const juce::File& folder, juce::String& message)
{
    std::vector<std::string> paths;
    for (const auto& f : folder.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac"))
    {
        paths.push_back (f.getFullPathName().toStdString());
        if (paths.size() >= 5000) break;
    }
    irList = irlib::collate (paths);
    irFolder = folder;
    apvts.state.setProperty ("irFolder", folder.getFullPathName(), nullptr);

    int loaded = 0;
    juce::String errors;
    for (int s = 0; s < numSlots; ++s)
    {
        if (s < (int) irList.size())
        {
            juce::String err;
            if (loadEntry (s, irList[(size_t) s], err))
            {
                ++loaded;
                const juce::ScopedLock sl (irLock);
                slots[(size_t) s].listIndex = s;
            }
            else errors = err;
        }
        else clearIr (s);
    }
    if (irList.empty()) message = "No WAV, AIFF or FLAC files in " + folder.getFileName();
    else
    {
        message = juce::String (irList.size()) + (irList.size() == 1 ? " IR" : " IRs") + " in " + folder.getFileName()
                + ", the first " + juce::String (loaded) + " are in the slots";
        if ((int) irList.size() > numSlots) message += " (use < and > on a slot to pick others)";
        if (errors.isNotEmpty()) message += ". " + errors;
    }
    { const juce::ScopedLock sl (irLock); status = message; }
    sendChangeMessage();
    return loaded;
}

int SpaceWheelProcessor::loadFiles (const juce::StringArray& paths, int firstSlot, juce::String& message)
{
    std::vector<std::string> p;
    for (const auto& s : paths) p.push_back (s.toStdString());
    const auto entries = irlib::collate (p);
    int loaded = 0;
    juce::String errors;
    for (size_t i = 0; i < entries.size() && firstSlot + (int) i < numSlots; ++i)
    {
        juce::String err;
        if (loadEntry (firstSlot + (int) i, entries[i], err)) ++loaded;
        else errors = err;
    }
    message = juce::String (loaded) + (loaded == 1 ? " IR loaded" : " IRs loaded");
    if ((int) entries.size() > numSlots - firstSlot) message += " (" + juce::String ((int) entries.size() - (numSlots - firstSlot)) + " did not fit)";
    if (errors.isNotEmpty()) message += ". " + errors;
    { const juce::ScopedLock sl (irLock); status = message; }
    sendChangeMessage();
    return loaded;
}

bool SpaceWheelProcessor::stepSlot (int slot, int delta, juce::String& error)
{
    if (! juce::isPositiveAndBelow (slot, numSlots)) return false;
    if (irList.empty()) { error = "Load a folder first: then < and > step this slot through it"; return false; }
    const int n = (int) irList.size();
    int cur;
    { const juce::ScopedLock sl (irLock); cur = slots[(size_t) slot].listIndex; }
    const int next = cur < 0 ? (delta > 0 ? 0 : n - 1) : ((cur + delta) % n + n) % n;
    if (! loadEntry (slot, irList[(size_t) next], error)) return false;
    { const juce::ScopedLock sl (irLock); slots[(size_t) slot].listIndex = next; }
    sendChangeMessage();
    return true;
}

void SpaceWheelProcessor::setSource (int slot, int source)
{
    if (auto* p = apvts.getParameter (slotId (slot, "source")))
        if (getSource (slot) != source) p->setValueNotifyingHost (p->convertTo0to1 ((float) source));
}

void SpaceWheelProcessor::publish (Slot& s, std::unique_ptr<Kernel> k)
{
    std::unique_ptr<Kernel> replaced, spent;              // freed here, after the lock
    const juce::SpinLock::ScopedLockType sl (s.swap);
    replaced = std::move (s.next); spent = std::move (s.spent);
    s.next = std::move (k);
}

// Builds the coded side of a slot: a light IR, a coded copy or a built-in room. Called with irLock held.
bool SpaceWheelProcessor::buildCoded (int slot, int source)
{
    auto& s = slots[(size_t) slot];
    auto get = [this, slot] (const char* what) { return (double) apvts.getRawParameterValue (slotId (slot, what))->load(); };
    const bool room = source >= firstRoom;
    const double start = get ("start"), size = get ("size"), length = get ("length");
    const juce::String key = juce::String (source) + "|" + juce::String (room ? 0 : s.version) + "|" + juce::String (start, 1) + "|" + juce::String (size, 1)
                             + "|" + juce::String (length, 0) + "|" + juce::String (sr, 0) + "|" + juce::String (procChannels);
    if (key == s.builtFor) return true;

    // the IR to copy, at this sample rate
    std::vector<std::vector<float>> ir;
    wheel::Shape sh;
    sh.startMs = start;
    if (room)
    {
        const auto& r = coded::rooms()[(size_t) juce::jlimit (0, (int) coded::rooms().size() - 1, source - firstRoom)];
        for (int c = 0; c < procChannels; ++c) ir.push_back (coded::roomIr (r, sr, c, size * 0.01));
        ir = wheel::shapeIr (ir, sr, sh);
    }
    else
    {
        sh.sizePercent = size;
        ir = wheel::shapeIr (s.orig, s.rate, sh);
        if (ir.empty()) return false;
        if (procChannels == 1 && ir.size() > 1)
        {
            for (size_t i = 0; i < ir[0].size(); ++i) ir[0][i] = 0.5f * (ir[0][i] + ir[1][i]);
            ir.resize (1);
        }
        if (std::abs (s.rate - sr) > 0.01)
        {
            juce::AudioBuffer<float> in ((int) ir.size(), (int) ir[0].size());
            for (int c = 0; c < in.getNumChannels(); ++c) in.copyFrom (c, 0, ir[(size_t) c].data(), in.getNumSamples());
            juce::MemoryAudioSource mem (in, false);
            juce::ResamplingAudioSource rs (&mem, false, in.getNumChannels());
            const int len = juce::jmax (1, juce::roundToInt (in.getNumSamples() * sr / s.rate));
            rs.setResamplingRatio (s.rate / sr);
            rs.prepareToPlay (len, s.rate);
            juce::AudioBuffer<float> out (in.getNumChannels(), len);
            rs.getNextAudioBlock ({ &out, 0, len });
            for (int c = 0; c < out.getNumChannels(); ++c) ir[(size_t) c].assign (out.getReadPointer (c), out.getReadPointer (c) + len);
        }
    }
    // Length shortens the ring time instead of cutting the sound off
    if (length < 19999.0)
        for (auto& c : ir)
        {
            const double k = std::pow (10.0, -3.0 / (length * 0.001 * sr));
            double g = 1.0;
            for (auto& v : c) { v = (float) (v * g); g *= k; }
        }

    double onset = 1.0e9, energy = 0.0, peak = 0.0;
    for (const auto& c : ir)
    {
        onset = juce::jmin (onset, (double) coded::onsetOf (c) / sr);
        double e = 0; for (float v : c) { e += (double) v * v; peak = juce::jmax (peak, (double) std::abs (v)); }
        energy = juce::jmax (energy, e);
    }
    // cabinets and other very short IRs have no tail to code
    if (peak < 1.0e-9 || (double) ir[0].size() / sr - onset < 0.2) return false;
    const float level = energy < 1.0e-8 ? 1.0f : (float) (0.125 / std::sqrt (energy));      // as loud as the full convolver makes it
    for (auto& c : ir) for (auto& v : c) v *= level;

    const double crossover = source == lightIr ? onset + 0.09 : 0.0;
    constexpr double fade = 0.04;
    std::array<coded::Design, 2> design;
    std::array<coded::Report, 2> rep;
    for (int c = 0; c < procChannels; ++c)
    {
        if (c > 0 && ir.size() < 2) { design[1] = design[0]; rep[1] = rep[0]; }               // a mono IR: the same space on both sides
        else design[(size_t) c] = coded::fit (ir[(size_t) c], sr, crossover, c, &rep[(size_t) c]);
    }
    if (procChannels < 2) rep[1] = rep[0];

    auto k = std::make_unique<Kernel>();
    k->space = std::make_unique<coded::Space>();
    k->space->setup (design.data(), procChannels);
    if (source == lightIr)
    {
        juce::AudioBuffer<float> hb;
        for (int c = 0; c < procChannels; ++c)
        {
            const auto h = coded::lightHead (ir[(size_t) juce::jmin (c, (int) ir.size() - 1)], design[(size_t) c], sr, crossover, fade);
            if (c == 0) hb.setSize (procChannels, (int) h.size());
            hb.copyFrom (c, 0, h.data(), (int) h.size());
        }
        // loaded before prepare, so it is ready when prepare returns
        k->head = std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::Latency { 0 }, convQueue);
        k->head->loadImpulseResponse (std::move (hb), sr, procChannels > 1 ? juce::dsp::Convolution::Stereo::yes : juce::dsp::Convolution::Stereo::no,
                                      juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        k->head->prepare ({ sr, (juce::uint32) chunkSize, (juce::uint32) procChannels });
    }
    s.irSamples = (int) (sr * (onset + 0.2 + 1.2 * juce::jmax (rep[0].longest, rep[1].longest)));
    const double shape = juce::jmax (rep[0].shapeError, rep[1].shapeError);
    s.report = "rings " + juce::String (0.5 * (rep[0].t60 + rep[1].t60), 1) + " s";
    if (! room)
    {
        s.report += ", within " + juce::String (juce::jmax (1, juce::roundToInt (50.0 * (rep[0].decayError + rep[1].decayError)))) + " % and "
                  + juce::String (juce::jmax (0.1, 0.5 * (rep[0].toneError + rep[1].toneError)), 1) + " dB of the IR";
        if (shape > 4.0) s.report += ". This IR does not fade evenly, so the real IR will be truer";
    }
    s.builtFor = key;
    publish (s, std::move (k));
    return true;
}

void SpaceWheelProcessor::rebuildSlot (int slot)
{
    auto& s = slots[(size_t) slot];
    s.dirty = false;
    {
        const juce::ScopedLock sl (irLock);
        const int source = getSource (slot);
        s.report = source != realIr && s.builtFor.isNotEmpty() ? s.report : juce::String();
        if ((source >= firstRoom || (source != realIr && ! s.orig.empty() && ! s.orig[0].empty())) && buildCoded (slot, source))
        {
            s.loaded = true;
        }
        else
        if (s.orig.empty() || s.orig[0].empty())
        {
            s.loaded = false;
            s.irSamples = 0;
            s.builtFor = {};
        }
        else
        {
            auto get = [this, slot] (const char* what) { return (double) apvts.getRawParameterValue (slotId (slot, what))->load(); };
            wheel::Shape sh;
            sh.startMs = get ("start");
            sh.lengthMs = get ("length") >= 19999.0 ? 0.0 : get ("length");
            sh.sizePercent = get ("size");
            const auto shaped = wheel::shapeIr (s.orig, s.rate, sh);
            if (! shaped.empty())
            {
                const int len = (int) shaped[0].size();
                juce::AudioBuffer<float> buf (procChannels, len);
                for (int c = 0; c < procChannels; ++c)
                {
                    const auto& src = shaped[(size_t) juce::jmin (c, (int) shaped.size() - 1)];
                    if (procChannels == 1 && shaped.size() > 1)      // a stereo IR on a mono track: both sides summed
                        for (int k = 0; k < len; ++k) buf.setSample (0, k, 0.5f * (shaped[0][(size_t) k] + shaped[1][(size_t) k]));
                    else std::copy (src.begin(), src.end(), buf.getWritePointer (c));
                }
                s.irSamples = (int) std::ceil (len * sr / s.rate);
                s.conv->loadImpulseResponse (std::move (buf), s.rate,
                                             procChannels > 1 ? juce::dsp::Convolution::Stereo::yes : juce::dsp::Convolution::Stereo::no,
                                             juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
                if (s.builtFor.isNotEmpty())                        // back from a coded space
                {
                    auto k = std::make_unique<Kernel>();
                    k->waitForIr = juce::roundToInt (juce::jmax (1.0, len * sr / s.rate));
                    publish (s, std::move (k));
                    s.builtFor = {};
                }
                if (source != realIr) s.report = "too short to code, so it plays as the real IR";
                s.loaded = true;
            }
        }
    }
    updateTail();
    sendChangeMessage();
}

void SpaceWheelProcessor::updateTail()
{
    int mx = 0;
    for (auto& s : slots) if (s.loaded) mx = juce::jmax (mx, s.irSamples.load());
    tailSeconds = mx / sr;
}

juce::String SpaceWheelProcessor::getSlotName (int slot) const
{
    const juce::ScopedLock sl (irLock);
    const auto& s = slots[(size_t) slot];
    if (getSource (slot) >= firstRoom) return sourceNames()[getSource (slot)];
    return s.orig.empty() ? juce::String() : s.name;
}

juce::String SpaceWheelProcessor::getSlotInfo (int slot) const
{
    const juce::ScopedLock sl (irLock);
    const auto& s = slots[(size_t) slot];
    if (getSource (slot) >= firstRoom)
        return sourceNames()[getSource (slot)] + " | coded reverb, " + s.report + (s.orig.empty() ? juce::String() : "\n" + s.name + " is still loaded: choose Real IR to hear it");
    if (s.orig.empty())
        return s.status.isNotEmpty() ? s.status : juce::String ("Empty: load or drop a WAV / AIFF / FLAC file here, or choose a coded room");
    juce::String t = s.name + " | " + (s.pathR.isNotEmpty() ? "L+R pair" : s.orig.size() > 1 ? "stereo" : "mono") + ", "
                   + juce::String ((double) s.orig[0].size() / s.rate, 2) + " s, " + juce::String (s.rate / 1000.0, 1) + " kHz";
    if (s.listIndex >= 0) t += " | " + juce::String (s.listIndex + 1) + " of " + juce::String (irList.size()) + " in the folder";
    if (s.fromState) t += " | stored in the session";
    if (s.status.isNotEmpty()) t += " | " + s.status;
    if (s.report.isNotEmpty()) t += "\n" + sourceNames()[getSource (slot)] + ": " + s.report;
    if (s.path.isNotEmpty()) t += "\n" + s.path + (s.pathR.isNotEmpty() ? "\n" + s.pathR : juce::String());
    return t;
}

juce::File SpaceWheelProcessor::getLastIrFolder() const
{
    const juce::ScopedLock sl (irLock);
    if (irFolder.isDirectory()) return irFolder;
    for (const auto& s : slots)
        if (s.path.isNotEmpty() && juce::File (s.path).getParentDirectory().isDirectory()) return juce::File (s.path).getParentDirectory();
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
}

SpaceWheelProcessor::View SpaceWheelProcessor::getView() const
{
    View v;
    v.fromL = vFromL; v.toL = vToL; v.xL = vXL; v.fromR = vFromR; v.toR = vToR; v.xR = vXR; v.step = vStep;
    for (int s = 0; s < numSlots; ++s) { v.gL[(size_t) s] = vGL[(size_t) s]; v.gR[(size_t) s] = vGR[(size_t) s]; }
    return v;
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; std::vector<int> seq; std::vector<int> lens; };

    // values are plain parameter values (choices by index)
    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",          {}, {}, {} },
            { "Slow Orbit",       { { "division", 7 }, { "glide", 85 } }, {}, {} },
            { "Kaleidoscope",     { { "division", 6 }, { "glide", 60 }, { "curve", 2 }, { "spread", 50 } }, {}, {} },
            { "Stereo Chase",     { { "division", 5 }, { "glide", 40 }, { "spread", 100 } }, {}, {} },
            { "Ping-pong Rooms",  { { "mode", 1 }, { "division", 6 }, { "glide", 50 } }, {}, {} },
            { "Random Flicker",   { { "mode", 2 }, { "division", 2 }, { "glide", 15 }, { "curve", 0 }, { "tails", 1 } }, {}, {} },
            { "Drift",            { { "mode", 2 }, { "sync", 0 }, { "rate", 6 }, { "glide", 100 }, { "curve", 2 }, { "spread", 30 } }, {}, {} },
            { "Step Pattern",     { { "mode", 3 }, { "division", 4 }, { "steps", 8 } }, { 0, 2, 1, 4, 3, 0, 2, 4 }, { 2, 1, 1, 2, 4, 2, 1, 1 } },
            { "Manual Morph",     { { "mode", 4 }, { "glide", 100 } }, {}, {} },
        };
        return t;
    }
}

int SpaceWheelProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String SpaceWheelProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void SpaceWheelProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    const auto& p = t[(size_t) index];

    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            const auto& id = r->paramID;
            const bool slotParam = id.length() > 1 && id[0] == 's' && juce::CharacterFunctions::isDigit (id[1]);
            if (! slotParam && id != "mix" && id != "output")
                r->setValueNotifyingHost (r->getDefaultValue());
        }

    auto set = [this] (const juce::String& id, float v)
    {
        if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v));
    };
    for (const auto& kv : p.values) set (kv.first, kv.second);
    for (size_t i = 0; i < p.seq.size(); ++i) set (stepId ((int) i, "slot"), (float) p.seq[i]);
    for (size_t i = 0; i < p.lens.size(); ++i) set (stepId ((int) i, "len"), (float) p.lens[i]);
}

//==============================================================================
juce::AudioProcessorEditor* SpaceWheelProcessor::createEditor() { return new SpaceWheelEditor (*this); }

void SpaceWheelProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr) return;
    xml->deleteAllChildElementsWithTagName ("IRDATA");

    // the impulse responses themselves (lossless, compressed), so the session or preset works without the files
    if (getStoreIrInState())
    {
        const juce::ScopedLock sl (irLock);
        for (int i = 0; i < numSlots; ++i)
        {
            const auto& s = slots[(size_t) i];
            if (s.orig.empty() || s.orig[0].empty()) continue;
            juce::MemoryOutputStream raw;
            {
                juce::GZIPCompressorOutputStream gz (raw, 6);
                for (const auto& ch : s.orig) gz.write (ch.data(), ch.size() * sizeof (float));
            }
            auto* e = xml->createNewChildElement ("IRDATA");
            e->setAttribute ("slot", i + 1);
            e->setAttribute ("rate", s.rate);
            e->setAttribute ("channels", (int) s.orig.size());
            e->setAttribute ("length", (int) s.orig[0].size());
            e->setAttribute ("name", s.name);
            e->setAttribute ("status", s.status);
            e->addTextElement (raw.getMemoryBlock().toBase64Encoding());
        }
    }
    copyXmlToBinary (*xml, dest);
}

void SpaceWheelProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    struct Stored { std::vector<std::vector<float>> data; double rate = 48000.0; juce::String name, status; };
    std::array<Stored, numSlots> stored;
    for (auto* e : xml->getChildWithTagNameIterator ("IRDATA"))
    {
        const int slot = e->getIntAttribute ("slot", 0) - 1;
        if (! juce::isPositiveAndBelow (slot, numSlots)) continue;
        auto& st = stored[(size_t) slot];
        const int ch = juce::jlimit (1, 2, e->getIntAttribute ("channels", 1)), len = e->getIntAttribute ("length", 0);
        juce::MemoryBlock packed;
        if (len > 0 && len <= 20 * 384000 && packed.fromBase64Encoding (e->getAllSubText().trim()))
        {
            juce::MemoryInputStream in (packed, false);
            juce::GZIPDecompressorInputStream gz (in);
            st.data.assign ((size_t) ch, std::vector<float> ((size_t) len));
            bool ok = true;
            for (auto& c : st.data)
                ok = ok && gz.read (c.data(), (int) (c.size() * sizeof (float))) == (int) (c.size() * sizeof (float));
            if (! ok) st.data.clear();
        }
        st.rate = e->getDoubleAttribute ("rate", 48000.0);
        st.name = e->getStringAttribute ("name");
        st.status = e->getStringAttribute ("status");
    }
    xml->deleteAllChildElementsWithTagName ("IRDATA");
    apvts.replaceState (juce::ValueTree::fromXml (*xml));

    {
        const juce::ScopedLock pl (pendingLock);
        pendingFolder = apvts.state.getProperty ("irFolder").toString();
        const juce::ScopedLock sl (irLock);
        for (int i = 0; i < numSlots; ++i)
        {
            auto& s = slots[(size_t) i];
            auto& st = stored[(size_t) i];
            const auto path = apvts.state.getProperty ("irPath" + juce::String (i + 1)).toString();
            const auto pathR = apvts.state.getProperty ("irPathR" + juce::String (i + 1)).toString();
            pendingPath[(size_t) i] = {}; pendingPathR[(size_t) i] = {};
            ++s.version;
            s.path = path; s.pathR = pathR; s.listIndex = -1;
            if (! st.data.empty())
            {
                s.orig = std::move (st.data);
                s.rate = st.rate;
                s.name = st.name.isNotEmpty() ? st.name : juce::File (path).getFileNameWithoutExtension();
                s.status = st.status;
                s.fromState = true;
            }
            else
            {
                s.orig.clear(); s.name = {}; s.status = {}; s.fromState = false;
                if (path.isNotEmpty()) { pendingPath[(size_t) i] = path; pendingPathR[(size_t) i] = pathR; }   // load the file again
            }
        }
    }
    pendingRebuild = true;
    triggerAsyncUpdate();                     // files, folders and the convolvers are handled on the message thread
}

