#include "PluginProcessor.h"
#include "AssetUser.h"
#include "Vst3Find.h"
#include "PluginEditor.h"
#include "pack/PackFormat.h"
#include "bookends/BookendsStrip.h"

namespace
{
// A switch that always reports fully on or fully off. JUCE's own hands back whatever the host set, such as 0.3, which plugin
// checkers count as a fault: the value read back after a saved session is loaded is then not the one that was set.
struct SwitchParam : juce::AudioParameterBool
{
    using juce::AudioParameterBool::AudioParameterBool;
    float getValue() const override { return get() ? 1.0f : 0.0f; }
};
}

juce::AudioProcessorValueTreeState::ParameterLayout WorkshopProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "master", 1 }, "Master",
        juce::NormalisableRange<float> (-24.f, 12.f, 0.1f), 0.f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); })));
    l.add (std::make_unique<SwitchParam> (juce::ParameterID { "bypass", 1 }, "Bypass All", false));
    l.add (std::make_unique<SwitchParam> (juce::ParameterID { "buson", 1 }, "Stereo Bus On", true));

    // which of the two input channels feed the chain
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "inputsel", 1 }, "Input Select",
        juce::StringArray { "Input 1", "Input 2", "Inputs 1+2" }, 2));

    // input noise gate
    l.add (std::make_unique<SwitchParam> (juce::ParameterID { "gate", 1 }, "Gate On", false));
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

    // added last so the parameters before it keep their positions in hosts
    // output dry/wet: 0 % = the dry input only, 100 % = the effected signal only (the default, so older rigs sound the same)
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "mix", 1 }, "Mix",
        juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 100.f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); })
            .withLabel ("%")));
    // silences the output, whatever is loaded; the chain keeps running, so tuners and meters still work
    l.add (std::make_unique<SwitchParam> (juce::ParameterID { "mute", 1 }, "Mute", false));
    return l;
}

WorkshopProcessor::WorkshopProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", umberfield::Bookends::with (createLayout()))
{
    for (int i = 0; i < wslane::kNumLanes; ++i) lanes[(size_t) i].setDefaults (i == 0);
    getRigFolder();                               // make sure Documents/The Workshop exists
    getAssetFolder ("ir");                        // and the IR / NAM library folders in AppData
    getAssetFolder ("nam");

    formats.addFormat (new juce::VST3PluginFormat());
    if (auto xml = juce::XmlDocument::parse (pluginListFile()))
        knownPlugins.recreateFromXml (*xml);

    // If the program died while a plugin was loading, that plugin is the likely culprit: drop it.
    const auto marker = loadingMarker();
    if (marker.existsAsFile())
    {
        const auto path = marker.loadFileAsString().trim();
        marker.deleteFile();
        if (path.isNotEmpty())
        {
            addToBlacklist (path);
            for (auto& t : knownPlugins.getTypes())
                if (t.fileOrIdentifier == path) knownPlugins.removeType (t);
            savePluginList();
            status = "A plugin stopped the program last time and was dropped from the list: " + juce::File (path).getFileNameWithoutExtension();
        }
    }
}

WorkshopProcessor::~WorkshopProcessor()
{
    scanCancel = true;
    lifeToken.reset();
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
    bookends.prepare (sampleRate);
    gate.prepare (sampleRate);
    masterSm.reset (sampleRate, 0.05);
    masterSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master")->load()));
    muteSm.reset (sampleRate, 0.02);
    muteSm.setCurrentAndTargetValue (apvts.getRawParameterValue ("mute")->load() > 0.5f ? 0.0f : 1.0f);
    mixSm.reset (sampleRate, 0.05);
    mixSm.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);

    // room for up to two seconds of latency (Quiet On The Set alone is about 43 ms)
    dryRing.setSize (2, juce::nextPowerOfTwo ((int) (sampleRate * 2.0) + block), false, true, false);
    dryRing.clear();
    dryBlock.setSize (2, block, false, true, false);
    dryWrite = 0; dryLate = 0.0f;

    {
        const juce::ScopedLock el (editLock), sl (lock);
        scratch.setSize (2, block, false, true, false);
        laneBuffers.setSize (2 * wslane::kNumLanes, block, false, true, false);
        for (int i = 0; i < wslane::kNumLanes; ++i) laneMemory[(size_t) i].prepare();
        busAlignL.prepare();
        busAlignR.prepare();
        for (auto& chain : slots)
            for (auto& s : chain)
            {
                // A hosted VST3 has to be let go first. Without this JUCE sees the new size set on the next line, takes the plugin
                // for already prepared and leaves it as it was; blocks bigger than its buffers then write past them and crash the host.
                if (s->isVst3) s->proc->releaseResources();
                s->proc->setPlayConfigDetails (s->mono ? 1 : 2, s->mono ? 1 : 2, sr, block);
                s->proc->prepareToPlay (sr, block);
                s->hold.prepare();
                s->align.prepare();
                s->lastSide = -1;
                s->sleeper.prepared();
            }
    }
    wasWire = false;
    updateLatency();
}

int WorkshopProcessor::chainLatency (int chain, bool activeOnly) const
{
    int total = 0;
    for (auto& s : slots[chain])
        if (s->proc != nullptr && ! (activeOnly && s->bypass.load())) total += s->proc->getLatencySamples();
    return total;
}

namespace
{
    // what the lanes hold, for wslane::plan (either lock held)
    template <typename Slots, typename Lanes, typename LatencyFn>
    void laneStates (const Slots& slots, const Lanes& lanes, LatencyFn&& latency, wslane::LaneState* out)
    {
        for (int i = 0; i < wslane::kNumLanes; ++i)
        {
            const int c = WorkshopProcessor::laneChain (i);
            out[i].numSlots = (int) slots[c].size();
            out[i].latencyAll = latency (c, false);
            out[i].latencyActive = latency (c, true);
            out[i].mute = lanes[(size_t) i].mute.load();
            out[i].solo = lanes[(size_t) i].solo.load();
            out[i].mixMute = lanes[(size_t) i].mixMute.load();
        }
    }
}

void WorkshopProcessor::updateLatency()
{
    int total = 0;
    {
        const juce::ScopedLock sl (editLock);
        wslane::LaneState st[wslane::kNumLanes];
        laneStates (slots, lanes, [this] (int c, bool a) { return chainLatency (c, a); }, st);
        wslane::Mix mix[wslane::kNumLanes];
        for (int i = 0; i < wslane::kNumLanes; ++i) mix[i] = lanes[(size_t) i].mix();
        total = wslane::plan (st, mix).latency + chainLatency (kBusChain, false);    // the most latent path, then the bus
    }
    setLatencySamples (total);
}

