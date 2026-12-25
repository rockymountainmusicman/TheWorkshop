#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "WorkshopLook.h"

// Searchable list of the scanned VST3 plugins, shown in a dialog.
class WsSearchBox : public juce::TextEditor
{
public:
    std::function<void (int)> onArrow;
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::downKey) { if (onArrow) onArrow (1);  return true; }
        if (k == juce::KeyPress::upKey)   { if (onArrow) onArrow (-1); return true; }
        return juce::TextEditor::keyPressed (k);
    }
};

class WsVst3Picker : public juce::Component, private juce::ListBoxModel
{
public:
    WsVst3Picker (std::vector<juce::PluginDescription> all, std::function<void (const juce::PluginDescription&)> pick)
        : plugins (std::move (all)), onPick (std::move (pick))
    {
        setLookAndFeel (&*look);
        std::sort (plugins.begin(), plugins.end(), [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
                   { return a.name.compareIgnoreCase (b.name) < 0; });

        search.setTextToShowWhenEmpty ("Type to search by name or maker...", wslook::colour::ink.withAlpha (0.55f));
        search.setFont (wslook::labelFont (18.0f));
        search.onTextChange = [this] { refilter(); };
        search.onReturnKey  = [this] { choose (list.getSelectedRow() >= 0 ? list.getSelectedRow() : 0); };
        search.onEscapeKey  = [this] { close(); };
        search.onArrow = [this] (int d)
        {
            const int n = (int) shown.size();
            if (n > 0) list.selectRow (juce::jlimit (0, n - 1, list.getSelectedRow() + d));
        };
        addAndMakeVisible (search);

        list.setModel (this);
        list.setRowHeight (26);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);

        count.setFont (wslook::labelFont (16.0f));
        addAndMakeVisible (count);
        addBtn.onClick = [this] { choose (list.getSelectedRow()); };
        cancelBtn.onClick = [this] { close(); };
        addAndMakeVisible (addBtn);
        addAndMakeVisible (cancelBtn);

        setSize (520, 580);
        refilter();
        juce::Component::SafePointer<juce::Component> sp (&search);
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->grabKeyboardFocus(); });
    }

    ~WsVst3Picker() override { setLookAndFeel (nullptr); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        search.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        auto bottom = r.removeFromBottom (30);
        r.removeFromBottom (8);
        list.setBounds (r);
        cancelBtn.setBounds (bottom.removeFromRight (80));
        bottom.removeFromRight (6);
        addBtn.setBounds (bottom.removeFromRight (80));
        count.setBounds (bottom);
    }

private:
    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto& d = plugins[(size_t) shown[(size_t) row]];
        if (selected) { g.setColour (wslook::colour::light); g.fillRect (0, 0, w, h); }
        g.setColour (wslook::colour::ink);
        g.setFont (wslook::labelFont (18.0f));
        g.drawText (d.name, 8, 0, w / 2 + 40, h, juce::Justification::centredLeft, true);
        g.setColour (wslook::colour::ink.withAlpha (0.7f));
        g.drawText (d.manufacturerName, w / 2 + 50, 0, w / 2 - 58, h, juce::Justification::centredRight, true);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { choose (row); }
    void returnKeyPressed (int row) override { choose (row); }

    void refilter()
    {
        const auto words = juce::StringArray::fromTokens (search.getText().trim(), " ", "");
        shown.clear();
        for (size_t i = 0; i < plugins.size(); ++i)
        {
            const auto hay = plugins[i].name + " " + plugins[i].manufacturerName;
            bool ok = true;
            for (auto& w : words) if (! hay.containsIgnoreCase (w)) { ok = false; break; }
            if (ok) shown.push_back ((int) i);
        }
        list.updateContent();
        list.repaint();
        if (! shown.empty()) list.selectRow (0);
        count.setText (juce::String ((int) shown.size()) + " of " + juce::String ((int) plugins.size()) + " plugins",
                       juce::dontSendNotification);
    }

    void choose (int row)
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto d = plugins[(size_t) shown[(size_t) row]];
        close();
        onPick (d);
    }

    void close()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0);
    }

    wslook::SharedLook look;
    std::vector<juce::PluginDescription> plugins;
    std::vector<int> shown;
    std::function<void (const juce::PluginDescription&)> onPick;
    WsSearchBox search;
    juce::ListBox list;
    juce::Label count;
    juce::TextButton addBtn { "Add" }, cancelBtn { "Cancel" };
};
