#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/PacerDsp.h"

// ThePacer: seven panning machines, from the first moving-sound experiments to the triggered rack panners.
class ThePacerProcessor : public juce::AudioProcessor
{
public:
    ThePacerProcessor();
    ~ThePacerProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ThePacer"; }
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

    // where the sound is, for the display
    const pacer::Telemetry& telemetry() const { return pacerDsp.telemetry; }
    std::atomic<float> level { 0.0f };

    static const juce::StringArray& machineNames();

private:
    pacer::Settings readSettings() const;

    pacer::Pacer pacerDsp;
    std::vector<float> dryL, dryR;
    juce::SmoothedValue<float> bypassSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThePacerProcessor)
};