void WorkshopProcessor::runEffect (Slot& s, juce::AudioBuffer<float>& b)
{
    const int n = b.getNumSamples();
    auto silent = [&b, n] { return wssleep::silent (b.getReadPointer (0), n) && wssleep::silent (b.getReadPointer (1), n); };
    if (! s.isVst3 && s.sleeper.skip (silent(), s.poke.hit.exchange (false), sr)) { b.clear(); return; }

    emptyMidi.clear();
    if (s.mono)                               // hosted plugin that only runs on one channel
    {
        float* p[1] = { b.getWritePointer (0) };
        juce::AudioBuffer<float> one (p, 1, n);
        s.proc->processBlock (one, emptyMidi);
        b.copyFrom (1, 0, b, 0, 0, n);
    }
    else
        s.proc->processBlock (b, emptyMidi);
    if (! s.isVst3) s.sleeper.ran (silent(), n);
}

void WorkshopProcessor::processSlot (Slot& s, juce::AudioBuffer<float>& b)
{
    processSlotRouting (s, b);

    // manual time align and polarity, on the side(s) the slot writes
    const int delay = wsroute::alignSamples (s.alignMs.load(), sr);
    const float sign = s.invert.load() ? -1.0f : 1.0f;
    if (s.align.idle (delay, sign)) return;
    const int side = s.side.load();
    s.align.process (b.getWritePointer (0), b.getWritePointer (1), b.getNumSamples(), delay, sign,
                     side != wsroute::rightOnly, side != wsroute::leftOnly);
}

void WorkshopProcessor::processSlotRouting (Slot& s, juce::AudioBuffer<float>& b)
{
    const int n = b.getNumSamples();
    const int side = juce::jlimit (0, wsroute::kNumSides - 1, s.side.load());
    if (side != s.lastSide)                       // switching side: forget what the hold line held for the old side
    {
        s.hold.reset();
        s.lastGains = {};
        s.lastSide = side;
    }

    float* L = b.getWritePointer (0);
    float* R = b.getWritePointer (1);

    if (side == wsroute::stereo)
    {
        runEffect (s, b);
        const auto g = wsroute::balanceGains (s.pan.load());
        if (g.l != 1.0f || g.r != 1.0f || s.lastGains.l != 1.0f || s.lastGains.r != 1.0f)   // centred: audio untouched
            wsroute::applyRamp (L, R, n, s.lastGains, g);
        s.lastGains = g;
        return;
    }

    if (scratch.getNumSamples() < n || scratch.getNumChannels() < 2) { runEffect (s, b); return; }   // not prepared

    // the slot's input: one side on both of its channels, or the mono sum
    float* a = scratch.getWritePointer (0);
    float* c = scratch.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float x = side == wsroute::leftOnly ? L[i] : side == wsroute::rightOnly ? R[i] : 0.5f * (L[i] + R[i]);
        a[i] = x;
        c[i] = x;
    }
    float* sp[2] = { a, c };
    juce::AudioBuffer<float> sb (sp, 2, n);
    runEffect (s, sb);
    for (int i = 0; i < n; ++i) a[i] = 0.5f * (a[i] + c[i]);   // its output, as one channel

    const int latency = s.proc->getLatencySamples();
    if (side == wsroute::leftOnly)
    {
        juce::FloatVectorOperations::copy (L, a, n);
        s.hold.process (R, n, latency);           // the right side waits for the left, so an L/R pair stays in time
    }
    else if (side == wsroute::rightOnly)
    {
        juce::FloatVectorOperations::copy (R, a, n);
        s.hold.process (L, n, latency);
    }
    else
    {
        juce::FloatVectorOperations::copy (L, a, n);
        juce::FloatVectorOperations::copy (R, a, n);
        const auto g = wsroute::panGains (s.pan.load());
        wsroute::applyRamp (L, R, n, s.lastGains, g);
        s.lastGains = g;
    }
}

void WorkshopProcessor::runChain (int chain, juce::AudioBuffer<float>& b, juce::AudioPlayHead* host)
{
    for (auto& s : slots[chain])
    {
        if (s->bypass.load()) continue;
        s->proc->setPlayHead (host);              // the tremolo's tempo sync (and hosted plugins) need the host's tempo
        processSlot (*s, b);
    }
}

bool WorkshopProcessor::runChains (juce::AudioBuffer<float>& b)
{
    const juce::ScopedTryLock tl (lock);
    if (! tl.isLocked()) return false;            // a chain is being edited: pass the audio through for this block

    const int n = b.getNumSamples();
    if (laneBuffers.getNumSamples() < n || laneBuffers.getNumChannels() < 2 * wslane::kNumLanes) return false;   // not prepared
    auto* host = getPlayHead();

    // the lanes: each fed from the input, run on its own, delay-compensated and mixed
    wslane::LaneState st[wslane::kNumLanes];
    laneStates (slots, lanes, [this] (int c, bool a) { return chainLatency (c, a); }, st);
    wslane::Mix mix[wslane::kNumLanes];
    float* laneL[wslane::kNumLanes];
    float* laneR[wslane::kNumLanes];
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        mix[i] = lanes[(size_t) i].mix();
        mix[i].alignSamples = wsroute::alignSamples (lanes[(size_t) i].alignMs.load(), sr);
        laneL[i] = laneBuffers.getWritePointer (2 * i);
        laneR[i] = laneBuffers.getWritePointer (2 * i + 1);
    }
    const auto plan = wslane::plan (st, mix);
    wslane::process (plan, mix, laneMemory.get(), b.getWritePointer (0), b.getWritePointer (1), n, laneL, laneR,
                     [this, host] (int lane, float* l, float* r, int len)
                     {
                         float* p[2] = { l, r };
                         juce::AudioBuffer<float> lb (p, 2, len);
                         runChain (laneChain (lane), lb, host);
                     });
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        auto& m = laneMemory[(size_t) i];
        auto& ln = lanes[(size_t) i];
        ln.peak.store (juce::jmax (ln.peak.load(), m.peak));
        m.peak = 0.0f;
        ln.correlation.store (m.correlation());
        ln.hasRest.store (m.hasRest);
    }

    // the stereo bus, kept at the same latency whether its effects run or not
    const bool busOn = apvts.getRawParameterValue ("buson")->load() > 0.5f;
    const int busAll = chainLatency (kBusChain, false);
    if (busOn) runChain (kBusChain, b, host);
    const int busDelay = busAll - (busOn ? chainLatency (kBusChain, true) : 0);
    busAlignL.process (b.getWritePointer (0), n, busDelay);
    busAlignR.process (b.getWritePointer (1), n, busDelay);
    return true;
}

void WorkshopProcessor::delayDry (float* const* in, int n, int delaySamples, bool bookended)
{
    // Bookends holds the sound back by about one sample and doesn't report it. The dry waits for it too, or the blend would lose treble.
    const float glide = (bookended ? 1.0f : -1.0f) / (float) (0.03 * sr);
    const int size = dryRing.getNumSamples();
    const int mask = size - 1;
    const int d = juce::jlimit (0, size - 1, delaySamples);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* ring = dryRing.getWritePointer (ch);
        auto* out = dryBlock.getWritePointer (ch);
        const float* x = in[ch];
        int w = dryWrite;
        float late = dryLate;
        for (int i = 0; i < n; ++i)
        {
            ring[w] = x[i];
            const float now = ring[(w - d) & mask];
            late = juce::jlimit (0.0f, 1.0f, late + glide);
            out[i] = late <= 0.0f ? now : now + late * (ring[(w - d - 1) & mask] - now);
            w = (w + 1) & mask;
        }
    }
    dryLate = juce::jlimit (0.0f, 1.0f, dryLate + glide * (float) n);
    dryWrite = (dryWrite + n) & mask;
}

