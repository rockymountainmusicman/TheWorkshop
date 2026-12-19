#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/E80Vintage.h"

// The80s: a 1986-style digital multi-effect with 30 programs (reverbs, early reflections, delays, modulation, gates, compressor,
// pitch change, freeze, pans, delay vibrato, parametric EQ), memories 1-30 (presets) and 31-90 (yours), and the original's
// 31.25 kHz / 16-bit / 12 kHz converter sound (switchable). Mono effect input, stereo out, direct signal mixed by Balance.
class The80sProcessor : public juce::AudioProcessor
{
public:
    The80sProcessor();
    ~The80sProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The80s"; }
    bool acceptsMidi() const override { return true; }      // notes trigger gates, pans, vibrato and freeze, and play pitch / freeze
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const char* const paramIds[e80::kMaxParams];

    // --- the program and its parameters (message thread) ---
    int programIndex() const;                                  // 0..29
    const e80::Program& program() const { return e80::programs()[(size_t) programIndex()]; }
    double paramValue (int i) const;                           // real value (or choice index) of parameter i
    void setParamValue (int i, double value);                  // snaps to the parameter's steps
    float getBalance() const;                                  // 0..100
    float getOutLevel() const;

    // --- memories: 1-30 presets, 31-90 yours (shared by every copy of The80s on this computer) ---
    static constexpr int kFirstUser = 31, kLastMemory = 90;
    void recall (int memory);                                  // 1..90
    bool store (int memory);                                   // 31..90
    juce::String memoryName (int memory) const;                // the program a memory holds, or "" if empty
    int currentMemory = 1;

    // --- keys ---
    void pressTrigger() { triggerFlag = true; }
    void pressAction (int which) { actionFlag = which; }       // 1 record, 2 over dub, 3 play
    int freezeState() const { return freezeShown.load(); }

    std::atomic<float> inputPeak { 0.0f };                     // the 7-LED meter (editor reads with exchange (0))

private:
    static juce::File memoryFile();
    void loadMemories();
    void saveMemories();

    e80::Engine vintageEngine, cleanEngine;
    e80::VintageIO io;
    bool lastVintage = true;
    int lastProgram = -1;
    std::vector<float> mono, wetL, wetR;
    int maxBlock = 512;
    juce::SmoothedValue<float> balSm, outSm, bypassSm;

    std::atomic<bool> triggerFlag { false };
    std::atomic<int> actionFlag { 0 };
    std::atomic<int> freezeShown { 0 };

    struct Memory { int program = -1; std::array<float, e80::kMaxParams> norm {}; float balance = 100, out = 100; };
    std::array<Memory, kLastMemory + 1> memories;              // index = memory number (31..90 used)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (The80sProcessor)
};
