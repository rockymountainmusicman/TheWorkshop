#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/WheelDsp.h"
#include "dsp/IrLibrary.h"
#include "dsp/CodedSpace.h"

// SpaceWheel: five slots, each an impulse response or a coded reverb, and a motion program (rotate, ping-pong, random, a step sequence or a manual
// morph) that moves the sound from one space to the next, in time with the host or free running. Spread lets the left
// and right channels sit at different points of the wheel. A slot plays its IR in full, or as a light IR (the real first
// part and a coded tail), or as a coded copy, or it is one of the built-in coded rooms and needs no file at all.
class SpaceWheelProcessor : public juce::AudioProcessor,
                            public juce::ChangeBroadcaster,
                            private juce::AsyncUpdater,
                            private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int numSlots = wheel::numSlots;
    static constexpr int maxSteps = wheel::maxSteps;

    SpaceWheelProcessor();
    ~SpaceWheelProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SpaceWheel"; }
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
    static juce::String slotId (int slot, const char* what) { return "s" + juce::String (slot + 1) + what; }
    static juce::String stepId (int step, const char* what) { return "q" + juce::String (step + 1) + what; }

    // --- impulse responses (message thread). slot: 0..4 ---
    bool loadIrFile (int slot, const juce::File&, juce::String& error);   // a left or right file brings its partner along
    bool loadIrPair (int slot, const juce::File& left, const juce::File& right, juce::String& error);
    void clearIr (int slot);
    // Fills the slots from a folder (and its sub-folders), left / right files joined into pairs: the first five
    // entries go to slots 1 to 5, and each slot can then step through the whole folder with < and >.
    int loadFolder (const juce::File& folder, juce::String& message);
    // Loads files into the slots starting at 'firstSlot' (left / right files are joined into pairs first).
    int loadFiles (const juce::StringArray& paths, int firstSlot, juce::String& message);
    bool stepSlot (int slot, int delta, juce::String& error);
    int getFolderSize() const { return (int) irList.size(); }
    juce::File getIrFolder() const { return irFolder; }
    juce::File getLastIrFolder() const;

    // what a slot plays: the choices of its Source
    enum Source { realIr = 0, lightIr, codedCopy, firstRoom };
    static juce::StringArray sourceNames();
    int getSource (int slot) const { return (int) pSource[(size_t) slot]->load(); }
    void setSource (int slot, int source);

    bool hasIr (int slot) const { return slots[(size_t) slot].loaded.load(); }
    juce::String getSlotName (int slot) const;
    juce::String getSlotInfo (int slot) const;            // tooltip / status line for a slot
    juce::String getStatus() const { const juce::ScopedLock sl (irLock); return status; }

    bool getStoreIrInState() const { return (bool) apvts.state.getProperty ("storeIr", true); }
    void setStoreIrInState (bool b) { apvts.state.setProperty ("storeIr", b, nullptr); }

    // --- for the display (any thread) ---
    struct View { int fromL = -1, toL = -1, fromR = -1, toR = -1; float xL = 0, xR = 0; int step = -1; std::array<float, numSlots> gL {}, gR {}; };
    View getView() const;

    // factory presets (the motion only: they never touch the slots, Mix or Output)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

