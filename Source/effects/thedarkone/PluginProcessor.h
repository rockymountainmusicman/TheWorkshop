#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/DarkDsp.h"

// TheDarkOne: two-stage mastering compressor (optical, then discrete VCA) with Nickel / Iron / Steel output transformers.
class TheDarkOneProcessor : public juce::AudioProcessor
{
public:
    TheDarkOneProcessor();
    ~TheDarkOneProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TheDarkOne"; }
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
    juce::String getPresetName (int) const;
    void applyPreset (int);

    // meters: gain reduction of each stage (dB) and the output peak; the editor reads with exchange (0)
    std::atomic<float> optoGr { 0.0f }, discreteGr { 0.0f }, outPeak { 0.0f };

private:
    dark::Settings readSettings() const;

    static constexpr int oversampleLog2 = 1;
    dark::Compressor comp;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    std::vector<double> bufL, bufR, dryL, dryR;
    int maxBlock = 512;
    juce::SmoothedValue<float> bypassSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheDarkOneProcessor)
};
