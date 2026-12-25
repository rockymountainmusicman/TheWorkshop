#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Does what the standalone window's maximize button does (Source/StandaloneApp.cpp): fill the screen, or go back. Does nothing inside a plugin host.
void toggleMaximised (juce::Component& anyChildOfTheWindow);
