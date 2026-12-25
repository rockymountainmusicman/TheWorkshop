#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "dsp/TunerDsp.h"

// Chromatic tuner with an adjustable reference pitch (A = 430 .. 444 Hz). The audio passes through untouched, or is muted
// while you tune.
class TunerFxProcessor : public juce::AudioProcessor
{
public:
    TunerFxProcessor();
    ~TunerFxProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The U-Tuner"; }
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

    // the most recent n samples (n <= kBuf), oldest first; used by the editor's pitch detector
    void copyLatest (float* dest, int n) const;
    double getSampleRate() const { return sr; }
    static constexpr int kBuf = 16384;

private:
    std::array<float, kBuf> ring {};
    std::atomic<int> writePos { 0 };
    double sr = 48000.0;
    juce::SmoothedValue<float> muteSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerFxProcessor)
};
