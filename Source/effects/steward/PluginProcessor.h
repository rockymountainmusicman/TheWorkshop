#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/LevelRider.h"

class TheStewardProcessor : public juce::AudioProcessor
{
public:
    TheStewardProcessor();
    ~TheStewardProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Steward"; }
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
    static double referenceDbfsForIndex (int index);

    // meter values for the editor (written by the audio thread)
    std::atomic<float> inVu { -20.0f }, outVu { -20.0f }, gainDb { 0.0f }, limiterDb { 0.0f },
                       holding { 0.0f }, peakOutDb { -100.0f }, loudness { -100.0f };

private:
    steward::Params readParams() const;

    steward::LevelRider rider;
    int meterCounter = 0, meterInterval = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheStewardProcessor)
};