bool WorkshopProcessor::isWire()
{
    if (muteSm.isSmoothing() || muteSm.getTargetValue() != 1.0f) return false;
    if (masterSm.isSmoothing() || masterSm.getTargetValue() != 1.0f || mixSm.isSmoothing() || mixSm.getTargetValue() < 1.0f) return false;
    const juce::ScopedTryLock tl (lock);
    if (! tl.isLocked()) return false;
    for (auto& chain : slots) if (! chain.empty()) return false;
    for (int i = 0; i < wslane::kNumLanes; ++i)
        if (lanes[(size_t) i].out.load() == wslane::outMix) return false;
    // with nothing loaded only lane A plays, straight from the input: is it untouched?
    const auto& a = lanes[0];
    const auto last = laneMemory[0].last;                           // its gain has got there too
    return a.input.load() == wslane::both && (a.from.load() & wslane::kFromInput) != 0 && a.levelDb.load() == 0.0f && a.pan.load() == 0.0f
        && a.cableMode[0].load() == wslane::both && a.mixMode.load() == wslane::both && a.mixLevelDb.load() == 0.0f && a.mixPan.load() == 0.0f
        && ! a.mixMute.load() && ! a.mute.load() && ! a.invert.load() && a.alignMs.load() == 0.0f && a.out.load() == wslane::outAuto
        && (laneMemory[0].fresh || (last.l == 1.0f && last.r == 1.0f && laneMemory[0].lastMix.l == 1.0f && laneMemory[0].lastMix.r == 1.0f));
}

void WorkshopProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int total = buffer.getNumSamples();
    if (total == 0 || buffer.getNumChannels() < 2) return;      // layouts are stereo out only; nothing sensible to do otherwise

    runRack (buffer);

    // the output meters show what leaves, so they are read behind Bookends
    const auto l = buffer.findMinMax (0, 0, total), r = buffer.findMinMax (1, 0, total);
    peakL.store (juce::jmax (-l.getStart(), l.getEnd(), peakL.load()));
    peakR.store (juce::jmax (-r.getStart(), r.getEnd(), peakR.load()));
}

void WorkshopProcessor::runRack (juce::AudioBuffer<float>& buffer)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    inPeak1.store (juce::jmax (inPeak1.load(), buffer.getMagnitude (0, 0, total)));
    inPeak2.store (getTotalNumInputChannels() == 1 ? 0.0f : juce::jmax (inPeak2.load(), buffer.getMagnitude (1, 0, total)));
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
    muteSm.setTargetValue (apvts.getRawParameterValue ("mute")->load() > 0.5f ? 0.0f : 1.0f);
    mixSm.setTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    const bool dryReady = dryRing.getNumSamples() > 0 && dryBlock.getNumSamples() >= juce::jmin (block, total);
    const int latency = getLatencySamples();

    // An empty Workshop is a wire. Modular DAW has one on every channel, so it must cost next to nothing.
    if (! bypassAll && isWire())
    {
        wasWire = true;
        {
            const auto bookended = bookends.around (buffer);
            if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, total);     // on a mono input the booster plays one side
        }
        const auto l = buffer.findMinMax (0, 0, total), r = buffer.findMinMax (1, 0, total);
        const float pl = juce::jmax (-l.getStart(), l.getEnd()), pr = juce::jmax (-r.getStart(), r.getEnd());
        lanes[0].peak.store (juce::jmax (lanes[0].peak.load(), pl, pr));
        return;
    }
    if (wasWire)                                  // the lines below were not fed meanwhile
    {
        wasWire = false;
        dryRing.clear();
        dryLate = 0.0f;
        auto& m = laneMemory[0];
        m.alignL.reset(); m.alignR.reset();
        m.last = m.lastSend = m.lastMix = { 1.0f, 1.0f };     // so a level that moves now ramps from where it was
        m.fresh = false;
        busAlignL.reset(); busAlignR.reset();
    }

    // Effects are prepared for blocks up to 'block' samples: hand them nothing larger.
    float* ptr[2] = { buffer.getWritePointer (0), buffer.getWritePointer (1) };
    for (int start = 0; start < total; start += block)
    {
        const int n = juce::jmin (block, total - start);
        float* p[2] = { ptr[0] + start, ptr[1] + start };
        juce::AudioBuffer<float> sub (p, 2, n);
        // the dry is taken here, ahead of the Bookends, and always fed, so it is ready the moment the blend comes down
        const bool bookendsOn = ! bypassAll && apvts.getRawParameterValue (umberfield::Bookends::switchId)->load() > 0.5f;
        if (dryReady) delayDry (p, n, latency, bookendsOn);

        bool ran = false;
        auto level = masterSm; auto muted = muteSm;    // Master and Mute over this stretch, once more for the dry
        {
            const auto bookended = bookends.around (sub);
            if (getTotalNumInputChannels() == 1) sub.copyFrom (1, 0, sub, 0, 0, n);
            ran = ! bypassAll && runChains (sub);
            for (int i = 0; i < n; ++i)
            {
                const float g = masterSm.getNextValue() * muteSm.getNextValue();
                p[0][i] *= g; p[1][i] *= g;
            }
        }

        // Dry / wet, behind everything. Skipped at 100 % (bit for bit as before), and when the chains did not run (bypass all, or
        // a chain being edited), since the input is passing straight through and has nothing to blend with.
        if (! ran || ! dryReady)
        {
            mixSm.skip (n);
            continue;
        }
        if (! mixSm.isSmoothing() && mixSm.getTargetValue() >= 1.0f) continue;
        const float* dl = dryBlock.getReadPointer (0);
        const float* dr = dryBlock.getReadPointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float m = mixSm.getNextValue(), g = level.getNextValue() * muted.getNextValue();      // the dry follows Master too
            p[0][i] = dl[i] * g + m * (p[0][i] - dl[i] * g);
            p[1][i] = dr[i] * g + m * (p[1][i] - dr[i] * g);
        }
    }
}

//==============================================================================
// folders

juce::File WorkshopProcessor::getRigFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("The Workshop");
    if (! dir.isDirectory()) dir.createDirectory();
    return dir;
}

juce::File WorkshopProcessor::getDataFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("The Workshop");
    if (! dir.isDirectory()) dir.createDirectory();
    return dir;
}

juce::File WorkshopProcessor::getAssetFolder (const juce::String& kind)
{
    auto dir = getDataFolder().getChildFile (kind == "nam" ? "NAMs" : "IRs");
    if (! dir.isDirectory()) dir.createDirectory();
    return dir;
}

juce::File WorkshopProcessor::pluginDataFolder() const
{
    auto dir = getDataFolder().getChildFile ("VST3 Scan");
    if (! dir.isDirectory()) dir.createDirectory();
    return dir;
}

