#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/SculptDsp.h"
#include "../../AssetUser.h"
#include "dsp/IrLibrary.h"

// The Sculptor: impulse-response loader (mono or stereo files) with a dry/IR mix, attack / decay / pre-delay shaping of
// the IR, and a passive-style program EQ with a gentle tube stage.
class SculptorProcessor : public juce::AudioProcessor,
                          public AssetUser,
                          public juce::ChangeBroadcaster,
                          private juce::AsyncUpdater,
                          private juce::AudioProcessorValueTreeState::Listener
{
public:
    SculptorProcessor();
    ~SculptorProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Sculptor"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds.load(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // --- impulse response handling (message thread) ---
    bool loadIrFile (const juce::File&, juce::String& error);            // a left or right file brings its partner along
    bool loadIrPair (const juce::File& left, const juce::File& right, juce::String& error);
    void clearIr();

    // AssetUser (used by The Workshop to keep a copy of the IR in its library folder)
    const char* assetKind() const override { return "ir"; }
    juce::File getAssetFile() const override { const juce::ScopedLock sl (irLock); return irPath.isNotEmpty() ? juce::File (irPath) : juce::File(); }
    bool loadAssetFile (const juce::File& f) override
    {
        { const juce::ScopedLock sl (pendingLock); pendingPath = {}; }     // drop a path restored from older state
        juce::String err;
        return loadIrFile (f, err);
    }

    // IR folders: every WAV / AIFF / FLAC in a folder (and its sub-folders), with left / right files joined into pairs
    int setIrFolder (const juce::File& folder);                          // returns the number of entries
    juce::File getIrFolder() const;
    juce::StringArray getIrListNames() const;                            // "Sub folder / Cab (L+R)"
    int getIrListIndex() const { return listIndex.load(); }
    bool loadIrListEntry (int index, juce::String& error);
    bool stepIrList (int delta, juce::String& error);

    // when on, the impulse response itself is stored in the session / preset (so it loads without the file)
    bool getStoreIrInState() const { return (bool) apvts.state.getProperty ("storeIr", true); }
    void setStoreIrInState (bool b) { apvts.state.setProperty ("storeIr", b, nullptr); }
    juce::String getIrInfo() const;                 // one line for the editor
    std::vector<float> getIrPreview() const;        // shaped IR peaks, 0..1, for the waveform view
    bool hasIr() const { return irLoaded.load(); }
    juce::File getLastIrFolder() const;

    // factory presets (shaping + EQ; they never touch Output or Force mono)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

private:
    struct RebuildTimer : juce::Timer
    {
        std::function<void()> fn;
        void timerCallback() override { stopTimer(); if (fn) fn(); }
    };

    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;
    void rebuildIr();
    static bool readIrFile (const juce::File&, std::vector<std::vector<float>>& out, double& rate, bool& truncated, juce::String& error);
    void setIr (std::vector<std::vector<float>> data, double rate, const juce::String& name, const juce::String& pathL,
                const juce::String& pathR, const juce::String& status);
    void processChunk (juce::AudioBuffer<float>&);
    sculpt::EqSettings readEq() const;

    juce::dsp::Convolution conv;
    sculpt::PassiveEq eq;
    sculpt::TubeStage tube;       // alias-suppressed (ADAA), no oversampling
    sculpt::EqSettings lastEq;
    bool forceEqUpdate = true;

    double sr = 44100.0;
    int maxBlock = 512, procChannels = 2;
    juce::AudioBuffer<float> dryBuf;
    juce::SmoothedValue<float> mixSm, irGainSm, outSm;
    int eqPos = 2;
    bool eqActive = false;
    float tubeAmount = 0.0f;

    // loaded IR (original, untouched) + display data; guarded by irLock
    mutable juce::CriticalSection irLock;
    std::vector<std::vector<float>> irOrig;
    double irRate = 48000.0;
    juce::String irPath, irPathR, irName, irStatus;
    bool irFromState = false;                       // the IR came from the session / preset, not from a file

    // IR folder list (message thread)
    std::vector<irlib::Entry> irList;
    juce::File irFolder;
    std::atomic<int> listIndex { -1 };
    std::vector<float> preview;
    std::atomic<bool> irLoaded { false };
    std::atomic<double> tailSeconds { 0.0 };

    juce::CriticalSection pendingLock;
    juce::String pendingPath, pendingPathR, pendingFolder;
    std::atomic<bool> pendingRebuild { false };
    std::atomic<bool> shapeDirty { false };
    RebuildTimer rebuildTimer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SculptorProcessor)
};
