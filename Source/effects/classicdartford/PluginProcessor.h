#pragma once
#include "dsp/Dartford.h"
#include <juce_audio_utils/juce_audio_utils.h>

class DartfordProcessor : public juce::AudioProcessor
{
public:
    DartfordProcessor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Classic Dartford"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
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

    std::atomic<float> heat { 0.0f };                        // how hard the grids are pushed since the picture last asked; 1 = at the limit
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    dartford::Params params() const;
    dartford::Engine engine;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> wet, out;
    std::atomic<float>*pInput, *pPlug, *pJack, *pNormal, *pBoost, *pTreble, *pBass, *pCut, *pKick, *pKickDb, *pOut, *pBypass;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DartfordProcessor)
};