juce::Array<juce::File> WorkshopProcessor::listRigs() const
{
    // rigs in the folder itself first, then the ones in sub-folders (installed packs), each group by name
    const auto root = getRigFolder();
    auto files = root.findChildFiles (juce::File::findFiles, true, "*.wrig");
    std::sort (files.begin(), files.end(), [root] (const juce::File& a, const juce::File& b)
               {
                   const bool ta = a.getParentDirectory() == root, tb = b.getParentDirectory() == root;
                   if (ta != tb) return ta;
                   return a.getRelativePathFrom (root).compareNatural (b.getRelativePathFrom (root)) < 0;
               });
    return files;
}

// Copies a loaded IR / NAM model into the library folder (unless it is already there) and returns the library copy.
juce::File WorkshopProcessor::importAsset (const juce::String& kind, const juce::File& source) const
{
    const auto folder = getAssetFolder (kind);
    if (source.getParentDirectory() == folder) return source;

    auto dest = folder.getChildFile (source.getFileName());
    for (int n = 2; dest.existsAsFile() && dest.getSize() != source.getSize() && n < 1000; ++n)
        dest = folder.getChildFile (source.getFileNameWithoutExtension() + " (" + juce::String (n) + ")" + source.getFileExtension());

    if (! dest.existsAsFile() && ! source.copyFileTo (dest)) return source;       // could not copy: keep using the original
    return dest;
}

// After a slot has been built from saved state: use the library copy of its IR / model (restoring it from the rig file if needed).
void WorkshopProcessor::restoreAsset (Slot& slot, const juce::XmlElement& e, const juce::XmlElement& root)
{
    auto* user = dynamic_cast<AssetUser*> (slot.proc.get());
    const auto name = e.getStringAttribute ("asset");
    if (user == nullptr || name.isEmpty()) return;

    const juce::String kind (user->assetKind());
    auto file = getAssetFolder (kind).getChildFile (wspack::safeFileName (name));

    // A rig file carries its own copy. Use the library file only if it is the same; if another file with that name is in the
    // library (for example from someone else's pack), the rig's copy is stored beside it as "name (2)" and that one is used.
    for (auto* a : root.getChildWithTagNameIterator ("Asset"))
        if (a->getStringAttribute ("name") == name && a->getStringAttribute ("kind") == kind)
        {
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding (a->getStringAttribute ("data")) && mb.getSize() > 0)
            {
                bool wrote = false;
                const auto placed = wspack::placeAsset (getAssetFolder (kind), file.getFileName(), mb, wrote);
                if (placed != juce::File()) file = placed;
            }
            break;
        }
    if (file.existsAsFile()) user->loadAssetFile (file);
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
    s->proc->addListener (&s->poke);
    s->bypass = bypassed;
    s->hold.prepare();
    s->align.prepare();
    s->proc->setPlayConfigDetails (2, 2, sr, block);
    s->proc->prepareToPlay (sr, block);
    return s;
}

std::unique_ptr<WorkshopProcessor::Slot> WorkshopProcessor::makeVst3Slot (std::unique_ptr<juce::AudioPluginInstance> inst,
                                                                          const juce::PluginDescription& d,
                                                                          const juce::String* base64State, bool bypassed,
                                                                          juce::String& error)
{
    if (inst == nullptr) { error = "The plugin could not be created"; return nullptr; }

    // run it as stereo in / stereo out; plugins that only do one channel run in mono and are copied to both sides
    auto layout = inst->getBusesLayout();
    bool mono = false;
    auto tryLayout = [&] (const juce::AudioChannelSet& set)
    {
        auto l = layout;
        if (l.inputBuses.size() > 0)  l.getChannelSet (true, 0)  = set;
        if (l.outputBuses.size() > 0) l.getChannelSet (false, 0) = set;
        if (inst->checkBusesLayoutSupported (l) && inst->setBusesLayout (l)) return true;
        return false;
    };
    if (! tryLayout (juce::AudioChannelSet::stereo()))
    {
        if (tryLayout (juce::AudioChannelSet::mono())) mono = true;
        else { error = d.name + " does not support a stereo or mono layout"; return nullptr; }
    }

    if (base64State != nullptr && base64State->isNotEmpty())
    {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (*base64State) && mb.getSize() > 0)
            inst->setStateInformation (mb.getData(), (int) mb.getSize());
    }

    auto s = std::make_unique<Slot>();
    s->isVst3 = true;
    s->desc = d;
    s->mono = mono;
    s->bypass = bypassed;
    s->hold.prepare();
    s->align.prepare();
    inst->setPlayConfigDetails (mono ? 1 : 2, mono ? 1 : 2, sr, block);
    inst->prepareToPlay (sr, block);
    s->proc = std::move (inst);
    return s;
}

int WorkshopProcessor::addEffect (int chain, EffectType t)
{
    chain = juce::jlimit (0, kNumChains - 1, chain);
    if (getNumSlots (chain) >= kMaxSlots) return -1;
    auto s = makeSlot (t, nullptr, false);       // built and prepared outside the lock
    if (s == nullptr) return -1;

    int index;
    {
        const juce::ScopedLock el (editLock), sl (lock);
        slots[chain].push_back (std::move (s));
        index = (int) slots[chain].size() - 1;
    }
    updateLatency();
    sendChangeMessage();
    return index;
}

void WorkshopProcessor::addVst3 (int chain, const juce::PluginDescription& d, std::function<void (juce::String)> done,
                                 const juce::String& base64State, int side, float pan, bool bypassed)
{
    chain = juce::jlimit (0, kNumChains - 1, chain);
    if (getNumSlots (chain) >= kMaxSlots) { done ("That chain is full"); return; }

    struct Token { std::atomic<bool> finished { false }, abandoned { false }; };
    auto token = std::make_shared<Token>();
    std::weak_ptr<int> life (lifeToken);

    loadingMarker().replaceWithText (d.fileOrIdentifier);        // dead-man marker: removed again once the load ends
    formats.createPluginInstanceAsync (d, sr, block,
        [this, life, token, d, chain, done, base64State, side, pan, bypassed] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
        {
            if (life.expired() || token->abandoned) return;      // too late: the instance is simply discarded
            token->finished = true;

            auto now = d;
            auto problem = err;
            juce::VST3PluginFormat vst3;
            if (inst == nullptr && wsvst3find::describeAgain (now, vst3)) inst = formats.createPluginInstance (now, sr, block, problem);
            loadingMarker().deleteFile();

            if (inst == nullptr) { done (problem.isNotEmpty() ? problem : "Could not load " + d.name); return; }
            auto s = makeVst3Slot (std::move (inst), now, base64State.isNotEmpty() ? &base64State : nullptr, bypassed, problem);
            if (s == nullptr) { done (problem); return; }
            s->side = juce::jlimit (0, wsroute::kNumSides - 1, side);
            s->pan = juce::jlimit (-1.0f, 1.0f, pan);

            int index;
            {
                const juce::ScopedLock el (editLock), sl (lock);
                slots[chain].push_back (std::move (s));
                index = (int) slots[chain].size() - 1;
            }
            updateLatency();
            selectedChain = chain;
            selectedSlot = index;
            sendChangeMessage();
            done ({});
        });

    juce::Timer::callAfterDelay (kLoadTimeoutMs, [this, life, token, d, done]
    {
        if (life.expired() || token->finished) return;
        token->abandoned = true;                                  // if it ever finishes, the instance is thrown away
        loadingMarker().deleteFile();
        dropPlugin (d);
        done (d.name + " did not load within 60 seconds and was dropped from the list");
    });
}

