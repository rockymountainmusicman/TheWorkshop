#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/DirectBox.h"

class DirectLineProcessor : public juce::AudioProcessor
{
public:
    DirectLineProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;    // keeps the latency

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Direct Line"; }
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

    // ---- read by the panel ----
    std::atomic<float> vu { 0.0f };         // average level out, as a sine's peak: 1 = 0 dBFS
    std::atomic<float> push { 0.0f };       // how hard the circuit is driven: 1 = as far as the real kind goes. Holds the peaks for a while
    std::atomic<bool> calling { false };    // is there any sound coming in?

private:
    dl::Params readParams() const;
    void process (juce::AudioBuffer<float>&, bool active);

    dl::Engine engine;
    double rate = 48000.0, average = 0.0, held = 0.0;
    int quiet = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DirectLineProcessor)
};
