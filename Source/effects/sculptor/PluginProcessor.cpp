#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;

namespace
{
    const double kLowFreqs[]    = { 20.0, 30.0, 60.0, 100.0 };
    const double kHiBoostFreqs[] = { 3000.0, 4000.0, 5000.0, 8000.0, 10000.0, 12000.0, 16000.0 };
    const double kHiAttenFreqs[] = { 5000.0, 10000.0, 20000.0 };

    std::unique_ptr<APF> fl (const char* id, const char* name, juce::NormalisableRange<float> range, float def, int decimals)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout SculptorProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    // IR section
    l.add (fl ("mix",      "IR Mix",   { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("attack",   "Attack",   { 0.f, 100.f, 0.1f, 0.5f }, 0.f, 1));
    l.add (fl ("decay",    "Decay",    { 5.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("predelay", "Pre-delay", { 0.f, 250.f, 0.1f, 0.5f }, 0.f, 1));
    l.add (fl ("irlevel",  "IR Level", { -18.f, 12.f, 0.1f }, 0.f, 1));
    l.add (fl ("output",   "Output",   { -18.f, 12.f, 0.1f }, 0.f, 1));
    l.add (std::make_unique<APB> (juce::ParameterID { "irmono", 1 }, "Force Mono IR", false));

    // program EQ
    l.add (std::make_unique<APB> (juce::ParameterID { "eqon", 1 }, "EQ On", true));
    l.add (std::make_unique<APC> (juce::ParameterID { "eqpos", 1 }, "EQ Position",
                                  juce::StringArray { "Before IR", "IR only", "Output" }, 2));
    l.add (std::make_unique<APC> (juce::ParameterID { "lowfreq", 1 }, "Low Frequency",
                                  juce::StringArray { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2));
    l.add (fl ("lowboost", "Low Boost", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (fl ("lowatten", "Low Atten", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "hiboostfreq", 1 }, "High Boost Frequency",
                                  juce::StringArray { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 3));
    l.add (fl ("hiboost",  "High Boost", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (fl ("bw",       "Bandwidth",  { 0.f, 10.f, 0.1f }, 5.f, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "hiattenfreq", 1 }, "High Atten Frequency",
                                  juce::StringArray { "5 kHz", "10 kHz", "20 kHz" }, 1));
    l.add (fl ("hiatten",  "High Atten", { 0.f, 10.f, 0.1f }, 0.f, 1));
    l.add (fl ("tube",     "Tube",       { 0.f, 100.f, 0.1f }, 0.f, 0));
    return l;
}

SculptorProcessor::SculptorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto* id : { "attack", "decay", "predelay", "irmono" })
        apvts.addParameterListener (id, this);
    rebuildTimer.fn = [this] { rebuildIr(); };
}

SculptorProcessor::~SculptorProcessor()
{
    rebuildTimer.stopTimer();
    cancelPendingUpdate();
    for (auto* id : { "attack", "decay", "predelay", "irmono" })
        apvts.removeParameterListener (id, this);
}

bool SculptorProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    return in == out || (in == mono && out == stereo);     // mono in, stereo out lets a stereo IR widen a mono source
}

void SculptorProcessor::parameterChanged (const juce::String&, float)
{
    shapeDirty = true;
    triggerAsyncUpdate();
}

void SculptorProcessor::handleAsyncUpdate()
{
    juce::String path;
    { const juce::ScopedLock sl (pendingLock); path = pendingPath; pendingPath = {}; }
    if (path.isNotEmpty())
    {
        juce::String err;
        const juce::File f (path);
        if (f.existsAsFile()) loadIrFile (f, err);
        else
        {
            const juce::ScopedLock sl (irLock);
            irStatus = "IR file not found: " + f.getFullPathName();
            sendChangeMessage();
        }
    }
    if (shapeDirty.exchange (false)) rebuildTimer.startTimer (80);   // wait for the knob to settle
}

//==============================================================================
void SculptorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (64, samplesPerBlock);
    procChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());

    conv.prepare ({ sampleRate, (juce::uint32) maxBlock, (juce::uint32) procChannels });
    conv.reset();
    eq.prepare (sampleRate);
    forceEqUpdate = true;
    dryBuf.setSize (2, maxBlock);

    mixSm.reset (sampleRate, 0.03);    mixSm.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    irGainSm.reset (sampleRate, 0.03); irGainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("irlevel")->load()));
    outSm.reset (sampleRate, 0.03);    outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    rebuildIr();                       // the channel count may have changed
    setLatencySamples (conv.getLatency());
}

sculpt::EqSettings SculptorProcessor::readEq() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    sculpt::EqSettings s;
    s.on          = get ("eqon") > 0.5;
    s.lowFreq     = kLowFreqs[juce::jlimit (0, 3, (int) get ("lowfreq"))];
    s.lowBoost    = get ("lowboost");
    s.lowAtten    = get ("lowatten");
    s.hiBoostFreq = kHiBoostFreqs[juce::jlimit (0, 6, (int) get ("hiboostfreq"))];
    s.hiBoost     = get ("hiboost");
    s.bandwidth   = get ("bw");
    s.hiAttenFreq = kHiAttenFreqs[juce::jlimit (0, 2, (int) get ("hiattenfreq"))];
    s.hiAtten     = get ("hiatten");
    return s;
}

void SculptorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    if (total == 0 || numCh == 0) return;

    // mono in, stereo out: feed the same signal to both channels
    if (getTotalNumInputChannels() == 1 && numCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, total);

    const auto es = readEq();
    if (forceEqUpdate || ! (es == lastEq)) { eq.setSettings (es); lastEq = es; forceEqUpdate = false; }
    eqActive = eq.isActive();
    eqPos = juce::jlimit (0, 2, (int) apvts.getRawParameterValue ("eqpos")->load());
    tubeAmount = es.on ? apvts.getRawParameterValue ("tube")->load() * 0.01f : 0.0f;
    if (tubeAmount > 0.0f) eqActive = true;

    mixSm.setTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    irGainSm.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("irlevel")->load()));
    outSm.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    // Hosts (and plugin hosts wrapped around us) may send blocks larger than the size announced in prepareToPlay,
    // so everything is processed in chunks the convolution and the buffers are guaranteed to have room for.
    float* ptr[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };
    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - start);
        float* p[2] = { ptr[0] + start, ptr[1] != nullptr ? ptr[1] + start : nullptr };
        juce::AudioBuffer<float> sub (p, numCh, n);
        processChunk (sub);
    }
}

void SculptorProcessor::processChunk (juce::AudioBuffer<float>& b)
{
    const int n = b.getNumSamples(), nch = b.getNumChannels();

    for (int c = 0; c < nch; ++c) dryBuf.copyFrom (c, 0, b, c, 0, n);

    // EQ + tube, run in place on whichever signal the EQ position selects
    auto applyEq = [this, nch, n] (juce::AudioBuffer<float>& x)
    {
        if (! eqActive) return;
        for (int c = 0; c < nch; ++c)
        {
            float* d = x.getWritePointer (c);
            for (int i = 0; i < n; ++i)
                d[i] = (float) sculpt::Tube::process (eq.process (c, (double) d[i]), (double) tubeAmount);
        }
    };

    if (eqPos == 0) applyEq (b);

    if (irLoaded.load())
    {
        juce::dsp::AudioBlock<float> block (b);
        conv.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    for (int i = 0; i < n; ++i)
    {
        const float g = irGainSm.getNextValue();
        for (int c = 0; c < nch; ++c) b.getWritePointer (c)[i] *= g;
    }

    if (eqPos == 1) applyEq (b);

    for (int i = 0; i < n; ++i)
    {
        const float m = mixSm.getNextValue();
        for (int c = 0; c < nch; ++c)
            b.getWritePointer (c)[i] = dryBuf.getReadPointer (c)[i] * (1.0f - m) + b.getReadPointer (c)[i] * m;
    }

    if (eqPos == 2) applyEq (b);

    for (int i = 0; i < n; ++i)
    {
        const float o = outSm.getNextValue();
        for (int c = 0; c < nch; ++c) b.getWritePointer (c)[i] *= o;
    }
}

//==============================================================================
bool SculptorProcessor::loadIrFile (const juce::File& f, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) { error = "Could not read " + f.getFileName() + " (use a WAV, AIFF or FLAC file)"; return false; }

    const double maxSeconds = 20.0;
    const auto len = (int) juce::jmin ((juce::int64) (reader->sampleRate * maxSeconds), reader->lengthInSamples);
    if (len < 16) { error = "That file is too short to be an impulse response"; return false; }

    const int ch = (int) juce::jmin (2u, reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    reader->read (&buf, 0, len, 0, true, ch > 1);

    {
        const juce::ScopedLock sl (irLock);
        irOrig.assign ((size_t) ch, std::vector<float> ((size_t) len));
        for (int c = 0; c < ch; ++c)
            std::copy (buf.getReadPointer (c), buf.getReadPointer (c) + len, irOrig[(size_t) c].begin());
        irRate = reader->sampleRate;
        irPath = f.getFullPathName();
        irName = f.getFileName();
        irStatus = reader->lengthInSamples > len ? "Only the first 20 seconds were loaded" : juce::String();
    }
    apvts.state.setProperty ("irPath", f.getFullPathName(), nullptr);
    rebuildIr();
    return true;
}

void SculptorProcessor::clearIr()
{
    {
        const juce::ScopedLock sl (irLock);
        irOrig.clear(); irPath = {}; irName = {}; irStatus = {};
    }
    apvts.state.setProperty ("irPath", juce::String(), nullptr);
    rebuildIr();
}

void SculptorProcessor::rebuildIr()
{
    {
        const juce::ScopedLock sl (irLock);
        if (irOrig.empty())
        {
            irLoaded = false;
            preview.clear();
            tailSeconds = 0.0;
            juce::AudioBuffer<float> unit (1, 1);
            unit.setSample (0, 0, 1.0f);
            conv.loadImpulseResponse (std::move (unit), 48000.0, juce::dsp::Convolution::Stereo::no,
                                      juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        }
        else
        {
            auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
            sculpt::IrShape s;
            s.attackMs = get ("attack");
            s.predelayMs = get ("predelay");
            s.decayPercent = get ("decay");
            s.forceMono = get ("irmono") > 0.5 || procChannels == 1;
            const auto shaped = sculpt::shapeIr (irOrig, irRate, s);

            if (! shaped.empty())
            {
                const int len = (int) shaped[0].size();
                juce::AudioBuffer<float> buf (procChannels, len);    // always as many IR channels as audio channels
                for (int c = 0; c < procChannels; ++c)
                {
                    const auto& src = shaped[(size_t) juce::jmin (c, (int) shaped.size() - 1)];
                    std::copy (src.begin(), src.end(), buf.getWritePointer (c));
                }

                // waveform preview (peaks of the first channel)
                const int bins = 600;
                preview.assign ((size_t) bins, 0.0f);
                float mx = 1.0e-9f;
                for (int i = 0; i < len; ++i)
                {
                    const auto bin = (size_t) juce::jmin (bins - 1, (int) ((juce::int64) i * bins / len));
                    preview[bin] = juce::jmax (preview[bin], std::abs (shaped[0][(size_t) i]));
                    mx = juce::jmax (mx, std::abs (shaped[0][(size_t) i]));
                }
                for (auto& v : preview) v /= mx;

                tailSeconds = (double) len / irRate;
                conv.loadImpulseResponse (std::move (buf), irRate, juce::dsp::Convolution::Stereo::yes,
                                          juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
                irLoaded = true;
            }
        }
    }
    sendChangeMessage();
}

juce::String SculptorProcessor::getIrInfo() const
{
    const juce::ScopedLock sl (irLock);
    if (irOrig.empty())
        return irStatus.isNotEmpty() ? irStatus : juce::String ("No IR loaded. Click Load IR or drop a WAV file here.");

    juce::String s = irName + "   |   " + (irOrig.size() > 1 ? "stereo" : "mono") + ", "
                   + juce::String ((double) irOrig[0].size() / irRate, 2) + " s, "
                   + juce::String (irRate / 1000.0, 1) + " kHz";
    if (irStatus.isNotEmpty()) s += "   |   " + irStatus;
    return s;
}

std::vector<float> SculptorProcessor::getIrPreview() const
{
    const juce::ScopedLock sl (irLock);
    return preview;
}

juce::File SculptorProcessor::getLastIrFolder() const
{
    const juce::ScopedLock sl (irLock);
    if (irPath.isNotEmpty()) return juce::File (irPath).getParentDirectory();
    const auto library = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("The Workshop").getChildFile ("IRs");
    if (library.isDirectory()) return library;
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",        {} },
            { "Tight Cab",      { { "decay", 30.f } } },
            { "Open Cab",       { { "decay", 70.f } } },
            { "Parallel Cab",   { { "mix", 50.f }, { "decay", 55.f } } },
            { "Room Bloom",     { { "attack", 25.f }, { "predelay", 20.f }, { "decay", 85.f }, { "mix", 35.f } } },
            { "Air Lift",       { { "hiboost", 4.f }, { "hiboostfreq", 4.f }, { "bw", 6.f } } },
            { "Low Thump",      { { "lowboost", 6.f }, { "lowatten", 4.f }, { "lowfreq", 2.f } } },
            { "Silky Top",      { { "hiboost", 3.f }, { "hiboostfreq", 5.f }, { "bw", 8.f }, { "hiatten", 2.f }, { "hiattenfreq", 1.f } } },
            { "Smile Curve",    { { "lowboost", 4.f }, { "lowatten", 2.f }, { "hiboost", 4.f }, { "hiboostfreq", 3.f },
                                  { "bw", 7.f }, { "tube", 20.f } } },
        };
        return t;
    }
}

int SculptorProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String SculptorProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void SculptorProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;

    const juce::StringArray keep { "output", "irmono" };
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (p->paramID))
                p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

//==============================================================================
juce::AudioProcessorEditor* SculptorProcessor::createEditor() { return new SculptorEditor (*this); }

void SculptorProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void SculptorProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            const auto path = apvts.state.getProperty ("irPath").toString();
            if (path.isNotEmpty())
            {
                { const juce::ScopedLock sl (pendingLock); pendingPath = path; }
                triggerAsyncUpdate();                 // the file is loaded on the message thread
            }
        }
}