void WorkshopProcessor::removeSlot (int chain, int index)
{
    std::unique_ptr<Slot> dead;
    {
        const juce::ScopedLock el (editLock), sl (lock);
        if (! juce::isPositiveAndBelow (chain, kNumChains) || ! juce::isPositiveAndBelow (index, (int) slots[chain].size())) return;
        dead = std::move (slots[chain][(size_t) index]);
        slots[chain].erase (slots[chain].begin() + index);
    }
    dead.reset();                                // destroyed outside the lock (the editor must already be closed)
    updateLatency();
    sendChangeMessage();
}

void WorkshopProcessor::moveSlot (int chain, int from, int to)
{
    {
        const juce::ScopedLock el (editLock), sl (lock);
        if (! juce::isPositiveAndBelow (chain, kNumChains)) return;
        auto& v = slots[chain];
        const int n = (int) v.size();
        if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
        auto s = std::move (v[(size_t) from]);
        v.erase (v.begin() + from);
        v.insert (v.begin() + to, std::move (s));
    }
    sendChangeMessage();
}

bool WorkshopProcessor::moveSlotTo (int fromChain, int from, int toChain, int toIndex)
{
    if (fromChain == toChain)
    {
        const int n = getNumSlots (fromChain);
        moveSlot (fromChain, from, toIndex < 0 ? n - 1 : juce::jmin (toIndex, n - 1));
        return true;
    }
    {
        const juce::ScopedLock el (editLock), sl (lock);
        if (! juce::isPositiveAndBelow (fromChain, kNumChains) || ! juce::isPositiveAndBelow (toChain, kNumChains)) return false;
        auto& src = slots[fromChain];
        auto& dst = slots[toChain];
        if (! juce::isPositiveAndBelow (from, (int) src.size()) || (int) dst.size() >= kMaxSlots) return false;
        auto s = std::move (src[(size_t) from]);
        src.erase (src.begin() + from);
        s->hold.reset();                          // it hears a different signal now
        s->align.reset();
        s->lastSide = -1;
        s->proc->reset();
        const int at = toIndex < 0 ? (int) dst.size() : juce::jlimit (0, (int) dst.size(), toIndex);
        dst.insert (dst.begin() + at, std::move (s));
    }
    updateLatency();
    sendChangeMessage();
    return true;
}

void WorkshopProcessor::copySlotTo (int fromChain, int from, int toChain, std::function<void (juce::String)> done)
{
    auto* src = getSlot (fromChain, from);
    if (src == nullptr || ! juce::isPositiveAndBelow (toChain, kNumChains)) { done ("Nothing to copy"); return; }
    if (getNumSlots (toChain) >= kMaxSlots) { done (chainName (toChain) + " is full"); return; }

    juce::MemoryBlock mb;
    src->proc->getStateInformation (mb);
    const auto state = mb.toBase64Encoding();
    const int side = src->side.load();
    const float pan = src->pan.load();
    const bool byp = src->bypass.load();
    const bool inv = src->invert.load();
    const float alignMs = src->alignMs.load();

    if (src->isVst3)
    {
        addVst3 (toChain, src->desc, [this, toChain, inv, alignMs, done = std::move (done)] (juce::String err)
        {
            if (err.isEmpty())                   // the copy is the chain's last slot
                if (auto* c = getSlot (toChain, getNumSlots (toChain) - 1)) { c->invert = inv; c->alignMs = alignMs; }
            done (err);
        }, state, side, pan, byp);
        return;
    }

    auto s = makeSlot (src->type, &state, byp);
    if (s == nullptr) { done ("Could not copy " + src->name()); return; }
    if (auto* from = dynamic_cast<AssetUser*> (src->proc.get()))        // the same IR / NAM model
        if (auto* to = dynamic_cast<AssetUser*> (s->proc.get()))
            if (from->getAssetFile().existsAsFile() && to->getAssetFile() != from->getAssetFile())
                to->loadAssetFile (from->getAssetFile());
    s->side = side;
    s->pan = pan;
    s->invert = inv;
    s->alignMs = alignMs;
    int index;
    {
        const juce::ScopedLock el (editLock), sl (lock);
        slots[toChain].push_back (std::move (s));
        index = (int) slots[toChain].size() - 1;
    }
    updateLatency();
    selectedChain = toChain;
    selectedSlot = index;
    sendChangeMessage();
    done ({});
}

void WorkshopProcessor::setSlotBypass (int chain, int index, bool bypassed)
{
    if (auto* s = getSlot (chain, index)) s->bypass = bypassed;
}

void WorkshopProcessor::setSlotSide (int chain, int index, int side)
{
    if (auto* s = getSlot (chain, index)) s->side = juce::jlimit (0, wsroute::kNumSides - 1, side);
}

void WorkshopProcessor::setSlotInvert (int chain, int index, bool inverted)
{
    if (auto* s = getSlot (chain, index)) s->invert = inverted;
}

void WorkshopProcessor::setSlotAlign (int chain, int index, float ms)
{
    if (auto* s = getSlot (chain, index)) s->alignMs = juce::jlimit (0.0f, wsroute::kMaxAlignMs, ms);
}

void WorkshopProcessor::setSlotPan (int chain, int index, float pan)
{
    if (auto* s = getSlot (chain, index)) s->pan = juce::jlimit (-1.0f, 1.0f, pan);
}

int WorkshopProcessor::getNumSlots (int chain) const
{
    const juce::ScopedLock sl (editLock);
    return juce::isPositiveAndBelow (chain, kNumChains) ? (int) slots[chain].size() : 0;
}

WorkshopProcessor::Slot* WorkshopProcessor::getSlot (int chain, int index) const
{
    const juce::ScopedLock sl (editLock);
    if (! juce::isPositiveAndBelow (chain, kNumChains)) return nullptr;
    return juce::isPositiveAndBelow (index, (int) slots[chain].size()) ? slots[chain][(size_t) index].get() : nullptr;
}

juce::AudioProcessor* WorkshopProcessor::getSlotProcessor (int chain, int index) const
{
    if (auto* s = getSlot (chain, index)) return s->proc.get();
    return nullptr;
}

//==============================================================================
// VST3 scanning. Each plugin file is examined by a helper program (TheWorkshopScanner) so a plugin that crashes or hangs
// cannot take this program down; after 60 seconds the helper is killed and the plugin is dropped.

