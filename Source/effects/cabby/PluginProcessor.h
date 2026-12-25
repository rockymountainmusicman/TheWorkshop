#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/CabbyDsp.h"
#include "dsp/IrLibrary.h"

// Cabby: up to five speaker cabinet IRs, lined up and folded into one. The engine is dsp/CabbyDsp.h. A background thread builds the
// finished IR whenever a cabinet or a knob changes, and the audio thread only ever runs that one stereo convolution.
class CabbyProcessor final : public juce::AudioProcessor, private juce::Thread
{
public:
    CabbyProcessor();
    ~CabbyProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override         { process (b, true); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { process (b, false); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Cabby"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return tail.load(); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String slotId (const char* what, int slot) { return what + juce::String (slot + 1); }

    // factory presets: the knobs only, never which cabinets are loaded
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);

    // ---- cabinets (message thread) ----
    struct Item { juce::String name, group; juce::File left, right; };          // one entry of the library
    int  setFolder (const juce::File&);                                         // returns how many it found
    juce::File getFolder() const { return folder; }
    const std::vector<Item>& getLibrary() const { return library; }
    bool loadFile  (int slot, const juce::File&, juce::String& error);          // finds the other half of an L / R pair itself
    bool loadItem  (int slot, int index, juce::String& error);
    void loadHouse (int slot, int index);
    void clearCab  (int slot);
    int  loadFive  (int first, juce::String& error);                            // five in a row from the library
    void step (int slot, int by, juce::String& error);                          // the next one in the library (or of the house cabinets)
    juce::String getCabName (int slot) const;
    juce::String getCabInfo (int slot) const;
    int  libraryIndexOf (int slot) const;

    // replacements for a cabinet that does not fit, best first. index: in the library, or a house cabinet
    struct Pick { int index = -1; bool house = false; float score = 0; juce::String name; };
    std::vector<Pick> getPicks (int slot) const;
    bool loadPick (int slot, const Pick&, juce::String& error);

    std::shared_ptr<const cabby::Result> getResult() const { const juce::ScopedLock sl (resultLock); return result; }
    bool isBuilding() const { return busy.load(); }
    void waitUntilBuilt();                                                      // for the tests

private:
    struct Cab { cabby::Ir ir; juce::String name, info, path, pathR; int house = -1; };
    static constexpr int numKnobs = 13 + 6 * cabby::numSlots;
    using Knobs = std::array<float, numKnobs>;
    Knobs readKnobs() const;
    static cabby::Settings toSettings (const Knobs&);

    void run() override;
    void build (const Knobs&);                                                  // under rackLock
    void findPicks();
    void setCab (int slot, Cab);
    static bool readFile (const juce::File&, cabby::Ir&, juce::String& error);
    static bool readPair (const juce::File&, const juce::File&, cabby::Ir&, juce::String& error);
    void process (juce::AudioBuffer<float>&, bool active);

    std::array<std::atomic<float>*, numKnobs> knobs {};
    std::atomic<float>* activeParam = nullptr; std::atomic<float>* outputParam = nullptr;

    juce::CriticalSection rackLock;                                             // cabs and rack
    std::array<Cab, cabby::numSlots> cabs;
    cabby::Rack rack;
    std::atomic<int> cabVersion { 1 }, libraryVersion { 0 };
    int builtVersion = 0, pickedVersion = 0; Knobs builtKnobs {};
    std::atomic<bool> busy { false };
    juce::File folder; std::vector<Item> library; mutable juce::CriticalSection libraryLock;
    std::array<std::vector<Pick>, cabby::numSlots> picks; mutable juce::CriticalSection pickLock;
    std::shared_ptr<const cabby::Result> result; juce::CriticalSection resultLock;

    // to the audio thread
    juce::SpinLock handLock; juce::AudioBuffer<float> handed; bool handedNew = false, handedThrough = true;
    juce::dsp::Convolution conv;
    juce::AudioBuffer<float> work;
    juce::SmoothedValue<float> wet, output;
    bool through = true; int maxBlock = 512; double fs = 48000; bool ready = false;
    std::atomic<double> tail { 0.0 };

    JUCE_DECLARE_WEAK_REFERENCEABLE (CabbyProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabbyProcessor)
};
