#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include "../../AssetUser.h"

namespace nam { class DSP; }

// NAM Input: loads a Neural Amp Modeler capture (.nam) and plays your guitar through it. Mono model: the two sides are
// summed, processed once, and sent to both sides.
class NamFxProcessor : public juce::AudioProcessor,
                       public AssetUser,
                       public juce::ChangeBroadcaster
{
public:
    NamFxProcessor();
    ~NamFxProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NAM Input"; }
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

    // message thread
    bool loadModel (const juce::File&, juce::String& error);
    void clearModel();
    juce::String getModelName() const;
    juce::String getStatus() const;
    bool hasModel() const;
    juce::File getLastFolder() const;

    // AssetUser (used by The Workshop to keep a copy of the model in its library folder)
    const char* assetKind() const override { return "nam"; }
    juce::File getAssetFile() const override { const juce::ScopedLock sl (infoLock); return modelPath.isNotEmpty() ? juce::File (modelPath) : juce::File(); }
    bool loadAssetFile (const juce::File& f) override { juce::String err; return loadModel (f, err); }

    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };

private:
    std::shared_ptr<nam::DSP> getModel();

    juce::SpinLock modelLock;                 // guards only the pointer swap
    std::shared_ptr<nam::DSP> model;
    juce::String modelPath, modelName, status;
    mutable juce::CriticalSection infoLock;

    double sr = 48000.0;
    int maxBlock = 512;
    std::vector<float> mono, scratch;
    juce::SmoothedValue<float> inSm, outSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamFxProcessor)
};
