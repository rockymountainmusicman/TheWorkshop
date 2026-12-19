#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Standalone app only: give the program window a maximise ("full page") button between minimise and close.
// Returns true once the window has been found and changed (call it again later if it returns false).
bool enableMaximiseButton (juce::Component& anyChildOfTheWindow);

// Switches the standalone window between normal size and maximised. Does nothing inside a plugin host.
void toggleMaximised (juce::Component& anyChildOfTheWindow);
