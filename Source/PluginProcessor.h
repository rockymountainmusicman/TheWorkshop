#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EffectFactory.h"
#include "dsp/InputGate.h"
#include "dsp/SlotRouting.h"

// The Workshop: two chains - the main chain and a stereo bus that runs after it - each holding the built-in effects and/or hosted
// VST3 plugins. Every built-in effect keeps its own controls and window.
class WorkshopProcessor : public juce::AudioProcessor,
                          public juce::ChangeBroadcaster,
                          private juce::AsyncUpdater
{
public:
    static constexpr int kMaxSlots = 16;        // per chain
    static constexpr int kNumChains = 2;        // 0 = main chain, 1 = stereo bus
    static constexpr int kLoadTimeoutMs = 60000;

    struct Slot
    {
        bool isVst3 = false;
        EffectType type = EffectType::King;     // built-in effects
        juce::PluginDescription desc;           // hosted plugins
        bool mono = false;                      // hosted plugin that only supports one channel
        std::unique_ptr<juce::AudioProcessor> proc;
        std::atomic<bool> bypass { false };

        // which side(s) the slot works on, and its pan (see dsp/SlotRouting.h); saved with rigs and sessions
        std::atomic<int>   side { wsroute::stereo };
        std::atomic<float> pan { 0.0f };          // -1 hard left .. +1 hard right

        // audio thread only
        wsroute::HoldDelay hold;                  // delays the untouched side by the slot's latency
        wsroute::Gains lastGains;
        int lastSide = -1;

        juce::String name() const { return isVst3 ? desc.name : juce::String (effectInfo (type).name); }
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
    int  addEffect (int chain, EffectType);                 // returns the new slot's index, or -1
    void addVst3 (int chain, const juce::PluginDescription&, std::function<void (juce::String)> done);   // done ("") on success
    void removeSlot (int chain, int index);
    void moveSlot (int chain, int from, int to);
    void setSlotBypass (int chain, int index, bool bypassed);
    int  getNumSlots (int chain) const;
    Slot* getSlot (int chain, int index) const;             // message thread only
    juce::AudioProcessor* getSlotProcessor (int chain, int index) const;
    void setSlotSide (int chain, int index, int side);
    void setSlotPan (int chain, int index, float pan);      // -1 .. +1

    // --- folders ---
    static juce::File getRigFolder();                       // Documents / The Workshop (saved rigs)
    static juce::File getDataFolder();                      // AppData / Roaming / The Workshop
    static juce::File getAssetFolder (const juce::String& kind);   // .../IRs or .../NAMs
    juce::Array<juce::File> listRigs() const;

    // --- packs (rigs bundled with their IRs and NAM models; see pack/PackFormat.h) ---
    static juce::File findPackInstallerExe();               // the installer program, or an empty File if it is not installed

    bool saveRigFile (const juce::File&);
    bool loadRigFile (const juce::File&);

    // --- VST3 library ---
    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList knownPlugins;
    void scanForVst3();                                     // call from a background thread
    void cancelScan() { scanCancel = true; }
    std::atomic<bool> scanning { false };
    std::atomic<int>  scanDone { 0 }, scanTotal { 0 }, lastScanSkipped { 0 };
    juce::String getScanCurrent() const { const juce::ScopedLock sl (statusLock); return scanCurrent; }

    juce::String getStatus() const { const juce::ScopedLock sl (statusLock); return status; }
    void setStatus (const juce::String& s) { { const juce::ScopedLock sl (statusLock); status = s; } sendChangeMessage(); }

    // The editor sets this so it can drop the effect window it is showing before the chain is replaced.
    std::function<void()> beforeChainChange;

    int selectedChain = 0;                                  // remembered for the editor
    int selectedSlot = -1;

    // output meters (audio thread writes, editor reads with exchange (0))
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
    std::atomic<bool>  gateIsOpen { true };     // for the editor's gate light

private:
    void handleAsyncUpdate() override;
    std::unique_ptr<juce::XmlElement> buildStateXml (bool forRigFile);
    void scheduleState (std::unique_ptr<juce::XmlElement>);
    std::unique_ptr<Slot> makeSlot (EffectType, const juce::String* base64State, bool bypassed);
    std::unique_ptr<Slot> makeVst3Slot (std::unique_ptr<juce::AudioPluginInstance>, const juce::PluginDescription&,
                                        const juce::String* base64State, bool bypassed, juce::String& error);
    juce::File importAsset (const juce::String& kind, const juce::File& source) const;
    void restoreAsset (Slot&, const juce::XmlElement& slotXml, const juce::XmlElement& root);
    void updateLatency();
    void runChains (juce::AudioBuffer<float>&);
    void processSlot (Slot&, juce::AudioBuffer<float>&);

    // plugin scan / load bookkeeping
    juce::File pluginDataFolder() const;
    juce::File pluginListFile() const { return pluginDataFolder().getChildFile ("plugin-list.xml"); }
    juce::File blacklistFile() const { return pluginDataFolder().getChildFile ("scan-blacklist.txt"); }
    juce::File loadingMarker() const { return pluginDataFolder().getChildFile ("loading.txt"); }
    void addToBlacklist (const juce::String& path);
    void dropPlugin (const juce::PluginDescription&);
    void savePluginList();

    mutable juce::CriticalSection lock;
    std::vector<std::unique_ptr<Slot>> slots[kNumChains];

    juce::CriticalSection pendingLock;
    std::unique_ptr<juce::XmlElement> pendingState;

    mutable juce::CriticalSection statusLock;
    juce::String status, scanCurrent;
    std::atomic<bool> scanCancel { false };
    std::shared_ptr<int> lifeToken = std::make_shared<int> (0);    // callbacks check this before touching 'this'

    double sr = 44100.0;
    int block = 512;
    juce::AudioBuffer<float> scratch;             // a slot's input when it runs on one side or in mono
    juce::SmoothedValue<float> masterSm;
    wsgate::InputGate gate;
    juce::MidiBuffer emptyMidi;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WorkshopProcessor)
};
