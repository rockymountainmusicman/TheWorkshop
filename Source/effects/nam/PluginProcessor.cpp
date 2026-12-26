#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <NAM/container.h>
#include <NAM/wavenet/model.h>
#include <NAM/lstm.h>
#include <NAM/convnet.h>
#include <NAM/linear.h>

juce::AudioProcessorValueTreeState::ParameterLayout NamFxProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (const char* id, const char* name)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (-24.f, 24.f, 0.1f), 0.f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    };
    l.add (db ("ingain", "Input Gain"));
    l.add (db ("outgain", "Output Level"));

    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "eqplace", 1 }, "EQ Place",
                                                         juce::StringArray { "Off", "Before", "After", "Both" }, (int) eqBoth));
    auto tone = [] (const char* id, const char* name)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> ((float) -baxandall::kMaxDb, (float) baxandall::kMaxDb, 0.1f), 0.f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    };
    l.add (tone ("prebass",    "Before: Bass"));
    l.add (tone ("premid",     "Before: Middle"));
    l.add (tone ("pretreble",  "Before: Treble"));
    l.add (tone ("postbass",   "After: Bass"));
    l.add (tone ("postmid",    "After: Middle"));
    l.add (tone ("posttreble", "After: Treble"));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "match", 1 }, "Match Level", false));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "version", 1 }, "Version", juce::StringArray { "Full", "Light", "Coded" }, 0,
                                                         juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    return l;
}

NamFxProcessor::NamFxProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    inGain = raw ("ingain"); outGain = raw ("outgain"); eqPlace = raw ("eqplace"); matchOn = raw ("match"); version = raw ("version");
    preKnobs  = { raw ("prebass"),  raw ("premid"),  raw ("pretreble") };
    postKnobs = { raw ("postbass"), raw ("postmid"), raw ("posttreble") };

    // The NAM core registers each model type (WaveNet, LSTM, ...) from a static initializer inside its own .cpp. The linker
    // drops any .cpp nothing references, which silently removes that model type ("No config parser registered"). Taking the
    // address of one function from each file forces them all to be linked in.
    volatile auto keepContainer = &nam::container::create_config;
    volatile auto keepWavenet   = &nam::wavenet::create_config;
    volatile auto keepLstm      = &nam::lstm::create_config;
    volatile auto keepConvnet   = &nam::convnet::create_config;
    volatile auto keepLinear    = &nam::linear::create_config;
    (void) keepContainer; (void) keepWavenet; (void) keepLstm; (void) keepConvnet; (void) keepLinear;
}

NamFxProcessor::~NamFxProcessor() = default;

bool NamFxProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && in == out;
}

std::shared_ptr<NamFxProcessor::Model> NamFxProcessor::getModel()
{
    const juce::SpinLock::ScopedTryLockType tl (modelLock);
    return tl.isLocked() ? model : std::shared_ptr<Model>();
}

baxandall::Settings NamFxProcessor::read (const Knobs& k, bool on)
{
    if (! on) return {};
    return { k.bass->load(), k.mid->load(), k.treble->load() };
}

void NamFxProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (64, samplesPerBlock);
    mono.assign ((size_t) maxBlock, 0.0f);
    scratch.assign ((size_t) maxBlock, 0.0f);
    inSm.reset (sampleRate, 0.03);
    outSm.reset (sampleRate, 0.03);
    inSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inGain->load()));
    outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGain->load()));

    const int place = (int) eqPlace->load();
    preEq.prepare (sampleRate, read (preKnobs, (place & eqBefore) != 0));
    postEq.prepare (sampleRate, read (postKnobs, (place & eqAfter) != 0));
    const bool stillListening = listener.listening();
    listener.prepare (sampleRate);
    if (! stillListening) listener.stop();
    matchSm.reset (sampleRate, 0.2);
    matchSm.setCurrentAndTargetValue (matchOn->load() > 0.5f ? juce::Decibels::decibelsToGain (matchDb.load()) : 1.0f);

    std::shared_ptr<Model> m;
    { const juce::SpinLock::ScopedLockType sl (modelLock); m = model; }
    if (m != nullptr) { m->want (wantedVersion()); m->Reset (sampleRate, maxBlock); }
}

