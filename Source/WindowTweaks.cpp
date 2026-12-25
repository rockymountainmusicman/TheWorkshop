#include "WindowTweaks.h"

void toggleMaximised (juce::Component& c)
{
    if (auto* dw = c.findParentComponentOfClass<juce::DocumentWindow>())
        dw->maximiseButtonPressed();
}
