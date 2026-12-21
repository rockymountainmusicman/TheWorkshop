#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/QuietDsp.h"

// Quiet On The Set: spectral noise suppression with a learned noise print and an adaptive noise floor (see dsp/QuietDsp.h).
class QuietProcessor : public juce::AudioProcessor
{
public:
    QuietProcessor();
    ~QuietProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Quiet On The Set"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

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

    // the noise print: Learn while only the noise plays (it is saved with the session and in your presets)
    void setLearning (bool on) { denoiser.setLearning (on); }
    bool isLearning() const { return denoiser.isLearning(); }
    bool hasPrint() const { return denoiser.hasPrint(); }
    void clearPrint() { denoiser.setPrint ({}); }

    const quiet::Display& display() const { return denoiser.display; }
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };

private:
    quiet::Params readParams() const;
    quiet::Denoiser denoiser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuietProcessor)
};
