#pragma once

// PreAmble as a plugin: the engine (PreambleEngine.h) under host parameters, with Face as its editor.
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/PreambleEngine.h"

class PreambleProcessor final : public juce::AudioProcessor
{
public:
    PreambleProcessor();

    void prepareToPlay (double sampleRate, int blockSize) override { pull(); engine.prepare (sampleRate); right.assign ((size_t) std::max (1, blockSize), 0.0f); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto out = l.getMainOutputChannelSet(), in = l.getMainInputChannelSet();
        return (out == juce::AudioChannelSet::stereo() && (in == out || in == juce::AudioChannelSet::mono())) || (out == juce::AudioChannelSet::mono() && in == out);
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "PreAmble"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& dest) override;
    void setStateInformation (const void* data, int size) override;

    void applyPreset (int index);

    preamble::Processor engine;
    juce::AudioProcessorValueTreeState state;
    std::vector<juce::RangedAudioParameter*> params;

    // the host parameters onto the engine (each block)
    void pull() { for (int i = 0; i < (int) params.size(); ++i) engine.set (i, params[(size_t) i]->convertFrom0to1 (params[(size_t) i]->getValue())); }

private:
    std::vector<float> right;      // the second channel when the track is mono
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreambleProcessor)
};
