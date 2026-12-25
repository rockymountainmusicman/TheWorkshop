#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;
using API = juce::AudioParameterInt;

namespace
{
    constexpr int chunkSize = 256;            // the motion is worked out at least this often (about 5 ms)
    constexpr int fadeSamples = 1024;         // from one movement to another in a slot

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
    juce::StringArray stepLengthNames() { return { "1/4", "1/2", "1", "1 1/2", "2", "3", "4" }; }

    // the musical length nearest to a speed: straight, dotted and triplet notes, from 1/32 to 16 bars of four
    double nearestQuarters (double hz, double bpm)
    {
        const double want = bpm / 60.0 / juce::jmax (0.001, hz);
        double best = 1.0, miss = 1.0e9;
        for (double base = 0.125; base < 65.0; base *= 2.0)
            for (double q : { base, base * 1.5, base * 4.0 / 3.0 })
                if (const double m = std::abs (std::log (q / want)); m < miss) { miss = m; best = q; }
        return best;
    }
    // what the five places hold in a new session
    const std::array<int, 5> firstTypes { mods::chorus, mods::tapeFlange, mods::rotary, mods::phaser, mods::tremolo };
}

juce::StringArray SpaceModProcessor::typeNames()
{
    juce::StringArray n;
    for (int i = 0; i < mods::numTypes; ++i) n.add (mods::info (i).name);
    return n;
}

juce::AudioProcessorValueTreeState::ParameterLayout SpaceModProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    l.add (fl ("mix",    "Mix",    { 0.f, 100.f, 0.1f }, 100.f, 0, " %"));
    l.add (fl ("output", "Output", { -24.f, 12.f, 0.1f }, 0.f, 1, " dB"));

    // motion
    l.add (std::make_unique<APC> (juce::ParameterID { "mode", 1 }, "Mode",
                                  juce::StringArray { "Rotate", "Ping-pong", "Random", "Sequence", "Manual" }, 0));
    l.add (std::make_unique<APC> (juce::ParameterID { "curve", 1 }, "Fade Curve",
                                  juce::StringArray { "Linear", "Even loudness", "S-curve", "Exponential" }, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "speeds", 1 }, "Effect Speeds",
                                  juce::StringArray { "As set", "On the beat" }, 0));
    l.add (std::make_unique<APB> (juce::ParameterID { "sync", 1 }, "Tempo Sync", true));
    l.add (std::make_unique<APF> (juce::ParameterID { "rate", 1 }, "Rate", juce::NormalisableRange<float> (0.05f, 60.f, 0.01f, 0.3f), 2.f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
            { return v < 1.f ? juce::String (juce::roundToInt (v * 1000.f)) + " ms" : juce::String (v, 2) + " s"; })));
    l.add (std::make_unique<APC> (juce::ParameterID { "division", 1 }, "Division", divisionNames(), 7));
    l.add (fl ("glide",  "Glide",  { 0.f, 100.f, 0.1f }, 50.f, 0, " %"));
    l.add (fl ("spread", "Spread", { 0.f, 100.f, 0.1f }, 0.f, 0, " %"));
    l.add (fl ("morph",  "Morph",  { 0.f, 100.f, 0.01f }, 0.f, 1, " %"));
    l.add (fl ("breeze", "Breeze", { 0.f, 100.f, 0.1f }, 25.f, 0, " %"));
    l.add (std::make_unique<API> (juce::ParameterID { "steps", 1 }, "Sequence Steps", 1, maxSteps, 8));
    l.add (std::make_unique<APC> (juce::ParameterID { "hold", 1 }, "Hold",
                                  juce::StringArray { "Off", "1", "2", "3", "4", "5" }, 0));

    // the five slots
    for (int s = 0; s < numSlots; ++s)
    {
        const auto n = "Slot " + juce::String (s + 1) + " ";
        const auto& in = mods::info (firstTypes[(size_t) s]);
        l.add (std::make_unique<APB> (juce::ParameterID { slotId (s, "on"), 1 }, n + "On", true));
        l.add (std::make_unique<APC> (juce::ParameterID { slotId (s, "type"), 1 }, n + "Movement", typeNames(), firstTypes[(size_t) s]));
        l.add (fl (slotId (s, "speed"), n + "Speed", { 0.02f, 12.f, 0.01f, 0.35f }, in.speed, 2, " Hz"));
        l.add (fl (slotId (s, "depth"), n + "Depth", { 0.f, 100.f, 0.1f }, in.depth, 0, " %"));
        l.add (fl (slotId (s, "color"), n + "Color", { 0.f, 100.f, 0.1f }, in.tint, 0, " %"));
        l.add (fl (slotId (s, "level"), n + "Level", { -24.f, 12.f, 0.1f }, 0.f, 1, " dB"));
        l.add (fl (slotId (s, "pan"),   n + "Pan",   { -100.f, 100.f, 1.f }, 0.f, 0));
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
    return l;
}

