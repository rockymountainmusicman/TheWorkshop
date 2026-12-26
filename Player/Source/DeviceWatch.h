#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <functional>

// Follows the audio interface as it is plugged in and out, so the program never has to be restarted for it.
//   - The interface that was picked in Audio settings stays the chosen one. When it is unplugged JUCE falls back to another
//     device; here that counts as "away" (the player stays silent), and the chosen one is opened again when it returns.
//   - Nothing picked yet: an interface that is plugged in while the program runs is picked.
//   - An ASIO driver is always listed, plugged in or not, and may simply stop calling when its interface goes. It is then closed,
//     and tried again when Windows reports a new device.
class DeviceWatch final : private juce::ChangeListener, private juce::Timer
{
public:
    DeviceWatch (juce::AudioDeviceManager& m, std::function<juce::uint32()> blocksPlayed) : manager (m), blocks (std::move (blocksPlayed))
    {
        known = present();
        manager.addChangeListener (this);
        look();
        startTimer (kTick);
    }
    ~DeviceWatch() override { stopTimer(); manager.removeChangeListener (this); }

    std::function<void()> onChange;
    bool isAway() const               { return away; }
    juce::String chosenName() const   { return plain (chosen().output.isNotEmpty() ? chosen().output : chosen().input); }
    juce::String news() const         { return juce::Time::getMillisecondCounter() - newsAt < 12000 ? newsText : juce::String(); }

    // "Speakers (SSL 2+ MKII)" is "SSL 2+ MKII": Windows puts the interface's name in brackets.
    static juce::String plain (const juce::String& name)
    {
        const int open = name.indexOfChar ('(');
        return open >= 0 && name.endsWithChar (')') ? name.substring (open + 1, name.length() - 1).trim() : name;
    }

    void tick() { timerCallback(); }                             // for the tests
    void deviceListChanged() { changeListenerCallback (nullptr); }

private:
    static constexpr int kTick = 500, kStalledTicks = 4;
    struct Choice { juce::String type, input, output; bool any() const { return input.isNotEmpty() || output.isNotEmpty(); } };

    Choice chosen() const
    {
        const auto xml = manager.createStateXml();
        if (xml == nullptr) return {};
        return { xml->getStringAttribute ("deviceType"), xml->getStringAttribute ("audioInputDeviceName"), xml->getStringAttribute ("audioOutputDeviceName") };
    }
    juce::AudioIODeviceType* typeNamed (const juce::String& name) const
    {
        for (auto* t : manager.getAvailableDeviceTypes()) if (t->getTypeName() == name) return t;
        return nullptr;
    }
    juce::StringArray present() const                            // everything plugged in, by type and name. ASIO can't tell.
    {
        juce::StringArray all;
        for (auto* t : manager.getAvailableDeviceTypes())
            if (t->getTypeName() != "ASIO")
                for (bool input : { true, false })
                    for (auto& n : t->getDeviceNames (input)) all.addIfNotAlreadyThere (t->getTypeName() + "|" + (input ? "in|" : "out|") + n);
        return all;
    }
    bool chosenRuns (const Choice& c) const
    {
        auto* d = manager.getCurrentAudioDevice();
        if (d == nullptr || ! d->isOpen() || d->getTypeName() != c.type) return false;
        const auto s = manager.getAudioDeviceSetup();
        return s.inputDeviceName == c.input && s.outputDeviceName == c.output;
    }
    bool chosenListed (const Choice& c) const
    {
        auto* t = typeNamed (c.type);
        return t != nullptr && (c.input.isEmpty() || t->getDeviceNames (true).contains (c.input))
                            && (c.output.isEmpty() || t->getDeviceNames (false).contains (c.output));
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (busy) return;
        const auto now = present();
        juce::StringArray arrived;
        for (auto& n : now) if (! known.contains (n)) arrived.add (n);
        known = now;

        const auto c = chosen();
        if (! arrived.isEmpty())
        {
            if (c.any() && ! chosenRuns (c)) tries = 4;          // the driver may need a moment, so more than one try
            else if (! c.any()) pick (arrived);
            else tell (arrived);
        }
        look();
    }

    void timerCallback() override
    {
        auto* d = manager.getCurrentAudioDevice();
        const auto played = blocks();
        if (d != nullptr && d->isPlaying() && played == lastPlayed)
        {
            if (++still == kStalledTicks && d->getTypeName() == "ASIO")
            {
                const juce::ScopedValueSetter<bool> scope (busy, true);
                manager.closeAudioDevice();                      // its interface is gone
            }
        }
        else still = 0;
        lastPlayed = played;

        if (tries > 0 && --pause <= 0)
        {
            pause = 3; --tries;
            const auto c = chosen();
            if (! c.any() || chosenRuns (c)) tries = 0;
            else if (chosenListed (c)) open();
        }
        look();
    }

    void open()                                                  // the chosen one, with the settings it had
    {
        const auto xml = manager.createStateXml();
        if (xml == nullptr) return;
        const juce::ScopedValueSetter<bool> scope (busy, true);
        manager.initialise (2, 2, xml.get(), true);
        still = 0;
    }

    void pick (const juce::StringArray& arrived)                 // an interface with an input and an output of the same name
    {
        const auto type = manager.getCurrentAudioDeviceType();
        for (auto& i : arrived)
            for (auto& o : arrived)
                if (i.startsWith (type + "|in|") && o.startsWith (type + "|out|") && plain (after (i)) == plain (after (o)))
                {
                    const juce::ScopedValueSetter<bool> scope (busy, true);
                    juce::AudioDeviceManager::AudioDeviceSetup s;
                    s.inputDeviceName = after (i); s.outputDeviceName = after (o); s.sampleRate = 48000.0;
                    if (manager.setAudioDeviceSetup (s, true).isNotEmpty()) manager.initialiseWithDefaultDevices (2, 2);
                    return;
                }
        tell (arrived);
    }

    void tell (const juce::StringArray& arrived)
    {
        for (auto& n : arrived)
            if (n.contains ("|in|"))
            {
                newsText = plain (after (n)) + " was plugged in. To use it, pick it in Audio settings.";
                newsAt = juce::Time::getMillisecondCounter();
                return;
            }
    }
    static juce::String after (const juce::String& n) { return n.fromFirstOccurrenceOf ("|", false, false).fromFirstOccurrenceOf ("|", false, false); }

    void look()
    {
        const auto c = chosen();
        const bool a = c.any() && ! chosenRuns (c);
        if (a != away || first) { away = a; first = false; if (onChange) onChange(); }
    }

    juce::AudioDeviceManager& manager;
    std::function<juce::uint32()> blocks;
    juce::StringArray known;
    juce::String newsText;
    juce::uint32 newsAt = juce::Time::getMillisecondCounter() - 60000, lastPlayed = 0;
    int tries = 0, pause = 0, still = 0;
    bool away = false, busy = false, first = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeviceWatch)
};
