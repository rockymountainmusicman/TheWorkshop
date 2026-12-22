#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Window that shows a hosted plugin's own editor. It belongs to the window The Workshop is in (its own window in the
// standalone app, the host's window in a DAW): on Windows it always stays above that one, but not above other programs.
class PluginWindow : public juce::DocumentWindow
{
public:
    // workshop: any component inside The Workshop's window
    PluginWindow (juce::AudioProcessor& proc, const juce::String& title, juce::Component& workshop, std::function<void()> onClose);

    void closeButtonPressed() override { if (closeCallback) closeCallback(); }
    void parentHierarchyChanged() override;

    void bringForward();              // to the front, un-minimised, with the keyboard focus
    void followOwner();               // call now and then: a DAW may move The Workshop into another window
    bool nativeWindowLost() const;    // true if Windows destroyed this window together with the one it belonged to

private:
    juce::Component::SafePointer<juce::Component> workshopComp;
    std::function<void()> closeCallback;
};
