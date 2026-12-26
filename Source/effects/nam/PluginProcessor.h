#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include "../../AssetUser.h"
#include "dsp/Baxandall.h"
#include "dsp/LevelMatch.h"
#include "LightNam.h"

// NAM Input: loads a Neural Amp Modeler capture (.nam) and plays your guitar through it. Mono model: the two sides are
// summed, processed once, and sent to both sides. A Baxandall EQ (bass, middle, treble) can sit before the amp, after it, or
// both, each place with its own knobs. With the EQ knobs at 0 and Match Level off the sound is exactly what it was before
// they were added. Version plays the full capture, or a light copy of it in our own code (LightNam.h).
class NamFxProcessor : public juce::AudioProcessor,
                       public AssetUser,
                       public juce::ChangeBroadcaster
{
public:
    NamFxProcessor();
    ~NamFxProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NAM Input"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // message thread
    bool loadModel (const juce::File&, juce::String& error);
    void clearModel();
    juce::String getModelName() const;
    juce::String getStatus() const;
    bool hasModel() const;
    juce::File getLastFolder() const;

    // AssetUser (used by The Workshop to keep a copy of the model in its library folder)
    const char* assetKind() const override { return "nam"; }
    juce::File getAssetFile() const override { const juce::ScopedLock sl (infoLock); return modelPath.isNotEmpty() ? juce::File (modelPath) : juce::File(); }
    bool loadAssetFile (const juce::File& f) override { juce::String err; const bool ok = loadModel (f, err); keepMatch = true; return ok; }

    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };

    enum EqPlace { eqOff, eqBefore, eqAfter, eqBoth };
    bool hasSmall() { const auto m = getModel(); return m != nullptr && m->hasSmall(); }
    bool isMatching() const { return matching.load(); }        // Match Level is still listening
    void matchAgain() { rematch = true; }
    juce::String versionNote() const { return versions.note(); }

    // which sections are folded away on the panel (message thread; saved with the sound)
    bool levelsFolded = false, eqFolded = false;

protected:
    // For the standalone NAM Player: also open the small size inside an A2 file, and play it in place of the full one.
    bool opensSmall = false;
    std::atomic<bool> playSmall { false };

private:
    int wantedVersion() const { return playSmall.load() ? (int) lightnam::small : (int) version->load(); }
    using Model = lightnam::VersionedNam;
    std::shared_ptr<Model> getModel();
    bool loadModel (const juce::File&, juce::String& error, const juce::String& savedCopies);

    juce::SpinLock modelLock;                 // guards only the pointer swap
    std::shared_ptr<Model> model;
    juce::String modelPath, modelName, status;
    mutable juce::CriticalSection infoLock;

    double sr = 48000.0;
    int maxBlock = 512;
    std::vector<float> mono, scratch;
    juce::SmoothedValue<float> inSm, outSm, matchSm;

    struct Knobs { std::atomic<float>* bass; std::atomic<float>* mid; std::atomic<float>* treble; };
    static baxandall::Settings read (const Knobs& k, bool on);
    void updateMatch (const nam::DSP*, const baxandall::Settings& pre, const baxandall::Settings& post);

    std::atomic<float> *inGain, *outGain, *eqPlace, *matchOn, *version;
    lightnam::NamVersions versions { [this] { return (int) version->load(); } };
    Knobs preKnobs, postKnobs;
    baxandall::ToneControl preEq, postEq;

    // Match Level. Audio thread, except the atomics.
    nammatch::Listener listener;
    std::atomic<float> matchDb { 0.0f };
    std::atomic<bool> matchKnown { false };      // matchDb was measured (now, or when the session was saved)
    std::atomic<bool> keepMatch { true };        // a session or rig was just loaded: use its gain, don't measure again
    std::atomic<bool> restoring { false };       // a session is loading: the old model may still be playing with the new knobs
    std::atomic<bool> rematch { false }, matching { false };
    const nam::DSP* seenModel = nullptr;
    baxandall::Settings seenPre, seenPost;
    float seenIn = 0.0f;
    bool seenOn = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamFxProcessor)
};
