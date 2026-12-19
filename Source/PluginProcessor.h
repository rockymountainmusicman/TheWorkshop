#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EffectFactory.h"
#include "dsp/InputGate.h"

// The Workshop: a chain of the eleven built-in effects. Every effect keeps its own controls and window.
class WorkshopProcessor : public juce::AudioProcessor,
                          public juce::ChangeBroadcaster,
                          private juce::AsyncUpdater
{
public:
    static constexpr int kMaxSlots = 16;

    struct Slot
    {
        EffectType type = EffectType::King;
        std::unique_ptr<juce::AudioProcessor> proc;
        std::atomic<bool> bypass { false };
    };

    WorkshopProcessor();
    ~WorkshopProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Workshop"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // --- chain editing (message thread only) ---
    int  addEffect (EffectType);                 // returns the new slot's index, or -1
    void removeSlot (int index);
    void moveSlot (int from, int to);
    void setSlotBypass (int index, bool bypassed);
    int  getNumSlots() const;
    Slot* getSlot (int index) const;             // message thread only
    juce::AudioProcessor* getSlotProcessor (int index) const;

    // Folder for saved rigs: Documents/The Workshop (created if it does not exist)
    static juce::File getRigFolder();
    juce::Array<juce::File> listRigs() const;

    bool saveRigFile (const juce::File&);
    bool loadRigFile (const juce::File&);

    // The editor sets this so it can drop the effect window it is showing before the chain is replaced.
    std::function<void()> beforeChainChange;

    int selectedSlot = -1;                       // remembered for the editor

    // output meters (audio thread writes, editor reads with exchange (0))
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
    std::atomic<bool>  gateIsOpen { true };     // for the editor's gate light

private:
    void handleAsyncUpdate() override;
    std::unique_ptr<juce::XmlElement> buildStateXml();
    void scheduleState (std::unique_ptr<juce::XmlElement>);
    std::unique_ptr<Slot> makeSlot (EffectType, const juce::String* base64State, bool bypassed);
    void updateLatency();
    void runChain (juce::AudioBuffer<float>&);

    mutable juce::CriticalSection lock;
    std::vector<std::unique_ptr<Slot>> slots;

    juce::CriticalSection pendingLock;
    std::unique_ptr<juce::XmlElement> pendingState;

    double sr = 44100.0;
    int block = 512;
    juce::SmoothedValue<float> masterSm;
    wsgate::InputGate gate;
    juce::MidiBuffer emptyMidi;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WorkshopProcessor)
};