SpaceModProcessor::SpaceModProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SPACEMOD", createLayout())
{
    auto raw = [this] (const juce::String& id) { auto* p = apvts.getRawParameterValue (id); jassert (p != nullptr); return p; };
    pMix = raw ("mix"); pOut = raw ("output"); pMode = raw ("mode"); pCurve = raw ("curve"); pSpeeds = raw ("speeds"); pHold = raw ("hold");
    pSync = raw ("sync"); pRate = raw ("rate"); pDiv = raw ("division"); pGlide = raw ("glide"); pSpread = raw ("spread");
    pMorph = raw ("morph"); pSteps = raw ("steps"); pBreeze = raw ("breeze");
    for (int s = 0; s < numSlots; ++s)
    {
        const auto i = (size_t) s;
        pOn[i] = raw (slotId (s, "on")); pType[i] = raw (slotId (s, "type")); pSpeed[i] = raw (slotId (s, "speed")); pDepth[i] = raw (slotId (s, "depth"));
        pColor[i] = raw (slotId (s, "color")); pLevel[i] = raw (slotId (s, "level")); pPan[i] = raw (slotId (s, "pan"));
    }
    for (int i = 0; i < maxSteps; ++i)
    {
        pQSlot[(size_t) i] = raw (stepId (i, "slot")); pQLen[(size_t) i] = raw (stepId (i, "len")); pQGlide[(size_t) i] = raw (stepId (i, "glide"));
    }
}

bool SpaceModProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

//==============================================================================
void SpaceModProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    procChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());
    history.prepare (sampleRate);
    for (int s = 0; s < numSlots; ++s)
    {
        auto& sl = slots[(size_t) s];
        sl.a.prepare (sampleRate); sl.b.prepare (sampleRate);
        sl.type = getType (s); sl.now().setType (sl.type);
        sl.asleep = true; sl.fadeLeft = 0;
        slotBuf[(size_t) s].setSize (2, chunkSize);
    }
    for (auto* b : { &dryBuf, &wetBuf, &spare }) b->setSize (2, chunkSize);
    for (auto& b : balance) b.reset();
    pairA.fill (-1); pairB.fill (-1); lastTrim.fill (1.0f);
    mixSm.reset (sampleRate, 0.03); mixSm.setCurrentAndTargetValue (pMix->load() * 0.01f);
    outSm.reset (sampleRate, 0.03); outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    lastL = {}; lastR = {};
    program.reset();
    setLatencySamples (0);
}

void SpaceModProcessor::readSettings (spacemodwheel::Settings& s) const
{
    s.mode = (spacemodwheel::Mode) juce::jlimit (0, 4, (int) pMode->load());
    s.curve = (spacemodwheel::Curve) juce::jlimit (0, 3, (int) pCurve->load());
    s.glide = pGlide->load() * 0.01;
    s.spread = procChannels > 1 ? pSpread->load() * 0.01 : 0.0;
    s.morph = pMorph->load() * 0.01;
    const int hold = (int) pHold->load() - 1;      // parked: only that one is on the wheel, switched on or not
    for (int i = 0; i < numSlots; ++i) s.active[(size_t) i] = hold >= 0 ? i == hold : pOn[(size_t) i]->load() > 0.5f;
    s.numSteps = juce::jlimit (1, maxSteps, (int) pSteps->load());
    for (int i = 0; i < maxSteps; ++i)
        s.steps[(size_t) i] = { juce::jlimit (0, numSlots - 1, (int) pQSlot[(size_t) i]->load()),
                                juce::jlimit (0, 6, (int) pQLen[(size_t) i]->load()), pQGlide[(size_t) i]->load() * 0.01 };
}

