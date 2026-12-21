#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/PoolDeckDsp.h"

// The Pool Deck EQ: passive-style low/high program EQ combined with a three-section tube mid-range EQ and a gentle tube stage.
class PoolDeckProcessor : public juce::AudioProcessor
{
public:
    PoolDeckProcessor();
    ~PoolDeckProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Pool Deck EQ"; }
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

    // the EQ settings as currently set on the knobs (the editor draws its curve from this)
    pooldeck::Settings readSettings() const;
    double getSampleRateForDisplay() const { return sr; }

    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

private:
    pooldeck::HybridEq eq;
    pooldeck::TubeStage tube;     // alias-suppressed (ADAA), no oversampling
    pooldeck::Settings lastSettings;
    bool forceUpdate = true;
    double sr = 44100.0;
    juce::SmoothedValue<float> inSm, mixSm, outSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PoolDeckProcessor)
};
