#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/KingCircuit.h"

class TheKingProcessor : public juce::AudioProcessor
{
public:
    TheKingProcessor();
    ~TheKingProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Unicycle"; }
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

    // factory presets (applied by the editor; they do not touch the trims)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    // what the volume knob's value box shows, and how much louder than 10 an old song is (0 for anything new)
    juce::String volumeText (int channel, double knob) const;
    float getKeptDb (int channel) const { return keptDb[channel].load(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    static constexpr int subBlock = 16;      // samples between control updates

    std::atomic<float> keptDb[2] { 0.0f, 0.0f };   // old songs louder than the volume knob now goes (dsp/VolumeTaper.h)
    king::ChannelParams readParams (int channel) const;

    king::KingChannel channels[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheKingProcessor)
};