namespace
{
    juce::File findScannerExe()
    {
       #if JUCE_WINDOWS
        const juce::String exeName ("TheWorkshopScanner.exe");
       #else
        const juce::String exeName ("TheWorkshopScanner");
       #endif
        juce::Array<juce::File> candidates;
        candidates.add (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (exeName));
        // where the installers put it, for the plugin running inside a DAW
       #if JUCE_WINDOWS
        const auto programs = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory);
        candidates.add (programs.getChildFile ("Umberfield Audio").getChildFile ("The Workshop").getChildFile (exeName));
        candidates.add (programs.getChildFile ("uFx Audio").getChildFile ("The Workshop").getChildFile (exeName));
        candidates.add (programs.getChildFile ("The Workshop").getChildFile (exeName));
       #elif JUCE_MAC
        candidates.add (juce::File ("/Applications/Umberfield Audio/The Workshop.app/Contents/MacOS").getChildFile (exeName));
        candidates.add (juce::File ("/Applications/uFx Audio/The Workshop.app/Contents/MacOS").getChildFile (exeName));
       #else
        candidates.add (juce::File ("~/.local/share/Umberfield Audio/The Workshop").getChildFile (exeName));
        candidates.add (juce::File ("~/.local/share/uFx Audio/The Workshop").getChildFile (exeName));
       #endif
        candidates.add (juce::File::getSpecialLocation (juce::File::currentApplicationFile).getSiblingFile (exeName));
        for (auto& f : candidates)
            if (f.existsAsFile()) return f;
        return {};
    }
}

juce::File WorkshopProcessor::findPackInstallerExe()
{
   #if JUCE_WINDOWS
    const juce::String exeName ("TheWorkshopPackInstaller.exe");
    juce::Array<juce::File> candidates;
    candidates.add (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (exeName));
    const auto programs = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory);
    candidates.add (programs.getChildFile ("Umberfield Audio").getChildFile ("The Workshop").getChildFile (exeName));
    candidates.add (programs.getChildFile ("uFx Audio").getChildFile ("The Workshop").getChildFile (exeName));
    candidates.add (programs.getChildFile ("The Workshop").getChildFile (exeName));
    candidates.add (juce::File::getSpecialLocation (juce::File::currentApplicationFile).getSiblingFile (exeName));
    for (auto& f : candidates)
        if (f.existsAsFile()) return f;
   #endif
    return {};                                    // self-extracting installers are made on Windows only
}

void WorkshopProcessor::addToBlacklist (const juce::String& path)
{
    juce::StringArray list;
    blacklistFile().readLines (list);
    list.removeEmptyStrings();
    if (list.addIfNotAlreadyThere (path)) blacklistFile().replaceWithText (list.joinIntoString ("\n"));
}

void WorkshopProcessor::savePluginList()
{
    if (auto xml = knownPlugins.createXml()) xml->writeTo (pluginListFile());
}

void WorkshopProcessor::dropPlugin (const juce::PluginDescription& d)
{
    addToBlacklist (d.fileOrIdentifier);
    knownPlugins.removeType (d);
    savePluginList();
}

void WorkshopProcessor::scanForVst3()
{
    if (scanning.exchange (true)) return;
    scanCancel = false;
    scanDone = 0; scanTotal = 0; lastScanSkipped = 0;

    juce::VST3PluginFormat fmt;
    const auto paths = fmt.getDefaultLocationsToSearch();
    const auto scanner = findScannerExe();

    juce::StringArray blacklist;
    blacklistFile().readLines (blacklist);
    blacklist.removeEmptyStrings();

    auto files = fmt.searchPathsForPlugins (paths, true, false);
    for (int i = files.size(); --i >= 0;)                         // never load this program into itself
        if (juce::File (files[i]).getFileNameWithoutExtension() == "The Workshop") files.remove (i);
    scanTotal = files.size();

    if (! scanner.existsAsFile())
    {
        // Helper missing: fall back to scanning inside this process (no 60 second limit, and a crashing plugin could take us down).
        for (auto& path : files)
        {
            if (scanCancel) break;
            ++scanDone;
            if (blacklist.contains (path) || knownPlugins.isListingUpToDate (path, fmt)) continue;
            { const juce::ScopedLock sl (statusLock); scanCurrent = juce::File (path).getFileNameWithoutExtension(); }
            juce::OwnedArray<juce::PluginDescription> found;
            knownPlugins.scanAndAddFile (path, true, found, fmt);
        }
    }
    else
    {
        const auto outFile = pluginDataFolder().getChildFile ("scan-result.xml");
        for (auto& path : files)
        {
            if (scanCancel) break;
            ++scanDone;
            if (blacklist.contains (path)) { ++lastScanSkipped; continue; }
            if (knownPlugins.isListingUpToDate (path, fmt)) continue;
            { const juce::ScopedLock sl (statusLock); scanCurrent = juce::File (path).getFileNameWithoutExtension(); }

            outFile.deleteFile();
            juce::ChildProcess child;
            const auto cmd = scanner.getFullPathName().quoted() + " " + path.quoted() + " " + outFile.getFullPathName().quoted();
            const bool finished = child.start (cmd) && child.waitForProcessToFinish (kLoadTimeoutMs);

            if (! finished || child.getExitCode() != 0 || ! outFile.existsAsFile())   // hung for 60 seconds, crashed or could not start
            {
                if (! finished) child.kill();
                blacklist.addIfNotAlreadyThere (path);
                ++lastScanSkipped;
                continue;
            }
            if (auto xml = juce::XmlDocument::parse (outFile))
                for (auto* e : xml->getChildIterator())
                {
                    juce::PluginDescription d;
                    if (d.loadFromXml (*e)) knownPlugins.addType (d);
                }
        }
        outFile.deleteFile();
        blacklistFile().replaceWithText (blacklist.joinIntoString ("\n"));
    }

    savePluginList();
    { const juce::ScopedLock sl (statusLock); scanCurrent = {}; }
    scanning = false;
}

