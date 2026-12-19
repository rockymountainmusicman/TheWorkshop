#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/GoldCircuit.h"

class TheHorsemanProcessor : public juce::AudioProcessor
{
public:
    TheHorsemanProcessor();
    ~TheHorsemanProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Horseman"; }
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

    // factory presets (applied by the editor; they do not touch the trims)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    static constexpr int oversampleFactorLog2 = 2;   // 4x
    static constexpr int subBlock = 64;

    gold::ChannelParams readParams() const;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int maxBlock = 512;   // largest chunk handed to the oversampler (hosts may send bigger blocks)
    gold::GoldChannel channels[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheHorsemanProcessor)
};
