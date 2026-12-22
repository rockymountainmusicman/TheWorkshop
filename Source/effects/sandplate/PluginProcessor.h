#pragma once
#include "dsp/PlateDsp.h"
#include <juce_audio_utils/juce_audio_utils.h>

class SandPlateProcessor : public juce::AudioProcessor
{
public:
    SandPlateProcessor();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sand Plate"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::StringArray factoryNames();
    void applyFactory (int);

    // what the picture needs, written by the audio thread
    struct Picture
    {
        std::array<std::atomic<float>, 4> horn { 0.6f, 0.36f, 0.4f, 0.6f };
        std::array<std::atomic<float>, plate::numBands> level {};
    };
    Picture picture;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    double divisionBeats (int index, double barBeats) const;

    plate::Engine engine;
    std::vector<float> wetL, wetR;
    juce::SmoothedValue<float> mix, gain;
    std::atomic<float>*pSpeedL, *pSpeedR, *pSyncL, *pSyncR, *pDivL, *pDivR, *pLx, *pLy, *pRx, *pRy, *pTravel, *pDepth, *pRing,
        *pHeight, *pWheel, *pMix, *pOut, *pInput, *pBypass;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SandPlateProcessor)
};