//==============================================================================
std::unique_ptr<juce::XmlElement> WorkshopProcessor::buildStateXml (bool forRigFile)
{
    auto root = std::make_unique<juce::XmlElement> ("WorkshopState");
    root->setAttribute ("selected", selectedSlot);
    root->setAttribute ("selectedChain", selectedChain);
    if (auto params = apvts.copyState().createXml())
        root->addChildElement (params.release());

    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        const auto& ln = lanes[(size_t) i];
        auto* e = root->createNewChildElement ("Lane");
        e->setAttribute ("index", i);
        ln.writeTo (*e, i);
    }

    juce::StringArray embedded;
    const juce::ScopedLock sl (editLock);
    for (int c = 0; c < kNumChains; ++c)
        for (auto& s : slots[c])
        {
            auto* e = root->createNewChildElement ("Slot");
            e->setAttribute ("chain", c);
            e->setAttribute ("type", s->isVst3 ? "vst3" : effectInfo (s->type).id);
            e->setAttribute ("bypass", s->bypass.load() ? 1 : 0);
            e->setAttribute ("side", s->side.load());
            e->setAttribute ("pan", (double) s->pan.load());
            e->setAttribute ("invert", s->invert.load() ? 1 : 0);
            e->setAttribute ("alignMs", (double) s->alignMs.load());
            juce::MemoryBlock mb;
            s->proc->getStateInformation (mb);
            e->setAttribute ("state", mb.toBase64Encoding());
            if (s->isVst3)
                if (auto d = s->desc.createXml()) e->addChildElement (d.release());

            // IRs and NAM models: keep a copy in the library folder, and (in rig files) inside the rig itself
            if (auto* user = dynamic_cast<AssetUser*> (s->proc.get()))
            {
                const auto f = user->getAssetFile();
                if (f.existsAsFile())
                {
                    const juce::String kind (user->assetKind());
                    const auto lib = importAsset (kind, f);
                    e->setAttribute ("asset", lib.getFileName());
                    if (forRigFile && lib.getSize() <= 25 * 1024 * 1024 && embedded.addIfNotAlreadyThere (kind + "/" + lib.getFileName()))
                    {
                        juce::MemoryBlock data;
                        if (lib.loadFileAsData (data))
                        {
                            auto* a = root->createNewChildElement ("Asset");
                            a->setAttribute ("kind", kind);
                            a->setAttribute ("name", lib.getFileName());
                            a->setAttribute ("data", data.toBase64Encoding());
                        }
                    }
                }
            }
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

    // build the new chains first, off the audio path
    std::vector<std::unique_ptr<Slot>> fresh[kNumChains];
    juce::StringArray warnings;
    for (auto* e : xml->getChildWithTagNameIterator ("Slot"))
    {
        const int chain = juce::jlimit (0, kNumChains - 1, e->getIntAttribute ("chain", 0));
        if ((int) fresh[chain].size() >= kMaxSlots) continue;
        const auto state = e->getStringAttribute ("state");
        const bool byp = e->getIntAttribute ("bypass", 0) != 0;
        std::unique_ptr<Slot> s;

        if (e->getStringAttribute ("type") == "vst3")
        {
            juce::PluginDescription d;
            if (auto* dx = e->getChildByName ("PLUGIN")) d.loadFromXml (*dx);
            if (d.name.isEmpty()) continue;

            juce::StringArray blacklist;
            blacklistFile().readLines (blacklist);

            // the plugin's file may have moved, or the rig may come from another computer (Windows, Mac or Linux): find it here
            juce::VST3PluginFormat vst3;
            loadingMarker().replaceWithText (d.fileOrIdentifier);
            d = wsvst3find::resolve (d, knownPlugins.getTypes(), vst3, [&]
            {
                auto files = vst3.searchPathsForPlugins (vst3.getDefaultLocationsToSearch(), true, false);
                for (auto& dropped : blacklist) files.removeString (dropped);
                return files;
            });
            loadingMarker().deleteFile();
            if (blacklist.contains (d.fileOrIdentifier)) { warnings.add (d.name + " was dropped earlier (it hung or crashed) and was left out"); continue; }

            juce::String err;
            loadingMarker().replaceWithText (d.fileOrIdentifier);
            auto inst = formats.createPluginInstance (d, sr, block, err);
            if (inst == nullptr && wsvst3find::describeAgain (d, vst3)) inst = formats.createPluginInstance (d, sr, block, err);
            loadingMarker().deleteFile();
            if (inst == nullptr) { warnings.add (d.name + ": " + (err.isNotEmpty() ? err : juce::String ("could not be loaded"))); continue; }
            s = makeVst3Slot (std::move (inst), d, &state, byp, err);
            if (s == nullptr) { warnings.add (err); continue; }
        }
        else
        {
            EffectType t;
            if (! effectFromId (e->getStringAttribute ("type"), t)) continue;
            s = makeSlot (t, &state, byp);
            if (s == nullptr) continue;
            restoreAsset (*s, *e, *xml);
        }
        s->side = juce::jlimit (0, wsroute::kNumSides - 1, e->getIntAttribute ("side", wsroute::stereo));
        s->pan  = juce::jlimit (-1.0f, 1.0f, (float) e->getDoubleAttribute ("pan", 0.0));
        s->invert = e->getIntAttribute ("invert", 0) != 0;
        s->alignMs = juce::jlimit (0.0f, wsroute::kMaxAlignMs, (float) e->getDoubleAttribute ("alignMs", 0.0));
        fresh[chain].push_back (std::move (s));
    }

    if (beforeChainChange) beforeChainChange();   // the editor closes the effect windows it is showing

    std::vector<std::unique_ptr<Slot>> old[kNumChains];
    {
        const juce::ScopedLock el (editLock), sl (lock);
        for (int c = 0; c < kNumChains; ++c) { old[c].swap (slots[c]); slots[c].swap (fresh[c]); }
    }
    for (auto& o : old) o.clear();

    // lane mix settings (rigs from before the lanes have none: everything is at its default)
    for (int i = 0; i < wslane::kNumLanes; ++i) lanes[(size_t) i].setDefaults (i == 0);
    for (auto* e : xml->getChildWithTagNameIterator ("Lane"))
    {
        const int i = e->getIntAttribute ("index", -1);
        if (! juce::isPositiveAndBelow (i, wslane::kNumLanes)) continue;
        lanes[(size_t) i].readFrom (*e, i);
    }

    if (auto* p = xml->getChildByName (apvts.state.getType().toString()))
    {
        bookends.off();                           // rigs from before Bookends open without it
        apvts.replaceState (juce::ValueTree::fromXml (*p));
    }
    selectedChain = juce::jlimit (0, kNumChains - 1, xml->getIntAttribute ("selectedChain", 0));
    selectedSlot = juce::jlimit (-1, getNumSlots (selectedChain) - 1, xml->getIntAttribute ("selected", getNumSlots (selectedChain) > 0 ? 0 : -1));
    updateLatency();
    { const juce::ScopedLock sl (statusLock); status = warnings.joinIntoString ("; "); }
    sendChangeMessage();
}

void WorkshopProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = buildStateXml (false)) copyXmlToBinary (*xml, dest);
}

void WorkshopProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName ("WorkshopState"))
        {
            scheduleState (std::move (xml));
            // Hosts usually load sessions on the message thread: then rebuild right now, so audio processed straight
            // after the load (an offline bounce right after opening a session) already uses the loaded rig and settings.
            if (auto* mm = juce::MessageManager::getInstanceWithoutCreating(); mm != nullptr && mm->isThisTheMessageThread())
                handleUpdateNowIfNeeded();
        }
}

bool WorkshopProcessor::saveRigFile (const juce::File& f)
{
    auto xml = buildStateXml (true);
    return xml != nullptr && xml->writeTo (f);
}

bool WorkshopProcessor::loadRigFile (const juce::File& f)
{
    if (auto xml = juce::XmlDocument::parse (f))
        if (xml->hasTagName ("WorkshopState"))
        {
            // Mute belongs to the player, not to the rig: loading one neither silences The Workshop nor turns the sound
            // back on. (Sessions do keep it.)
            if (auto* params = xml->getChildByName (apvts.state.getType().toString()))
            {
                auto* e = params->getChildByAttribute ("id", "mute");
                if (e == nullptr) { e = params->createNewChildElement ("PARAM"); e->setAttribute ("id", "mute"); }
                e->setAttribute ("value", apvts.getRawParameterValue ("mute")->load() > 0.5f ? 1.0 : 0.0);
            }
            scheduleState (std::move (xml));
            return true;
        }
    return false;
}