private:
    struct RebuildTimer : juce::Timer
    {
        std::function<void()> fn;
        void timerCallback() override { stopTimer(); if (fn) fn(); }
    };

    // the coded side of a slot, built on the message thread and handed over whole. No 'space' = the full convolver plays.
    struct Kernel
    {
        std::unique_ptr<coded::Space> space;
        std::unique_ptr<juce::dsp::Convolution> head;    // the short IR of a light space
        int waitForIr = 0;                               // going back to the full IR: its length once the convolver has it
        void reset() { if (space != nullptr) space->reset(); if (head != nullptr) head->reset(); }
    };

    struct Slot
    {
        std::unique_ptr<juce::dsp::Convolution> conv;
        std::vector<std::vector<float>> orig;            // the IR as loaded (guarded by irLock)
        double rate = 48000.0;
        juce::String name, path, pathR, status;
        bool fromState = false;
        int listIndex = -1;                              // entry of the folder list, or -1
        std::atomic<bool> loaded { false };
        std::atomic<int> irSamples { 0 };                // shaped length at the IR's rate
        std::atomic<bool> dirty { false };
        // coded spaces (message thread)
        int version = 0;                                 // counts the IRs loaded here
        juce::String builtFor;                           // what the newest kernel was made from
        juce::String report;                             // how close the code came
        // handed over under 'swap': the audio thread only ever tries the lock
        juce::SpinLock swap;
        std::unique_ptr<Kernel> next, spent;
        // audio thread
        std::unique_ptr<Kernel> now, fading;
        int fadeLeft = 0, waited = 0;
        int silentFor = 1 << 30;
        bool asleep = true;
        float lastLevel = 1.0f, lastPanL = 1.0f, lastPanR = 1.0f;
    };

    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;
    void rebuildSlot (int slot);
    bool buildCoded (int slot, int source);              // false: this IR is too short, play it as it is
    void publish (Slot&, std::unique_ptr<Kernel>);
    bool takeNewKernel (Slot&, bool audible);
    void runKernel (Slot&, Kernel*, juce::dsp::AudioBlock<float>);
    static bool readIrFile (const juce::File&, std::vector<std::vector<float>>& out, double& rate, bool& truncated, juce::String& error);
    void setIr (int slot, std::vector<std::vector<float>> data, double rate, const juce::String& name, const juce::String& pathL,
                const juce::String& pathR, const juce::String& status);
    bool loadEntry (int slot, const irlib::Entry&, juce::String& error);
    void processChunk (juce::AudioBuffer<float>&, int start, int n, double unitsStart, double unitsEnd);
    void readSettings (wheel::Settings&) const;
    void updateTail();

    // cached parameter values
    std::atomic<float>* pMix {}; std::atomic<float>* pOut {}; std::atomic<float>* pMode {}; std::atomic<float>* pCurve {};
    std::atomic<float>* pTails {}; std::atomic<float>* pSync {}; std::atomic<float>* pRate {}; std::atomic<float>* pDiv {};
    std::atomic<float>* pGlide {}; std::atomic<float>* pSpread {}; std::atomic<float>* pMorph {}; std::atomic<float>* pSteps {};
    std::array<std::atomic<float>*, numSlots> pOn {}, pLevel {}, pPan {}, pSource {};
    std::array<std::atomic<float>*, maxSteps> pQSlot {}, pQLen {}, pQGlide {};

    juce::dsp::ConvolutionMessageQueue convQueue;     // shared loader thread for the five convolvers (declared first)
    std::array<Slot, numSlots> slots;
    wheel::Program program;
    wheel::Settings settings;
    wheel::Gains lastL {}, lastR {};

    double sr = 44100.0;
    int maxBlock = 512, procChannels = 2;
    juce::AudioBuffer<float> dryBuf, wetBuf, work, work2, headBuf;
    juce::SmoothedValue<float> mixSm, outSm;
    double units = 0.0;                               // motion position, in steps of the Rate
    bool wasPlaying = false;

    // display
    std::atomic<int> vFromL { -1 }, vToL { -1 }, vFromR { -1 }, vToR { -1 }, vStep { -1 };
    std::atomic<float> vXL { 0 }, vXR { 0 };
    std::array<std::atomic<float>, numSlots> vGL {}, vGR {};

    mutable juce::CriticalSection irLock;
    juce::String status;
    std::vector<irlib::Entry> irList;
    juce::File irFolder;
    std::atomic<double> tailSeconds { 0.0 };

    bool restoring = false;                           // files are being loaded again for a session, not by the user
    juce::CriticalSection pendingLock;
    std::array<juce::String, numSlots> pendingPath, pendingPathR;
    juce::String pendingFolder;
    std::atomic<bool> pendingRebuild { false };
    RebuildTimer rebuildTimer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceWheelProcessor)
};
