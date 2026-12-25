#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/WallLimiter.h"

class BricklayerProcessor : public juce::AudioProcessor
{
public:
    BricklayerProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;    // keeps the latency

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Bricklayer"; }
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

    // factory presets (applied by the editor)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- read by the panel ----
    // One slice for every 10 ms: the incoming peak in dB from the ceiling, and the most the wall took off.
    static constexpr int historySize = 1024;
    std::array<std::atomic<float>, historySize> historyIn, historyCut;
    std::atomic<juce::uint32> historyCount { 0 };
    std::atomic<float> reductionDb { 0.0f }, highestOutDb { -100.0f }, comeDownDb { 0.0f };
    std::atomic<int> foremanState { 0 };
    std::atomic<bool> resetHighest { false };

private:
    wall::Params readParams() const;
    void process (juce::AudioBuffer<float>&, bool active);

    juce::SpinLock changing;             // held while a new limiter is swapped in
    bool ready = false;
    wall::Limiter limiter;
    wall::Foreman foreman;
    int sliceLength = 480, sliceAt = 0;
    double sliceIn = 0.0, sliceCut = 0.0, highest = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BricklayerProcessor)
};
