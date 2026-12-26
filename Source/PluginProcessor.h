#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EffectFactory.h"
#include "dsp/InputGate.h"
#include "dsp/SlotRouting.h"
#include "dsp/LaneMix.h"
#include "dsp/SlotSleep.h"
#include "dsp/Patchbay.h"
#include <array>
#include "bookends/Bookends.h"

// The Workshop: four parallel lanes (A to D), each its own isolated chain fed from the input, mixed together into a stereo bus
// that runs after them (see dsp/LaneMix.h). Every chain holds built-in effects and/or hosted VST3 plugins, and every built-in
// effect keeps its own controls and window.
//
// Chain numbers (saved in rigs): 0 = lane A, 1 = stereo bus, 2 = lane B, 3 = lane C, 4 = lane D. Lane A and the bus keep the
// numbers the main chain and the bus always had, so older rigs and sessions load unchanged.
class WorkshopProcessor : public juce::AudioProcessor,
                          public juce::ChangeBroadcaster,
                          private juce::AsyncUpdater
{
public:
    static constexpr int kMaxSlots = 16;        // per chain
    static constexpr int kNumChains = 5;        // lanes A-D and the stereo bus (numbers above)
    static constexpr int kBusChain = 1;
    static constexpr int laneChain (int lane)   { return lane == 0 ? 0 : lane + 1; }          // lane 0..3 -> chain
    static constexpr int laneOfChain (int c)    { return c == 0 ? 0 : (c == kBusChain ? -1 : c - 1); }   // -1 = the bus
    static constexpr int kDisplayOrder[kNumChains] = { 0, 2, 3, 4, 1 };                       // A, B, C, D, Bus
    static juce::String chainName (int c)       { return c == kBusChain ? juce::String ("Stereo bus") : juce::String (wslane::laneName (laneOfChain (c))); }

    // a lane's mix settings (message thread writes, audio thread reads); saved with rigs and sessions
    struct Lane
    {
        std::atomic<int>   input { wslane::both };
        std::atomic<float> levelDb { 0.0f }, pan { 0.0f };
        std::atomic<bool>  mute { false }, solo { false }, invert { false };
        std::atomic<unsigned> from { wslane::kFromInput };   // TheVirtualPatchbay cables in: bit 0 = the input, 1 + k = lane k
        std::atomic<bool>  postFader { false };    // its sends to later lanes carry its level, pan, polarity and mute
        std::atomic<int>   out { wslane::outAuto };
        std::atomic<float> alignMs { 0.0f };       // manual time align of the whole lane, 0 .. 20 ms (not compensated)
        std::atomic<int>   cableMode[wslane::kNumLanes + 1] {};       // what each cable in carries (wslane::Input): [0] the input, 1 + k = lane k
        // its strip in the mix's mixer: only what the mix gets, never what other lanes get
        std::atomic<int>   mixMode { wslane::both };
        std::atomic<float> mixLevelDb { 0.0f }, mixPan { 0.0f };
        std::atomic<bool>  mixMute { false };

        // A new Workshop: only lane A is connected; the others wait for a cable. Level and pan go along on every cable.
        void setDefaults (bool first)
        {
            input = wslane::both; levelDb = 0.0f; pan = 0.0f; mute = false; solo = false; invert = false;
            from = first ? wslane::kFromInput : 0u; postFader = true; out = wslane::outAuto; alignMs = 0.0f;
            for (auto& m : cableMode) m = wslane::both;
            mixMode = wslane::both; mixLevelDb = 0.0f; mixPan = 0.0f; mixMute = false;
        }
        void writeTo (juce::XmlElement&, int lane) const;      // sessions, rigs and saved routings
        void readFrom (const juce::XmlElement&, int lane);

        // meters for the patchbay (audio thread writes, editor reads)
        std::atomic<float> peak { 0.0f }, correlation { 0.0f };
        std::atomic<bool>  hasRest { false };      // other lanes are heard, so the correlation means something
        wslane::Mix mix() const
        {
            wslane::Mix m { input.load(), levelDb.load(), pan.load(), invert.load(), from.load(), out.load(), 0, postFader.load() };
            for (int k = 0; k <= wslane::kNumLanes; ++k) m.cableMode[k] = cableMode[k].load();
            m.mixMode = mixMode.load(); m.mixLevelDb = mixLevelDb.load(); m.mixPan = mixPan.load();
            return m;
        }
    };
    Lane& getLane (int lane) { return lanes[(size_t) juce::jlimit (0, wslane::kNumLanes - 1, lane)]; }

    // --- TheVirtualPatchbay ---
    wslane::Plan currentPlan() const;                       // what plays and what is heard, for the patchbay view
    void applyConfig (int index);                           // one of the ready-made routings (dsp/Patchbay.h)
    static juce::File getPatchFolder();                     // AppData / The Workshop / Patchbay (saved routings)
    bool savePatchFile (const juce::File&) const;           // the lanes' routing and mix, without the effects
    bool loadPatchFile (const juce::File&);
    void laneSettingsChanged() { updateLatency(); sendChangeMessage(); }   // after the editor changes a lane's source or out
    juce::String chainSummary (int chain) const;            // "NAM > IR > The Dual"
    static constexpr int kLoadTimeoutMs = 60000;

    struct Slot
    {
        bool isVst3 = false;
        EffectType type {};                       // built-in effects
        juce::PluginDescription desc;           // hosted plugins
        bool mono = false;                      // hosted plugin that only supports one channel
        struct Poke : juce::AudioProcessorListener              // a control moved: a resting effect has to run again
        {
            std::atomic<bool> hit { false };
            void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { hit.store (true); }
            void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override { hit.store (true); }
        } poke;                                                 // before proc, so it outlives it
        std::unique_ptr<juce::AudioProcessor> proc;
        std::atomic<bool> bypass { false };

        // which side(s) the slot works on, and its pan (see dsp/SlotRouting.h); saved with rigs and sessions
        std::atomic<int>   side { wsroute::stereo };
        std::atomic<float> pan { 0.0f };          // -1 hard left .. +1 hard right
        std::atomic<bool>  invert { false };      // polarity of the slot's output
        std::atomic<float> alignMs { 0.0f };      // manual time align: delays the slot's output, 0 .. 20 ms

        // audio thread only
        wsroute::HoldDelay hold;                  // delays the untouched side by the slot's latency
        wsroute::SlotAlign align;                 // time align and polarity
        wsroute::Gains lastGains;
        int lastSide = -1;
        wssleep::Sleeper sleeper;                 // see dsp/SlotSleep.h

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
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    umberfield::Bookends bookends { *this, apvts };   // the pedal's booster and Fetzer Valve, around the whole rack
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // --- chain editing (message thread only) ---
    int  addEffect (int chain, EffectType);                 // returns the new slot's index, or -1
    void addVst3 (int chain, const juce::PluginDescription&, std::function<void (juce::String)> done,   // done ("") on success
                  const juce::String& base64State = {}, int side = wsroute::stereo, float pan = 0.0f, bool bypassed = false);
    void removeSlot (int chain, int index);
    void moveSlot (int chain, int from, int to);
    bool moveSlotTo (int fromChain, int from, int toChain, int toIndex);   // to another lane or the bus; -1 = at the end
    void copySlotTo (int fromChain, int from, int toChain, std::function<void (juce::String)> done);   // a second instance, same settings
    void setSlotBypass (int chain, int index, bool bypassed);
    int  getNumSlots (int chain) const;
    Slot* getSlot (int chain, int index) const;             // message thread only
    juce::AudioProcessor* getSlotProcessor (int chain, int index) const;
    void setSlotSide (int chain, int index, int side);
    void setSlotPan (int chain, int index, float pan);      // -1 .. +1
    void setSlotInvert (int chain, int index, bool inverted);
    void setSlotAlign (int chain, int index, float ms);     // 0 .. 20 ms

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
    std::atomic<float> inPeak1 { 0.0f }, inPeak2 { 0.0f };   // each input by itself, before the input choice and the gate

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
    bool runChains (juce::AudioBuffer<float>&);   // false when the chains were skipped this block (being edited, or not prepared)
    void processSlot (Slot&, juce::AudioBuffer<float>&);
    void processSlotRouting (Slot&, juce::AudioBuffer<float>&);
    void runRack (juce::AudioBuffer<float>&);          // input select, gate, Bookends around the chains, and the dry / wet blend
    void runEffect (Slot&, juce::AudioBuffer<float>&);
    bool isWire();                                // nothing loaded and every control at rest: the output is the input
    bool wasWire = false;                         // audio thread: the delay lines were not fed, so clear them before using them

    // plugin scan / load bookkeeping
    juce::File pluginDataFolder() const;
    juce::File pluginListFile() const { return pluginDataFolder().getChildFile ("plugin-list.xml"); }
    juce::File blacklistFile() const { return pluginDataFolder().getChildFile ("scan-blacklist.txt"); }
    juce::File loadingMarker() const { return pluginDataFolder().getChildFile ("loading.txt"); }
    void addToBlacklist (const juce::String& path);
    void dropPlugin (const juce::PluginDescription&);
    void savePluginList();

    // Two locks, so reading never holds up the sound. The audio thread only tries 'lock', and passes a block through
    // without its effects when it is taken; so 'lock' is held only for the moment a chain changes. Everything else that
    // looks at the chains (a host reading the settings many times a second, the editor) takes 'editLock'. To change a
    // chain take both, editLock first.
    mutable juce::CriticalSection editLock, lock;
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
    std::array<Lane, wslane::kNumLanes> lanes;
    juce::AudioBuffer<float> laneBuffers;         // two channels per lane
    std::unique_ptr<wslane::LaneMemory[]> laneMemory { new wslane::LaneMemory[wslane::kNumLanes] };
    wslane::AlignDelay busAlignL, busAlignR;      // keeps the latency the same when bus effects are bypassed or the bus is off
    void runChain (int chain, juce::AudioBuffer<float>&, juce::AudioPlayHead*);
    int chainLatency (int chain, bool activeOnly) const;   // call with either lock held
    juce::SmoothedValue<float> masterSm;
    juce::SmoothedValue<float> muteSm;            // 1 = sounding, 0 = the output is muted; a short fade, so it never clicks

    // output Mix: the dry signal (after input select and the gate), delayed by the plugin's reported latency so it lines up
    // with the effected signal, then blended with it before the master level
    juce::SmoothedValue<float> mixSm;
    juce::AudioBuffer<float> dryRing;             // two channels, a power of two long
    juce::AudioBuffer<float> dryBlock;            // the delayed dry signal for the current sub-block
    int dryWrite = 0; float dryLate = 0.0f;       // dryLate: 1 while Bookends plays, for its one sample of delay
    void delayDry (float* const* in, int n, int delaySamples, bool bookended);   // writes 'in' to the ring, the delayed dry into dryBlock
    wsgate::InputGate gate;
    juce::MidiBuffer emptyMidi;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WorkshopProcessor)
};
