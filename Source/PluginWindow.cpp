#include "PluginWindow.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

PluginWindow::PluginWindow (juce::AudioProcessor& proc, const juce::String& title, juce::Component& workshop, std::function<void()> onClose)
    : juce::DocumentWindow (title, juce::Colour (0xff1c1f26), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      workshopComp (&workshop), closeCallback (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    juce::AudioProcessorEditor* ed = proc.hasEditor() ? proc.createEditorIfNeeded() : nullptr;
    if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (proc);
    setContentOwned (ed, true);
    setResizable (ed->isResizable(), false);
    centreWithSize (getWidth(), getHeight());
    followOwner();
    setVisible (true);
    bringForward();
}

// JUCE replaces the native window when its style changes, so the new one has to be tied to its owner again.
void PluginWindow::parentHierarchyChanged()
{
    juce::DocumentWindow::parentHierarchyChanged();
    followOwner();
}

void PluginWindow::bringForward()
{
    toFront (true);

    // Once more after the click that asked for it is finished, in case the clicked window came forward last.
    juce::Component::SafePointer<PluginWindow> safe (this);
    juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->toFront (true); });
}

void PluginWindow::followOwner()
{
   #if JUCE_WINDOWS
    if (workshopComp == nullptr) return;
    auto* mine = static_cast<HWND> (getWindowHandle());
    auto* theirs = static_cast<HWND> (workshopComp->getWindowHandle());
    if (mine == nullptr || theirs == nullptr || ! IsWindow (mine)) return;

    auto* owner = GetAncestor (theirs, GA_ROOT);      // in a DAW The Workshop is a child of the host's window
    if (owner == nullptr || owner == mine || GetWindow (mine, GW_OWNER) == owner) return;

    // An owner, not a parent: Windows keeps this window above its owner, and it still moves freely.
    SetWindowLongPtr (mine, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR> (owner));

    // Some DAWs keep their plugin windows always on top. This one has to do the same then, or it would be behind.
    const bool onTop = (GetWindowLongPtr (owner, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    SetWindowPos (mine, onTop ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
   #endif
}

bool PluginWindow::nativeWindowLost() const
{
   #if JUCE_WINDOWS
    auto* mine = static_cast<HWND> (getWindowHandle());
    return mine != nullptr && ! IsWindow (mine);
   #else
    return false;
   #endif
}