// -1..1: slow waves whose lengths never line up, so the wandering does not repeat
double SpaceModProcessor::breeze (int k) const
{
    const double t = juce::MathConstants<double>::twoPi * 0.071 * airTime;
    return 0.5 * std::sin (t + k * 1.7) + 0.3 * std::sin (t * 1.6180339887 + k * 2.9) + 0.2 * std::sin (t * 4.2360679775 + k * 4.1);
}

mods::Settings SpaceModProcessor::slotSettings (int slot, double& lock, double quarters) const
{
    const auto i = (size_t) slot;
    const double air = pBreeze->load() * 0.01;
    double hz = pSpeed[i]->load();
    lock = -1.0;
    if (pSpeeds->load() > 0.5f)                    // on the beat: the breeze leaves the speed alone
    {
        const double q = nearestQuarters (hz, bpm);
        hz = bpm / 60.0 / q;
        if (quarters >= 0.0) { lock = quarters / q; lock -= std::floor (lock); }
    }
    else hz *= 1.0 + 0.35 * air * breeze (slot * 2);
    const double depth = pDepth[i]->load() * 0.01 * (1.0 + 0.35 * air * breeze (slot * 2 + 1));
    return { (float) juce::jlimit (0.01, 20.0, hz), (float) juce::jlimit (0.0, 1.0, depth), pColor[i]->load() * 0.01f };
}

void SpaceModProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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
    double barQuarters = 4.0, ppq = 0.0;
    bool locked = false;
    bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 999.0, *b);
            if (auto t = pos->getTimeSignature()) if (t->numerator > 0 && t->denominator > 0) barQuarters = 4.0 * t->numerator / t->denominator;
            if (auto q = pos->getPpqPosition()) { ppq = *q; locked = pos->getIsPlaying(); }
        }
    double unitsPerSample;
    if (pSync->load() > 0.5f)
    {
        const double divQ = divisionQuarters ((int) pDiv->load(), barQuarters);
        unitsPerSample = bpm / 60.0 / divQ / sr;
        if (locked) units = juce::jmax (0.0, ppq / divQ);          // locked to the host's timeline
    }
    else unitsPerSample = 1.0 / (juce::jmax (0.05f, pRate->load()) * sr);

    for (int start = 0; start < n; start += chunkSize)
    {
        const int len = juce::jmin (chunkSize, n - start);
        const double next = units + len * unitsPerSample;
        processChunk (buffer, start, len, next, locked ? juce::jmax (0.0, ppq + start * bpm / 60.0 / sr) : -1.0);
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
        if (settings.mode == spacemodwheel::Mode::manual) rs.morph += settings.spread / juce::jmax (1, na);
        else ur += settings.spread;
    }
    auto br = settings.spread > 0.0 ? program.blendAt (rs, ur) : bl;
    vFromL = bl.from; vToL = bl.to; vXL = (float) bl.x;
    vFromR = br.from; vToR = br.to; vXR = (float) br.x;
    vStep = settings.mode == spacemodwheel::Mode::sequence ? bl.step : -1;
    for (int s = 0; s < numSlots; ++s)
    {
        const auto i = (size_t) s;
        vGL[i] = lastL[i]; vGR[i] = lastR[i];
        const double p = slots[i].now().getPhase();
        vPhase[i] = (float) (p - std::floor (p));
    }
}

void SpaceModProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n, double unitsEnd, double quarters)
{
    const int chans = juce::jmin (procChannels, buffer.getNumChannels());
    airTime += n / sr;
    spacemodwheel::Gains gL {}, gR {};
    program.gains (settings, unitsEnd, gL, gR);
    if (chans == 1) gR = gL;

    for (int c = 0; c < chans; ++c)
    {
        dryBuf.copyFrom (c, 0, buffer, c, start, n);
        wetBuf.clear (c, 0, n);
    }
    history.write (dryBuf.getReadPointer (0), dryBuf.getReadPointer (chans > 1 ? 1 : 0), n);

    std::array<bool, numSlots> ran {};
    for (int s = 0; s < numSlots; ++s)
    {
        const auto i = (size_t) s;
        auto& sl = slots[i];
        double lock = -1.0;
        const auto set = slotSettings (s, lock, quarters);
        const bool audible = juce::jmax (lastL[i], gL[i], juce::jmax (lastR[i], gR[i])) > 1.0e-5f;

        if (const int t = getType (s); t != sl.type)                 // another movement: it fades in over the old one
        {
            sl.useB = ! sl.useB; sl.type = t;
            sl.now().setType (t);
            sl.fadeLeft = audible ? fadeSamples : 0;
        }
        if (! audible) { sl.now().idle (n, set); sl.asleep = true; sl.fadeLeft = 0; continue; }
        if (sl.asleep) { sl.now().reset(); sl.asleep = false; }

        auto& buf = slotBuf[i];
        sl.now().process (history, buf.getWritePointer (0), buf.getWritePointer (1), n, set, lock);
        if (sl.fadeLeft > 0)
        {
            sl.before().process (history, spare.getWritePointer (0), spare.getWritePointer (1), n, set, lock);
            const float f0 = (float) sl.fadeLeft / (float) fadeSamples, f1 = (float) juce::jmax (0, sl.fadeLeft - n) / (float) fadeSamples;
            for (int c = 0; c < 2; ++c)
            {
                buf.applyGainRamp (c, 0, n, 1.f - f0, 1.f - f1);
                buf.addFromWithRamp (c, 0, spare.getReadPointer (c), n, f0, f1);
            }
            sl.fadeLeft = juce::jmax (0, sl.fadeLeft - n);
        }
        ran[i] = true;
    }

    // the fade between two movements, evened out by how alike they are
    std::array<float, 2> trim { 1.0f, 1.0f };
    if (settings.curve == spacemodwheel::Curve::equalPower || settings.curve == spacemodwheel::Curve::sCurve)
        for (int c = 0; c < chans; ++c)
        {
            const auto& g = c ? gR : gL;
            int a = -1, b = -1;
            for (int s = 0; s < numSlots; ++s) if (g[(size_t) s] > 1.0e-5f && ran[(size_t) s]) { if (a < 0) a = s; else if (b < 0) b = s; }
            const auto k = (size_t) c;
            if (b < 0) continue;
            if (a != pairA[k] || b != pairB[k]) { balance[k].reset(); pairA[k] = a; pairB[k] = b; }
            balance[k].feed (slotBuf[(size_t) a].getReadPointer (c), slotBuf[(size_t) b].getReadPointer (c), n, sr);
            trim[k] = balance[k].gain (g[(size_t) a], g[(size_t) b]);
        }

    for (int s = 0; s < numSlots; ++s)
    {
        const auto i = (size_t) s;
        if (! ran[i]) continue;
        auto& sl = slots[i];
        const float lv = juce::Decibels::decibelsToGain (pLevel[i]->load());
        const float pan = juce::jlimit (-1.f, 1.f, pPan[i]->load() * 0.01f);
        const float panL = chans > 1 && pan > 0.f ? 1.f - pan : 1.f, panR = pan < 0.f ? 1.f + pan : 1.f;
        const auto& buf = slotBuf[i];
        if (chans == 1)                                              // mono out: both sides of the movement
        {
            const float g0 = 0.5f * sl.lastLevel * lastL[i] * lastTrim[0], g1 = 0.5f * lv * gL[i] * trim[0];
            wetBuf.addFromWithRamp (0, 0, buf.getReadPointer (0), n, g0, g1);
            wetBuf.addFromWithRamp (0, 0, buf.getReadPointer (1), n, g0, g1);
        }
        else
        {
            wetBuf.addFromWithRamp (0, 0, buf.getReadPointer (0), n, sl.lastLevel * sl.lastPanL * lastL[i] * lastTrim[0], lv * panL * gL[i] * trim[0]);
            wetBuf.addFromWithRamp (1, 0, buf.getReadPointer (1), n, sl.lastLevel * sl.lastPanR * lastR[i] * lastTrim[1], lv * panR * gR[i] * trim[1]);
        }
        sl.lastLevel = lv; sl.lastPanL = panL; sl.lastPanR = panR;
    }
    // with every slot switched off, the sound passes as it is
    const auto sum = [] (const spacemodwheel::Gains& g) { float t = 0; for (float v : g) t += v; return t; };
    for (int c = 0; c < chans; ++c)
        wetBuf.addFromWithRamp (c, 0, dryBuf.getReadPointer (c), n, sum (c ? lastR : lastL) < 1.0e-5f ? 1.f : 0.f, sum (c ? gR : gL) < 1.0e-5f ? 1.f : 0.f);
    lastL = gL; lastR = gR; lastTrim = trim;

    for (int k = 0; k < n; ++k)
    {
        const float m = mixSm.getNextValue(), o = outSm.getNextValue();
        for (int c = 0; c < chans; ++c)
            buffer.setSample (c, start + k, (dryBuf.getSample (c, k) * (1.f - m) + wetBuf.getSample (c, k) * m) * o);
    }
}

