#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "dsp/WheelDsp.h"
#include "dsp/ModEngines.h"

// Space Mod: SpaceWheel's wheel, with movements in place of rooms. Five places, each holding any of eight modulation effects,
// and a motion program (rotate, ping-pong, random, a step sequence or by hand) that carries the sound from one to the next,
// in time with the host or free. Hold parks the wheel on one place, so that one effect is all you hear.
class SpaceModProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numSlots = spacemodwheel::numSlots;
    static constexpr int maxSteps = spacemodwheel::maxSteps;

    SpaceModProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Space Mod"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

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
    static juce::StringArray typeNames();

    int getType (int slot) const { return (int) pType[(size_t) slot]->load(); }
    void chooseType (int slot, int type);          // puts a movement in a slot, with its own starting settings
    void toggleHold (int slot);                    // parks the wheel on a slot, or lets it turn again

    // --- for the display (any thread) ---
    struct View { int fromL = -1, toL = -1, fromR = -1, toR = -1; float xL = 0, xR = 0; int step = -1; std::array<float, numSlots> gL {}, gR {}, phase {}; };
    View getView() const;

    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);                  // everything but Output

private:
    struct Slot
    {
        mods::Engine a, b;                         // two, so a change of movement can fade
        bool useB = false, asleep = true;
        int type = -1, fadeLeft = 0;
        float lastLevel = 1.0f, lastPanL = 1.0f, lastPanR = 1.0f;
        mods::Engine& now() { return useB ? b : a; }
        mods::Engine& before() { return useB ? a : b; }
    };

    void set (const juce::String& id, float plainValue);
    void processChunk (juce::AudioBuffer<float>&, int start, int n, double unitsEnd, double quarters);
    void readSettings (spacemodwheel::Settings&) const;
    mods::Settings slotSettings (int slot, double& lock, double quarters) const;
    double breeze (int k) const;

    std::atomic<float>* pMix {}; std::atomic<float>* pOut {}; std::atomic<float>* pMode {}; std::atomic<float>* pCurve {}; std::atomic<float>* pHold {};
    std::atomic<float>* pSpeeds {}; std::atomic<float>* pSync {}; std::atomic<float>* pRate {}; std::atomic<float>* pDiv {};
    std::atomic<float>* pGlide {}; std::atomic<float>* pSpread {}; std::atomic<float>* pMorph {}; std::atomic<float>* pSteps {}; std::atomic<float>* pBreeze {};
    std::array<std::atomic<float>*, numSlots> pOn {}, pType {}, pSpeed {}, pDepth {}, pColor {}, pLevel {}, pPan {};
    std::array<std::atomic<float>*, maxSteps> pQSlot {}, pQLen {}, pQGlide {};

    std::array<Slot, numSlots> slots;
    mods::History history;
    std::array<mods::FadeBalance, 2> balance;
    std::array<int, 2> pairA { -1, -1 }, pairB { -1, -1 };
    std::array<float, 2> lastTrim { 1.0f, 1.0f };
    spacemodwheel::Program program;
    spacemodwheel::Settings settings;
    spacemodwheel::Gains lastL {}, lastR {};

    double sr = 44100.0, bpm = 120.0, airTime = 0.0;
    int procChannels = 2;
    juce::AudioBuffer<float> dryBuf, wetBuf, spare;
    std::array<juce::AudioBuffer<float>, numSlots> slotBuf;
    juce::SmoothedValue<float> mixSm, outSm;
    double units = 0.0;                            // motion position, in steps of the Rate

    std::atomic<int> vFromL { -1 }, vToL { -1 }, vFromR { -1 }, vToR { -1 }, vStep { -1 };
    std::atomic<float> vXL { 0 }, vXR { 0 };
    std::array<std::atomic<float>, numSlots> vGL {}, vGR {}, vPhase {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceModProcessor)
};
