// NAM Player's sound path and its watch over the interface, with pretend interfaces.
//   PlayerTest FILE.nam                 the checks (the file must be an A2 capture with two sizes)
//   PlayerTest --panel FILE.nam PNG     a picture of the panel (needs a screen, or xvfb-run)
#include "../Source/PluginEntry.cpp"
#include "../Source/DeviceWatch.h"
#include <cstdio>
#include <random>

namespace
{
int fails = 0;
void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }

struct FakeDevice final : juce::AudioIODevice
{
    FakeDevice (const juce::String& out, const juce::String& in, const juce::String& type) : AudioIODevice (out.isNotEmpty() ? out : in, type) {}
    juce::StringArray getOutputChannelNames() override { return { "1", "2" }; }
    juce::StringArray getInputChannelNames() override  { return { "1", "2" }; }
    juce::Array<double> getAvailableSampleRates() override { return { 44100.0, 48000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 64, 128, 256 }; }
    int getDefaultBufferSize() override { return 256; }
    juce::String open (const juce::BigInteger& i, const juce::BigInteger& o, double r, int b) override { ins = i; outs = o; rate = r; block = b; opened = true; return {}; }
    void close() override { stop(); opened = false; }
    bool isOpen() override { return opened; }
    void start (juce::AudioIODeviceCallback* c) override { cb = c; if (cb != nullptr) cb->audioDeviceAboutToStart (this); }
    void stop() override { if (auto* c = std::exchange (cb, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override { return cb != nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return block; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return outs; }
    juce::BigInteger getActiveInputChannels() const override { return ins; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
    juce::BigInteger ins, outs; double rate = 48000; int block = 256; bool opened = false; juce::AudioIODeviceCallback* cb = nullptr;
};

struct FakeType final : juce::AudioIODeviceType
{
    explicit FakeType (const juce::String& n) : AudioIODeviceType (n) {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool in) const override { return in ? inputs : outputs; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool in) const override { return getDeviceNames (in).indexOf (d->getName()); }
    bool hasSeparateInputsAndOutputs() const override { return true; }
    juce::AudioIODevice* createDevice (const juce::String& o, const juce::String& i) override { ++made; return broken ? nullptr : new FakeDevice (o, i, getTypeName()); }
    void plug (const juce::String& name)   { inputs.add ("Line (" + name + ")"); outputs.add ("Speakers (" + name + ")"); callDeviceChangeListeners(); }
    void unplug (const juce::String& name) { inputs.removeString ("Line (" + name + ")"); outputs.removeString ("Speakers (" + name + ")"); callDeviceChangeListeners(); }
    juce::StringArray inputs, outputs; int made = 0; bool broken = false;
};

struct FakeManager final : juce::AudioDeviceManager
{
    void createAudioDeviceTypes (juce::OwnedArray<juce::AudioIODeviceType>& l) override
    {
        l.add (windows = new FakeType ("Windows Audio")); l.add (asio = new FakeType ("ASIO"));
        windows->inputs = { "Microphone (Laptop)" }; windows->outputs = { "Speakers (Laptop)" };
        asio->inputs = asio->outputs = { "SSL ASIO" };
    }
    FakeType *windows = nullptr, *asio = nullptr;
};

void watchTests()
{
    juce::uint32 played = 0;
    bool running = true;
    auto pump = [&] (DeviceWatch& w, int ticks = 8) { for (int i = 0; i < ticks; ++i) { if (running) ++played; juce::MessageManager::getInstance()->runDispatchLoopUntil (5); w.tick(); } };
    auto out = [] (juce::AudioDeviceManager& m) { return m.getAudioDeviceSetup().outputDeviceName; };
    {
        FakeManager m; m.initialise (2, 2, nullptr, true);
        DeviceWatch w (m, [&] { return played; });
        pump (w);
        check (out (m) == "Speakers (Laptop)" && ! w.isAway(), "nothing plugged in: the laptop's own sound runs");
        m.windows->plug ("SSL 2+ MKII"); pump (w);
        check (out (m) == "Speakers (SSL 2+ MKII)" && m.getAudioDeviceSetup().inputDeviceName == "Line (SSL 2+ MKII)", "an interface plugged in later is picked up");
        check (m.getAudioDeviceSetup().sampleRate == 48000.0, "at 48 kHz");
        check (w.chosenName() == "SSL 2+ MKII", "and shown by its own name");
        m.windows->unplug ("SSL 2+ MKII"); pump (w);
        check (w.isAway(), "unplugged: the player waits, silent");
        m.windows->plug ("Headset"); pump (w);
        check (w.isAway() && out (m) != "Speakers (Headset)", "something else plugged in doesn't take its place");
        m.windows->broken = true; m.windows->plug ("SSL 2+ MKII"); pump (w, 3);
        check (w.isAway(), "back, but its driver isn't ready yet");
        m.windows->broken = false; pump (w, 12);
        check (! w.isAway() && out (m) == "Speakers (SSL 2+ MKII)", "it is tried again and plays");
        m.windows->plug ("Other box"); pump (w);
        check (out (m) == "Speakers (SSL 2+ MKII)" && w.news().contains ("Other box"), "another interface is mentioned, not switched to");
    }
    {
        juce::XmlElement saved ("DEVICESETUP");
        saved.setAttribute ("deviceType", "Windows Audio"); saved.setAttribute ("audioInputDeviceName", "Line (SSL 2+ MKII)"); saved.setAttribute ("audioOutputDeviceName", "Speakers (SSL 2+ MKII)");
        saved.setAttribute ("audioDeviceBufferSize", 64); saved.setAttribute ("audioDeviceRate", 48000.0);
        FakeManager m; m.initialise (2, 2, &saved, true);
        DeviceWatch w (m, [&] { return played; });
        pump (w);
        check (w.isAway(), "opened before the interface is plugged in: waits for it");
        m.windows->plug ("SSL 2+ MKII"); pump (w);
        check (! w.isAway() && m.getAudioDeviceSetup().bufferSize == 64, "plugged in: it plays, with the saved buffer size");
    }
    {
        FakeManager m; m.initialise (2, 2, nullptr, true);
        m.windows->inputs.add ("Line (SSL 2+ MKII)"); m.windows->outputs.add ("Speakers (SSL 2+ MKII)");
        juce::AudioDeviceManager::AudioDeviceSetup s; s.inputDeviceName = s.outputDeviceName = "SSL ASIO";
        m.setCurrentAudioDeviceType ("ASIO", true); m.setAudioDeviceSetup (s, true);
        DeviceWatch w (m, [&] { return played; });
        pump (w);
        check (! w.isAway() && m.getCurrentAudioDevice()->getTypeName() == "ASIO", "an ASIO interface runs");
        running = false; m.windows->unplug ("SSL 2+ MKII"); pump (w);
        check (w.isAway() && m.getCurrentAudioDevice() == nullptr, "its driver goes quiet: closed, and waiting");
        const int made = m.asio->made; pump (w, 20);
        check (m.asio->made == made, "and left alone while it is gone");
        running = true; m.windows->plug ("SSL 2+ MKII"); pump (w);
        check (! w.isAway() && m.getCurrentAudioDevice() != nullptr && m.getCurrentAudioDevice()->getTypeName() == "ASIO", "plugged in again: ASIO plays");
    }
}

juce::AudioBuffer<float> noise (int n)
{
    juce::AudioBuffer<float> b (2, n); std::mt19937 g (5); std::uniform_real_distribution<float> d (-0.2f, 0.2f);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, d (g));
    return b;
}
juce::AudioBuffer<float> play (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in, int block = 128)
{
    juce::AudioBuffer<float> out (in); juce::MidiBuffer midi;
    for (int at = 0; at < in.getNumSamples(); at += block)
    {
        juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, at, juce::jmin (block, in.getNumSamples() - at));
        p.processBlock (part, midi);
    }
    return out;
}
float apart (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 24000)      // relative difference on the left
{
    double d = 0, e = 0;
    for (int i = from; i < a.getNumSamples(); ++i) { const double x = a.getSample (0, i), y = b.getSample (0, i); d += (x - y) * (x - y); e += y * y; }
    return (float) std::sqrt (d / juce::jmax (1.0e-20, e));
}
juce::AudioBuffer<float> core (const juce::File& f, juce::AudioBuffer<float> in, int side, bool small)  // straight through the NAM core
{
    auto m = small ? lightnam::openSmall (f) : lightnam::openCapture (f);
    m->Reset (48000.0, 128);
    juce::AudioBuffer<float> out (2, in.getNumSamples());
    for (int at = 0; at < in.getNumSamples(); at += 128)
    {
        const int n = juce::jmin (128, in.getNumSamples() - at);
        float* i[1] = { in.getWritePointer (side, at) }; float* o[1] = { out.getWritePointer (0, at) };
        m->process (i, o, n);
    }
    return out;
}

void soundTests (const juce::File& f)
{
    const auto in = noise (96000);
    PlayerProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 128); p.prepareToPlay (48000.0, 128);
    juce::String error;
    check (p.loadModel (f, error) && p.hasSmall(), "the A2 file loads with both sizes " + error);
    check (play (p, in).getMagnitude (0, 96000) == 0.0f, "the first start is muted");
    check (p.inPeak.load() > 0.1f, "with the meters running");
    p.muted = false; play (p, in);
    check (apart (play (p, in), core (f, in, 0, false)) < 1.0e-3f, "input 1, the full size: the same as the NAM core");
    p.guitarIn = PlayerProcessor::socket2;
    const auto full = play (p, in);
    check (apart (full, core (f, in, 1, false)) < 1.0e-3f, "input 2 plays input 2");
    p.setPlayingSmall (true); play (p, in);
    const auto small = play (p, in);
    check (apart (small, core (f, in, 1, true)) < 1.0e-3f, "the small size: the same as the NAM core");
    check (apart (small, full) > 1.0e-3f, "which is not the full one (" + juce::String (apart (small, full) * 100.0f, 2) + "% apart)");
    p.bypassed = true; play (p, in);
    juce::AudioBuffer<float> second (2, 96000); second.copyFrom (0, 0, in, 1, 0, 96000);
    check (apart (play (p, in), second) < 1.0e-6f, "Bypass is the guitar itself");
    p.bypassed = false;
    p.away = true; play (p, in);
    check (play (p, in).getMagnitude (0, 96000) == 0.0f, "silent while the interface is away");
    p.away = false;

    juce::MemoryBlock state; p.getStateInformation (state);
    PlayerProcessor q; q.setPlayConfigDetails (2, 2, 48000.0, 128); q.prepareToPlay (48000.0, 128);
    q.setStateInformation (state.getData(), (int) state.getSize());
    check (q.guitarIn == 1 && ! q.muted && q.isPlayingSmall() && q.getAssetFile() == f, "everything is as it was the next time");

    const auto folder = juce::File::createTempFile ("nams"); folder.createDirectory();
    for (auto* n : { "Amp 10.nam", "Amp 2.nam", "Amp 1.nam" }) f.copyFileTo (folder.getChildFile (n));
    q.loadModel (folder.getChildFile ("Amp 2.nam"), error);
    {
        PlayerStrip s (q); s.step (1);
        check (q.getModelName() == "Amp 10", "Next goes on in the folder");
        s.step (1); check (q.getModelName() == "Amp 1", "and round to the first");
        folder.getChildFile ("Amp 0.nam").replaceWithText ("not a capture");
        s.step (-1); check (q.getModelName() == "Amp 1", "a broken file leaves the last capture playing");
    }
    folder.deleteRecursively();

    for (bool littleOne : { false, true })
    {
        q.muted = false; q.setPlayingSmall (littleOne); play (q, in);
        const auto t0 = juce::Time::getMillisecondCounterHiRes(); play (q, in);
        std::printf ("      %s size: %.1f%% of one core here\n", littleOne ? "small" : "full ", (juce::Time::getMillisecondCounterHiRes() - t0) / 20.0);
    }
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray a (argv + 1, argc - 1);
    if (a[0] == "--panel")
    {
        PlayerProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 128); p.prepareToPlay (48000.0, 128); juce::String e;
        p.loadModel (juce::File::getCurrentWorkingDirectory().getChildFile (a[1]), e); p.muted = false;
        PlayerHost::get().status = [] { PlayerHost::Status s; s.device = "SSL 2+ MKII"; s.rate = 48000; s.block = 128; s.delayMs = 8.4; s.load = 0.07; return s; };
        PlayerEditor ed (p); play (p, noise (48000)); ed.addToDesktop (0); ed.setVisible (true);
        for (int i = 0; i < 20; ++i) { play (p, noise (2400)); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
        const auto im = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.5f);
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (a[2])); out.deleteFile();
        juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (im, s);
        return 0;
    }
    watchTests();
    soundTests (juce::File::getCurrentWorkingDirectory().getChildFile (a[0]));
    std::printf ("%d failed\n", fails);
    return fails;
}
