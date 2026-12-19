#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/G7Dsp.h"

// TheG7: circuit model of a vintage 7-band guitar graphic EQ (100 Hz .. 6.4 kHz and Level, +/-15).
class TheG7Processor : public juce::AudioProcessor
{
public:
    TheG7Processor();
    ~TheG7Processor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TheG7"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const char* const sliderIds[g7::kNumSliders];      // b100 .. b6k4, level

    std::array<double, g7::kNumSliders> readPositions() const;  // wiper positions from the sliders (for the editor's curve too)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    std::atomic<float> drive { 0.0f };     // how hard the op-amps are driven (1 = at the clip point), for the editor's light

private:
    static constexpr int oversampleLog2 = 1;    // 2x: keeps the top band where the parts put it
    static constexpr int subBlock = 32;         // host samples between slider updates

    g7::Eq eq;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    std::array<double, g7::kNumSliders> current {};
    double smoothCoeff = 0.1;
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheG7Processor)
};
