#include "WindowTweaks.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX 1
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN 1
 #endif
 #include <windows.h>
#endif

bool enableMaximiseButton (juce::Component& c)
{
    auto* dw = c.findParentComponentOfClass<juce::DocumentWindow>();
    if (dw == nullptr) return false;
    auto* peer = dw->getPeer();
    if (peer == nullptr) return false;

    // JUCE's own standalone window is created with only minimise + close; ask for all three (used when JUCE draws the title bar)
    dw->setTitleBarButtonsRequired (juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton
                                        | juce::DocumentWindow::closeButton, false);
    dw->setResizable (true, false);

   #if JUCE_WINDOWS
    // With the normal Windows title bar the buttons come from the window style, which is fixed when the window is made.
    if (auto hwnd = (HWND) peer->getNativeHandle())
    {
        const auto style = GetWindowLongPtr (hwnd, GWL_STYLE);
        SetWindowLongPtr (hwnd, GWL_STYLE, style | WS_MAXIMIZEBOX | WS_THICKFRAME);
        SetWindowPos (hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
   #endif
    return true;
}

void toggleMaximised (juce::Component& c)
{
    if (auto* dw = c.findParentComponentOfClass<juce::DocumentWindow>())
        dw->setFullScreen (! dw->isFullScreen());
}
