#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/BulbsDsp.h"

// TheBulbs: tube saturator (six tube voicings, triode / pentode, bias, drive, mix, high-pass and low-pass).
class TheBulbsProcessor : public juce::AudioProcessor
{
public:
    TheBulbsProcessor();
    ~TheBulbsProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TheBulbs"; }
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

    bulbs::Params readTubeParams() const;       // for the editor's curve
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    std::atomic<float> outPeak { 0.0f };         // glow of the bulbs follows the output level

private:
    static constexpr int oversampleLog2 = 2;     // 4x
    static constexpr int subBlock = 64;          // oversampled samples between operating-point updates

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int maxBlock = 512;
    double sr = 44100.0;

    bulbs::Stage stage[2];
    bulbs::Biquad hp[2];
    bulbs::PostFilter post[2];
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 4096 };
    juce::AudioBuffer<float> dryBuf;
    double lastHpHz = -1.0, lastLpHz = -1.0;
    int lastTube = -1;
    juce::SmoothedValue<float> driveSm, biasSm, mixSm, outSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheBulbsProcessor)
};