//==============================================================================
void SpaceModProcessor::set (const juce::String& id, float v)
{
    if (auto* r = apvts.getParameter (id))
    {
        r->beginChangeGesture();
        r->setValueNotifyingHost (r->convertTo0to1 (v));
        r->endChangeGesture();
    }
}

void SpaceModProcessor::chooseType (int slot, int type)
{
    if (! juce::isPositiveAndBelow (slot, numSlots) || ! juce::isPositiveAndBelow (type, (int) mods::numTypes) || type == getType (slot)) return;
    const auto& in = mods::info (type);
    set (slotId (slot, "type"), (float) type);
    set (slotId (slot, "speed"), in.speed); set (slotId (slot, "depth"), in.depth); set (slotId (slot, "color"), in.tint);
}

void SpaceModProcessor::toggleHold (int slot)
{
    set ("hold", (int) pHold->load() == slot + 1 ? 0.0f : (float) (slot + 1));
}

SpaceModProcessor::View SpaceModProcessor::getView() const
{
    View v;
    v.fromL = vFromL; v.toL = vToL; v.xL = vXL; v.fromR = vFromR; v.toR = vToR; v.xR = vXR; v.step = vStep;
    for (size_t s = 0; s < (size_t) numSlots; ++s) { v.gL[s] = vGL[s]; v.gR[s] = vGR[s]; v.phase[s] = vPhase[s]; }
    return v;
}

//==============================================================================
namespace
{
    struct Place { int type; float speed = -1, depth = -1, color = -1, level = 0, pan = 0; };       // -1: the movement's own starting value
    struct Preset { juce::String name; std::vector<Place> places; std::vector<std::pair<juce::String, float>> values; std::vector<int> seq, lens; };