// Starts listening when Match Level is switched on, and again when something changes how loud the amp is. A session that was
// just loaded brings the gain it was saved with, and a bounce never measures again, so it sounds like the session did.
void NamFxProcessor::updateMatch (const nam::DSP* m, const baxandall::Settings& pre, const baxandall::Settings& post)
{
    const bool on = matchOn->load() > 0.5f;
    const float in = inGain->load();
    const bool changed = m != seenModel || ! (pre == seenPre) || ! (post == seenPost) || in != seenIn || (on && ! seenOn);
    seenModel = m; seenPre = pre; seenPost = post; seenIn = in; seenOn = on;

    const bool keep = keepMatch.exchange (false), again = rematch.exchange (false);
    if (! on || restoring.load())                               listener.stop();
    else if (keep && matchKnown.load())                         listener.stop();
    else if (again || keep || (changed && ! (isNonRealtime() && matchKnown.load()))) listener.start();

    matching = listener.listening();
    matchSm.setTargetValue (on ? juce::Decibels::decibelsToGain (matchDb.load()) : 1.0f);
}

void NamFxProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int total = buffer.getNumSamples(), nch = buffer.getNumChannels();
    if (total == 0 || nch == 0) return;

    auto m = getModel();
    if (m == nullptr) return;                                  // no model loaded: the signal passes through unchanged

    m->want (wantedVersion());
    inSm.setTargetValue (juce::Decibels::decibelsToGain (inGain->load()));
    outSm.setTargetValue (juce::Decibels::decibelsToGain (outGain->load()));

    const int place = (int) eqPlace->load();
    const auto pre = read (preKnobs, (place & eqBefore) != 0), post = read (postKnobs, (place & eqAfter) != 0);
    preEq.setTarget (pre);
    postEq.setTarget (post);
    updateMatch (m.get(), pre, post);
    constexpr int kGlide = 16;                                 // the EQ knobs move in steps of this many samples
    float none = 0.0f;                                         // the EQ is stereo, the amp is mono

    float inPk = 0.0f, outPk = 0.0f;
    for (int start = 0; start < total; start += maxBlock)      // never hand the model more than it was prepared for
    {
        const int n = juce::jmin (maxBlock, total - start);
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int c = 0; c < nch; ++c) s += buffer.getReadPointer (c)[start + i];
            s = s / (float) nch * inSm.getNextValue();
            if ((i % kGlide) == 0) preEq.glide (juce::jmin (kGlide, n - i));
            preEq.process (s, none);
            mono[(size_t) i] = s;
            inPk = juce::jmax (inPk, std::abs (s));
        }

        float* inPtrs[1]  = { mono.data() };
        float* outPtrs[1] = { scratch.data() };
        m->process (inPtrs, outPtrs, n);

        for (int i = 0; i < n; ++i)
        {
            float amp = scratch[(size_t) i];
            if ((i % kGlide) == 0) postEq.glide (juce::jmin (kGlide, n - i));
            postEq.process (amp, none);

            if (listener.listening())
            {
                float dry[2] = { buffer.getReadPointer (0)[start + i], nch > 1 ? buffer.getReadPointer (1)[start + i] : 0.0f };
                if (listener.push (dry, juce::jmin (nch, 2), amp))
                {
                    matchDb = (float) listener.gainDb();
                    matchKnown = true;
                    matchSm.setTargetValue (juce::Decibels::decibelsToGain (matchDb.load()));
                }
            }
            const float o = amp * matchSm.getNextValue() * outSm.getNextValue();
            outPk = juce::jmax (outPk, std::abs (o));
            for (int c = 0; c < nch; ++c) buffer.getWritePointer (c)[start + i] = o;
        }
    }
    inPeak.store (juce::jmax (inPk, inPeak.load()));
    outPeak.store (juce::jmax (outPk, outPeak.load()));
}

//==============================================================================
bool NamFxProcessor::loadModel (const juce::File& f, juce::String& error) { return loadModel (f, error, {}); }

