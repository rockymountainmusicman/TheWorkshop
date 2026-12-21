#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Adaa.h"

// MagVibe: circuit model of an optical vibrato/tremolo pedal.
//   Q2 phase-shift oscillator  ->  LED (current set by the Depth pot)  ->  LDR (slow, vactrol-like lag)
//   Audio: Q1 gain stage (gain ~1, soft-clips) -> R_source + C2 (0.1uF) -> LDR to ground || [C3 (0.22uF) -> R6 (1.5M)]
// The LDR sits in a voltage divider with C2, so it changes both the level and the low-end content of the signal.
// The two capacitors are solved exactly every sample (trapezoidal rule) while the LDR changes.
class MagVibeProcessor : public juce::AudioProcessor
{
public:
    MagVibeProcessor();
    ~MagVibeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MagVibe"; }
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

    std::atomic<float> ledDisplay { 0.0f };    // normalised LDR illumination, for the editor's LED

private:
    static constexpr int kMaxCh = 2;

    std::atomic<float> *pSpeed = nullptr, *pDepth = nullptr, *pLag = nullptr, *pSquash = nullptr,
                       *pDrive = nullptr, *pMix = nullptr, *pLevel = nullptr;

    double sr = 44100.0;
    double lfoPhase = 0.0;
    float light = 0.0f;                         // LDR illumination state (mA-equivalent, lagged)
    double vC2[kMaxCh] {}, i2p[kMaxCh] {}, vC3[kMaxCh] {}, i3p[kMaxCh] {};
    // Q1's asymmetric clipping, alias-suppressed without oversampling (second-order ADAA, see Adaa.h)
    ufx::adaa::Shaper<ufx::adaa::AsymSoftLimit> q1[kMaxCh] { { ufx::adaa::AsymSoftLimit { 2.7, 6.0 } }, { ufx::adaa::AsymSoftLimit { 2.7, 6.0 } } };
    juce::SmoothedValue<float> mixSm, levelSm, driveSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MagVibeProcessor)
};
