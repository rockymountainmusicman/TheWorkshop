#pragma once

// UltimateFX as a VST3 (and Audio Unit) plugin: the engine (UltimateEngine.h) under host parameters, with UltimateFace as its editor.
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/UltimateEngine.h"
#include "UltimateFace.h"

class UltimateFXProcessor final : public juce::AudioProcessor
{
public:
    UltimateFXProcessor();

    void prepareToPlay (double sampleRate, int) override { pull(); engine.prepare (sampleRate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto out = l.getMainOutputChannelSet();
        return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && l.getMainInputChannelSet() == out;
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "UltimateFX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& dest) override;
    void setStateInformation (const void* data, int size) override;

    ufx::Processor engine;
    juce::AudioProcessorValueTreeState state;
    std::array<juce::RangedAudioParameter*, ufx::kParams> params {};

    // the host parameters onto the engine (each block)
    void pull() { for (int i = 0; i < ufx::kParams; ++i) ufx::setParam (engine, i, params[(size_t) i]->convertFrom0to1 (params[(size_t) i]->getValue())); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UltimateFXProcessor)
};