//==============================================================================
// TheVirtualPatchbay

void WorkshopProcessor::Lane::writeTo (juce::XmlElement& e, int lane) const
{
    const unsigned cables = from.load();
    juce::StringArray modes;
    int common = -1;                              // the one mode of all its cables, for versions that had one per lane
    for (int k = 0; k <= wslane::kNumLanes; ++k)
    {
        const int m = cableMode[k].load();
        modes.add (juce::String (m));
        if ((cables & (1u << k)) != 0) common = common == -1 || common == m ? m : (int) wslane::both;
    }
    e.setAttribute ("input", juce::jmax (0, common));
    e.setAttribute ("modes", modes.joinIntoString (","));
    e.setAttribute ("level", (double) levelDb.load());
    e.setAttribute ("pan", (double) pan.load());
    e.setAttribute ("mute", mute.load() ? 1 : 0);
    e.setAttribute ("solo", solo.load() ? 1 : 0);
    e.setAttribute ("invert", invert.load() ? 1 : 0);
    e.setAttribute ("from", (int) cables);
    e.setAttribute ("post", postFader.load() ? 1 : 0);
    int src = -1;                                 // older versions read one source: the first lane cable, else the input
    for (int k = 0; k < lane; ++k) if (wslane::feedsFrom (cables, k)) { src = k; break; }
    e.setAttribute ("source", src);
    e.setAttribute ("out", out.load());
    e.setAttribute ("alignMs", (double) alignMs.load());
    e.setAttribute ("mixMode", mixMode.load());
    e.setAttribute ("mixLevel", (double) mixLevelDb.load());
    e.setAttribute ("mixPan", (double) mixPan.load());
    e.setAttribute ("mixMute", mixMute.load() ? 1 : 0);
}

void WorkshopProcessor::Lane::readFrom (const juce::XmlElement& e, int lane)
{
    auto mode = [] (int m) { return juce::jlimit (0, wslane::kNumInputs - 1, m); };
    levelDb = juce::jlimit (-60.0f, 12.0f, (float) e.getDoubleAttribute ("level", 0.0));
    pan = juce::jlimit (-1.0f, 1.0f, (float) e.getDoubleAttribute ("pan", 0.0));
    mute = e.getIntAttribute ("mute", 0) != 0;
    solo = e.getIntAttribute ("solo", 0) != 0;
    invert = e.getIntAttribute ("invert", 0) != 0;
    from = e.hasAttribute ("from") ? ((unsigned) e.getIntAttribute ("from", 1) & ((2u << lane) - 1u))
                                   : wslane::fromSource (juce::jlimit (-1, lane - 1, e.getIntAttribute ("source", -1)));
    postFader = e.getIntAttribute ("post", 0) != 0;
    out = juce::jlimit (0, wslane::kNumOuts - 1, e.getIntAttribute ("out", wslane::outAuto));
    alignMs = juce::jlimit (0.0f, wsroute::kMaxAlignMs, (float) e.getDoubleAttribute ("alignMs", 0.0));

    // one mode for the whole lane before every cable had its own: the same on each cable is the same sound
    input = wslane::both;
    const auto modes = juce::StringArray::fromTokens (e.getStringAttribute ("modes"), ",", "");
    for (int k = 0; k <= wslane::kNumLanes; ++k)
        cableMode[k] = mode (e.hasAttribute ("modes") ? modes[k].getIntValue() : e.getIntAttribute ("input", wslane::both));
    mixMode = mode (e.getIntAttribute ("mixMode", wslane::both));
    mixLevelDb = juce::jlimit (-60.0f, 12.0f, (float) e.getDoubleAttribute ("mixLevel", 0.0));
    mixPan = juce::jlimit (-1.0f, 1.0f, (float) e.getDoubleAttribute ("mixPan", 0.0));
    mixMute = e.getIntAttribute ("mixMute", 0) != 0;
}

wslane::Plan WorkshopProcessor::currentPlan() const
{
    const juce::ScopedLock sl (editLock);
    wslane::LaneState st[wslane::kNumLanes];
    laneStates (slots, lanes, [this] (int c, bool a) { return chainLatency (c, a); }, st);
    wslane::Mix mix[wslane::kNumLanes];
    for (int i = 0; i < wslane::kNumLanes; ++i) mix[i] = lanes[(size_t) i].mix();
    return wslane::plan (st, mix);
}

void WorkshopProcessor::applyConfig (int index)
{
    const auto& c = wspatch::config (index);
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        auto& ln = lanes[(size_t) i];
        ln.from = c.lane[i].from;
        ln.postFader = c.lane[i].postFader;
        ln.input = wslane::both;
        for (auto& m : ln.cableMode) m = c.lane[i].input;
        ln.mixMode = wslane::both; ln.mixPan = 0.0f;
        ln.out = c.lane[i].out;
        ln.pan = c.lane[i].pan;
    }
    setStatus (juce::String ("Routing: ") + c.name);
    laneSettingsChanged();
}

juce::File WorkshopProcessor::getPatchFolder()
{
    auto dir = getDataFolder().getChildFile ("Patchbay");
    if (! dir.isDirectory()) dir.createDirectory();
    return dir;
}

bool WorkshopProcessor::savePatchFile (const juce::File& f) const
{
    juce::XmlElement root ("WorkshopPatch");
    root.setAttribute ("buson", apvts.getRawParameterValue ("buson")->load() > 0.5f ? 1 : 0);
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        const auto& ln = lanes[(size_t) i];
        auto* e = root.createNewChildElement ("Lane");
        e->setAttribute ("index", i);
        ln.writeTo (*e, i);
    }
    return root.writeTo (f);
}

bool WorkshopProcessor::loadPatchFile (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("WorkshopPatch")) return false;
    for (auto* e : xml->getChildWithTagNameIterator ("Lane"))
    {
        const int i = e->getIntAttribute ("index", -1);
        if (! juce::isPositiveAndBelow (i, wslane::kNumLanes)) continue;
        lanes[(size_t) i].readFrom (*e, i);
    }
    if (auto* p = apvts.getParameter ("buson"))
        p->setValueNotifyingHost (xml->getIntAttribute ("buson", 1) != 0 ? 1.0f : 0.0f);
    setStatus ("Routing: " + f.getFileNameWithoutExtension());
    laneSettingsChanged();
    return true;
}

juce::String WorkshopProcessor::chainSummary (int chain) const
{
    const juce::ScopedLock sl (editLock);
    if (! juce::isPositiveAndBelow (chain, kNumChains)) return {};
    juce::StringArray names;
    for (auto& s : slots[chain]) names.add (s->name() + (s->bypass.load() ? " (off)" : ""));
    return names.joinIntoString (" > ");
}

juce::AudioProcessorEditor* WorkshopProcessor::createEditor() { return umberfield::withBookends (new WorkshopEditor (*this), apvts); }

