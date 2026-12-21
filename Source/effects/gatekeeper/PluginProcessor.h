#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/GateDsp.h"

// GateKeeper: gate, expander and ducker with hysteresis, hold, lookahead, sidechain filters and an external key input
// (see dsp/GateDsp.h).
class GateKeeperProcessor : public juce::AudioProcessor
{
public:
    GateKeeperProcessor();
    ~GateKeeperProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "GateKeeper"; }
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

    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    // The scrolling display: one frame every 10 ms (peak levels in dB, reduction as a positive dB value).
    struct Frame { std::atomic<float> inDb { -140.0f }, outDb { -140.0f }, keyDb { -140.0f }, grDb { 0.0f }; };
    static constexpr int kFrames = 1024;
    std::array<Frame, kFrames> frames;
    std::atomic<int> framesWritten { 0 };
    std::atomic<bool> gateOpen { false }, externalKeyActive { false };

    gk::Params readParams() const;

private:
    gk::Gate gate;
    int frameLen = 480, frameCount = 0;
    float fIn = 0, fOut = 0, fGr = 0;
    double fKey = -140.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GateKeeperProcessor)
};