bool NamFxProcessor::loadModel (const juce::File& f, juce::String& error, const juce::String& savedCopies)
{
    try
    {
        auto dsp = lightnam::openCapture (f);
        if (dsp == nullptr) { error = "Could not read that file as a NAM model"; return false; }
        auto fresh = std::make_shared<Model> (std::move (dsp));
        if (opensSmall) fresh->giveSmall (lightnam::openSmall (f));
        versions.loaded (fresh, f, savedCopies);                 // copies that are there already play from the start
        fresh->want (wantedVersion());
        fresh->Reset (sr, maxBlock);
        std::shared_ptr<Model> old;
        {
            const juce::SpinLock::ScopedLockType sl (modelLock);
            old = model;
            model = fresh;
        }
        old.reset();
        {
            const juce::ScopedLock sl (infoLock);
            modelPath = f.getFullPathName();
            modelName = f.getFileNameWithoutExtension();
            status = {};
        }
        sendChangeMessage();
        return true;
    }
    catch (const std::exception& e)
    {
        error = juce::String ("Could not load the model: ") + e.what();
        return false;
    }
}

void NamFxProcessor::clearModel()
{
    versions.cleared();
    std::shared_ptr<Model> old;
    { const juce::SpinLock::ScopedLockType sl (modelLock); old = model; model.reset(); }
    old.reset();
    { const juce::ScopedLock sl (infoLock); modelPath = {}; modelName = {}; status = {}; }
    sendChangeMessage();
}

juce::String NamFxProcessor::getModelName() const { const juce::ScopedLock sl (infoLock); return modelName; }
juce::String NamFxProcessor::getStatus() const    { const juce::ScopedLock sl (infoLock); return status; }
bool NamFxProcessor::hasModel() const             { const juce::ScopedLock sl (infoLock); return modelPath.isNotEmpty(); }

juce::File NamFxProcessor::getLastFolder() const
{
    const juce::ScopedLock sl (infoLock);
    if (modelPath.isNotEmpty()) return juce::File (modelPath).getParentDirectory();
    const auto library = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("The Workshop").getChildFile ("NAMs");
    if (library.isDirectory()) return library;
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
}

juce::AudioProcessorEditor* NamFxProcessor::createEditor() { return new NamFxEditor (*this); }

void NamFxProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    { const juce::ScopedLock sl (infoLock); state.setProperty ("modelPath", modelPath, nullptr); }
    if (matchKnown.load()) state.setProperty ("matchDb", matchDb.load(), nullptr);
    else                   state.removeProperty ("matchDb", nullptr);
    if (const auto copies = versions.saved(); copies.isNotEmpty()) state.setProperty ("lightCopies", copies, nullptr);
    else                                                           state.removeProperty ("lightCopies", nullptr);
    state.setProperty ("levelsFolded", levelsFolded, nullptr);
    state.setProperty ("eqFolded", eqFolded, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void NamFxProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            restoring = true;
            const juce::ScopeGuard done { [this] { keepMatch = true; restoring = false; } };      // after the model below is in
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            matchKnown = apvts.state.hasProperty ("matchDb");
            matchDb = juce::jlimit ((float) -nammatch::kMaxDb, (float) nammatch::kMaxDb, (float) apvts.state.getProperty ("matchDb", 0.0f));
            levelsFolded = apvts.state.getProperty ("levelsFolded", false);
            eqFolded = apvts.state.getProperty ("eqFolded", false);
            sendChangeMessage();
            const auto path = apvts.state.getProperty ("modelPath").toString();
            if (path.isEmpty()) return;

            const juce::File f (path);
            juce::String err;
            if (! f.existsAsFile())
            {
                { const juce::ScopedLock sl (infoLock); status = "Model file not found: " + path; }
                sendChangeMessage();
            }
            else if (! loadModel (f, err, apvts.state.getProperty ("lightCopies").toString()))
            {
                { const juce::ScopedLock sl (infoLock); status = err; }
                sendChangeMessage();
            }
        }
}
