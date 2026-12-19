#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "LfoShape.h"

// TREM~GEM: two overlapping tremolos (LFO A and LFO B). Each LFO has its own speed (free Hz or host-tempo note value),
// shape (sine/triangle/square/saws/drawable), depth, phase and PAN (which side of the stereo image it tremolos).
// Both gains are multiplied, so they overlap. Cross-mod lets each LFO bend the other. Dry/wet, auto gain, output.
class TremProcessor : public juce::AudioProcessor
{
public:
    TremProcessor();
    ~TremProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Trem~Gem"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // factory presets (applied by the editor; they start from the default values and never touch the output trim)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);
    juce::AudioProcessorValueTreeState apvts;

    // drawable waves (one per LFO), read by the audio thread, edited by the GUI
    std::array<std::array<std::atomic<float>, tg::kTable>, 2> freeTable;
    // for the display
    std::atomic<float> phaseDisp[2] { 0.0f, 0.0f };
    std::atomic<float> gainDisp[2]  { 1.0f, 1.0f };   // current total tremolo gain, left / right

private:
    struct LfoPtrs
    {
        std::atomic<float> *rate, *sync, *div, *feel, *shape, *depth, *phase, *pan;
    };
    LfoPtrs lfo[2] {};
    std::atomic<float> *pMix = nullptr, *pAuto = nullptr, *pXmod = nullptr, *pSmooth = nullptr, *pOut = nullptr;

    double sr = 44100.0;
    double phase[2] { 0.0, 0.0 };
    float uPrev[2] { 1.0f, 1.0f };
    float smoothGain[2] { 1.0f, 1.0f };
    bool wasPlaying = false;
    juce::SmoothedValue<float> makeup[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TremProcessor)
};
