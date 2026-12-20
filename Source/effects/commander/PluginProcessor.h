#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/CommanderDsp.h"

// TheCommander: FET compander. A fast FET-style compressor and a downward expander, alone or together (see dsp/CommanderDsp.h).
class TheCommanderProcessor : public juce::AudioProcessor
{
public:
    TheCommanderProcessor();
    ~TheCommanderProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TheCommander"; }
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

    std::atomic<float> grDb { 0.0f }, inPeak { 0.0f }, outPeak { 0.0f };   // for the meters

private:
    cmdr::Params readParams() const;
    cmdr::Compander comp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheCommanderProcessor)
};
