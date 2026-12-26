#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/UfeqDsp.h"

// uFEQ: 32-band fine-tune parametric EQ, every band with its own type, width and channel (stereo / mid / side / left / right).
class UfeqProcessor : public juce::AudioProcessor
{
public:
    UfeqProcessor();
    ~UfeqProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "LevelTheField"; }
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

    static juce::String pid (int band, const char* what) { return "b" + juce::String (band + 1) + what; }   // "b7freq"
    ufeq::Band readBand (int band) const;
    double getSampleRate() const { return sr; }

    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

private:
    ufeq::Equalizer eq;
    double sr = 48000.0;
    juce::SmoothedValue<float> outSm;
    unsigned glidePos = 0;   // counts samples across blocks, so the glide doesn't depend on the block size

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UfeqProcessor)
};