    // values are plain parameter values (choices by index). Places that are not listed are switched off.
    const std::vector<Preset>& presetTable()
    {
        using namespace mods;
        static const std::vector<Preset> t {
            { "Grand Tour",          { { chorus }, { tapeFlange }, { rotary }, { phaser }, { tremolo } }, {}, {}, {} },
            { "Slow Orbit",          { { chorus, 0.35f, 45 }, { microPitch }, { phaser, 0.15f, 55, 20 } }, { { "division", 9 }, { "glide", 90 }, { "breeze", 40 } }, {}, {} },
            { "Two Tape Machines",   { { tapeFlange, 0.10f, 85, 25 }, { tapeFlange, 0.17f, 60, 60 }, { microPitch, 0.15f, 25, 20 } }, { { "division", 8 }, { "glide", 70 }, { "spread", 30 } }, {}, {} },
            { "Saturday Night Organ",{ { rotary, 0.9f, 60, 50 }, { rotary, 6.6f, 70, 60 } }, { { "division", 8 }, { "glide", 35 } }, {}, {} },
            { "Stereo Chase",        { { chorus, 0.8f, 60 }, { phaser, 0.6f, 75, 50 }, { flange, 0.3f, 65, 75 }, { vibrato, 5.0f, 35, 30 } }, { { "division", 6 }, { "glide", 60 }, { "spread", 100 } }, {}, {} },
            { "Amplifier Row",       { { tremolo, 5.2f, 60, 50 }, { tremolo, 6.0f, 70, 0 }, { vibrato, 5.5f, 40, 60 }, { tremolo, 3.5f, 80, 85 } }, { { "division", 7 }, { "glide", 30 } }, {}, {} },
            { "Ping-pong Pedals",    { { phaser }, { flange }, { chorus } }, { { "mode", 1 }, { "division", 6 }, { "glide", 50 } }, {}, {} },
            { "Random Flicker",      { { tremolo, 8.0f, 85, 90 }, { flange, 0.8f, 60, 90 }, { vibrato, 7.0f, 45, 40 }, { microPitch, 1.0f, 70, 10 }, { phaser, 2.0f, 80, 60 } },
                                     { { "mode", 2 }, { "division", 2 }, { "glide", 15 }, { "speeds", 1 } }, {}, {} },
            { "Drift",               { { chorus, 0.2f, 40, 80 }, { microPitch, 0.1f, 30, 60 }, { vibrato, 0.8f, 30, 15 }, { tapeFlange, 0.05f, 50, 50 } },
                                     { { "mode", 2 }, { "sync", 0 }, { "rate", 7 }, { "glide", 100 }, { "curve", 2 }, { "spread", 30 }, { "breeze", 70 } }, {}, {} },
            { "Step Pattern",        { { tremolo, 4.0f, 90, 80 }, { phaser, 1.0f, 80, 65 }, { chorus }, { flange, 0.5f, 80, 88 }, { rotary, 7.0f, 75, 60 } },
                                     { { "mode", 3 }, { "division", 4 }, { "steps", 8 }, { "speeds", 1 } }, { 0, 1, 0, 3, 2, 1, 0, 4 }, { 2, 1, 1, 2, 2, 1, 1, 4 } },
            { "By Hand",             { { microPitch }, { chorus }, { tapeFlange }, { rotary }, { vibrato } }, { { "mode", 4 } }, {}, {} },
            { "Only Chorus",         { { chorus } }, {}, {}, {} },
            { "Only Flange",         { { flange } }, {}, {}, {} },
            { "Only Tape Flange",    { { tapeFlange } }, {}, {}, {} },
            { "Only Tremolo",        { { tremolo } }, {}, {}, {} },
            { "Only Vibrato",        { { vibrato } }, {}, {}, {} },
            { "Only Rotary Speaker", { { rotary } }, {}, {}, {} },
            { "Only Micro Pitch",    { { microPitch } }, {}, {}, {} },
            { "Only Phaser",         { { phaser } }, {}, {}, {} },
        };
        return t;
    }
}

int SpaceModProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String SpaceModProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void SpaceModProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    const auto& p = t[(size_t) index];

    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (r->paramID != "output") r->setValueNotifyingHost (r->getDefaultValue());

    auto put = [this] (const juce::String& id, float v) { if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
    for (int s = 0; s < numSlots; ++s)
    {
        const bool used = s < (int) p.places.size();
        put (slotId (s, "on"), used ? 1.f : 0.f);
        if (! used) continue;
        const auto& w = p.places[(size_t) s];
        const auto& in = mods::info (w.type);
        put (slotId (s, "type"), (float) w.type);
        put (slotId (s, "speed"), w.speed < 0 ? in.speed : w.speed);
        put (slotId (s, "depth"), w.depth < 0 ? in.depth : w.depth);
        put (slotId (s, "color"), w.color < 0 ? in.tint : w.color);
        put (slotId (s, "level"), w.level);
        put (slotId (s, "pan"), w.pan);
    }
    for (const auto& kv : p.values) put (kv.first, kv.second);
    for (size_t i = 0; i < p.seq.size(); ++i) put (stepId ((int) i, "slot"), (float) p.seq[i]);
    for (size_t i = 0; i < p.lens.size(); ++i) put (stepId ((int) i, "len"), (float) p.lens[i]);
}

//==============================================================================
juce::AudioProcessorEditor* SpaceModProcessor::createEditor() { return new SpaceModEditor (*this); }

void SpaceModProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void SpaceModProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

