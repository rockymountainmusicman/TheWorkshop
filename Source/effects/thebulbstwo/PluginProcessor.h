#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "BulbsDsp.h"

// The Bulbs Two: tube saturator (six tube voicings, triode / pentode, bias, drive, mix, high-pass and low-pass).
class BulbsTwoProcessor : public juce::AudioProcessor
{
public:
    BulbsTwoProcessor();
    ~BulbsTwoProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Bulbs Two"; }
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

    bulbs2::Params readTubeParams() const;       // for the editor's curve
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    std::atomic<float> outPeak { 0.0f };         // glow of the bulbs follows the output level

private:
    static constexpr int subBlock = 32;          // samples between operating-point updates

    int maxBlock = 512;
    double sr = 44100.0;

    bulbs2::CurveTable curveTable;                // the tube curve for ADAA (alias suppression without oversampling)
    bulbs2::Stage stage[2];
    bulbs2::Biquad hp[2];
    bulbs2::PostFilter post[2];
    ufx::adaa::LinearMatch dryMatch[2], dryMatch2[2];   // the dry side through the tube path's linear response (the
                                                        // tube curve and its ceiling: two ADAA stages), for the mix
    double lastHpHz = -1.0, lastLpHz = -1.0;
    int lastTube = -1;
    juce::SmoothedValue<float> driveSm, biasSm, mixSm, outSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BulbsTwoProcessor)
};
