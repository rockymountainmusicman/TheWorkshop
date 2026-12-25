#pragma once
#include "Circuit.h"
#include <juce_audio_utils/juce_audio_utils.h>

// The plugin around a pedal circuit: three knobs, one switch, input trim, bypass and presets. Each pedal gives a Spec and its circuit.
namespace theulyssespedal
{
struct Preset { const char* name; float drive, tone, level; int voice; };

struct Spec
{
    const char* name; const char* tagline;
    const char* knob[3]; const char* help[3];                    // drive, tone, level: what this pedal calls them
    const char* voice; juce::StringArray voices; const char* voiceHelp;
    std::vector<Preset> presets;                                 // the first one is how it opens
};

class Processor : public juce::AudioProcessor
{
public:
    explicit Processor (Spec);
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void prepareToPlay (double, int) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;         // each pedal's editor file defines this
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return spec.name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::StringArray presetNames() const;
    void applyPreset (int);

    const Spec spec;
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> loudest { 0.0f };                         // highest input since the picture last asked

protected:
    virtual int start (double rate, const Settings&) = 0;        // returns the delay in samples
    virtual void run (float* const*, int channels, int n, const Settings&) = 0;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout (const Spec&);
    Settings settings() const;
    std::atomic<float>*pDrive, *pTone, *pLevel, *pVoice, *pTrim, *pBypass;
    juce::AudioBuffer<float> dry; std::array<std::array<float, 16>, 2> past {}; int delay = 0, at = 0;
    juce::SmoothedValue<float> wet, trim;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

template <class Circuit> class ProcessorFor : public Processor
{
public:
    using Processor::Processor;
    void reset() override { engine.reset(); }
private:
    int start (double rate, const Settings& s) override { engine.prepare (rate, s); return engine.latency(); }
    void run (float* const* x, int channels, int n, const Settings& s) override { engine.process (x, channels, n, s); }
    Engine<Circuit> engine;
};
}
