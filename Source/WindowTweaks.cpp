#include "WindowTweaks.h"

bool enableMaximiseButton (juce::Component& c)
{
    auto* dw = c.findParentComponentOfClass<juce::DocumentWindow>();
    if (dw == nullptr || ! dw->isOnDesktop()) return false;

    // JUCE's own standalone window is created with only minimise + close. Asking for all three makes JUCE re-create the
    // native window with a maximise button between minimise and close. (Nothing may hold on to the old native window
    // across this call: it is destroyed and replaced.)
    dw->setTitleBarButtonsRequired (juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton
                                        | juce::DocumentWindow::closeButton, false);
    return true;
}

void toggleMaximised (juce::Component& c)
{
    if (auto* dw = c.findParentComponentOfClass<juce::DocumentWindow>())
        dw->setFullScreen (! dw->isFullScreen());
}
