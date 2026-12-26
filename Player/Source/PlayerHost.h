#pragma once

#include <juce_core/juce_core.h>
#include <functional>

// What the panel may ask the program around it. Empty in the tests, where there is no program.
struct PlayerHost
{
    struct Status
    {
        juce::String device;                 // "SSL 2+ MKII", or empty: nothing is running
        juce::String waitingFor;             // the chosen interface, while it is unplugged
        juce::String news;                   // something was just plugged in
        double rate = 0, delayMs = 0, load = 0;
        int block = 0;
    };
    std::function<Status()> status;

    static PlayerHost& get() { static PlayerHost h; return h; }
};
