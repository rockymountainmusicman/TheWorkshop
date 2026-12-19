#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/WydeDsp.h"

// TheWyde: mid/side stereo widener. Only the side signal is processed, so the mono sum never changes (no phasing).
class TheWydeProcessor : public juce::AudioProcessor
{
public:
    TheWydeProcessor();
    ~TheWydeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TheWyde"; }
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

    std::atomic<float> corrIn { 1.0f }, corrOut { 1.0f };   // stereo correlation before / after, for the meter

private:
    wyde::Widener widener;
    wyde::Correlation cIn, cOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheWydeProcessor)
};
