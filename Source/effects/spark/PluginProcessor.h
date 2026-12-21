#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Adaa.h"

// Spark Exciter - harmonic exciter.
// Signal flow:  input -> high-pass (Frequency) -> Drive -> saturator (Character: odd <-> even harmonics; alias-suppressed with ADAA, no oversampling)
//               -> high-pass again (removes DC / low-end junk) -> Amount -> added to the untouched (phase-matched) input -> Output
class SparkProcessor : public juce::AudioProcessor
{
public:
    SparkProcessor();
    ~SparkProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Spark Exciter"; }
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

    std::atomic<float> wetPeak { 0.0f };   // for the editor's activity meter

private:
    void processChunk (juce::dsp::AudioBlock<float> block);

    static constexpr int kMaxChannels = 2;

    juce::dsp::LinkwitzRileyFilter<float> hpIn, hpOut;
    ufx::adaa::Shaper<ufx::adaa::Tanh> sat[kMaxChannels];    // the saturator (second-order ADAA, see Adaa.h)
    ufx::adaa::LinearMatch dryMatch[kMaxChannels];           // the dry side through the saturator's linear response

    juce::AudioBuffer<float> dryBuf, wetBuf;
    juce::SmoothedValue<float> driveSm, amountSm, outSm, biasSm;

    std::atomic<float>* pFreq = nullptr;
    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pChar = nullptr;
    std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pOut = nullptr;
    std::atomic<float>* pListen = nullptr;

    double sr = 44100.0;
    int maxBlock = 512;
    float lastFreq = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SparkProcessor)
};
