#pragma once

#include <functional>

// For an effect's editor whose panel can change size while it is open (for example when a section folds away). The Workshop
// fits an effect's window to the space it has, so it has to know when the panel's own size is a different one.
struct ResizingPanel
{
    virtual ~ResizingPanel() = default;
    virtual int panelWidth() const = 0;
    virtual int panelHeight() const = 0;
    std::function<void()> onPanelResized;      // set by whoever shows the panel; without it the editor resizes its own window
};
