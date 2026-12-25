#pragma once

#include "PluginProcessor.h"
#include "PluginWindow.h"
#include "Vst3Picker.h"
#include "PatchbayView.h"
#include "WorkshopLook.h"
#include <map>

// Horizontal peak meter on ivory paper, -60 .. +6 dB.
class PeakMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    PeakMeter() { setOpaque (true); }
    void tick (float peak)
    {
        const float db = juce::Decibels::gainToDecibels (peak, -60.0f), was = level;
        level = db > level ? db : juce::jmax (db, level - 2.5f);
        if (level != was) repaint();
    }
    juce::Rectangle<float> scale() const { return getLocalBounds().toFloat().reduced (1.5f).withTrimmedLeft (tag.isEmpty() ? 0.0f : 11.0f); }
    static float at (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f); }
    void paint (juce::Graphics& g) override
    {
        using namespace wslook;
        g.fillAll (colour::ink);
        const auto b = scale();
        g.setColour (colour::ivory);
        g.fillRect (b);
        auto toX = [&] (float db) { return b.getX() + b.getWidth() * at (db); };
        auto fill = [&] (float from, float to)
        {
            const float x0 = toX (from), x1 = juce::jmin (toX (level), toX (to));
            if (x1 > x0) { g.setColour (levelColour (to - 0.5f)); g.fillRect (x0, b.getY(), x1 - x0, b.getHeight()); }
        };
        fill (-60.0f, -12.0f);
        fill (-12.0f,  -3.0f);
        fill ( -3.0f,   6.0f);
        g.setColour (colour::ink.withAlpha (0.55f));
        for (float db = -54.0f; db < 0.0f; db += 6.0f) g.fillRect (toX (db), b.getBottom() - b.getHeight() * 0.45f, 1.0f, b.getHeight() * 0.45f);
        g.setColour (colour::hot);
        g.fillRect (toX (0.0f) - 0.75f, b.getY(), 1.5f, b.getHeight());
        if (tag.isEmpty()) return;
        g.setColour (colour::paper);
        g.setFont (labelFont (11.0f));
        g.drawText (tag, getLocalBounds().withWidth (12), juce::Justification::centred, false);
    }
    juce::String tag;            // a short name written on it

private:
    float level = -60.0f;
};

// Small jewel lamp, yellow when on.
class GateLed : public juce::Component
{
public:
    void set (bool o) { if (o != on) { on = o; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        wslook::lamp (g, b.getCentre(), b.getWidth() * 0.5f - 5.0f, on, wslook::colour::light);
    }
private:
    bool on = false;
};

// Shown in place of an embedded effect window when the selected slot is a hosted VST3 plugin.
class Vst3Card : public juce::Component
{
public:
    Vst3Card (const juce::String& name, const juce::String& maker, const juce::String& info, std::function<void()> openWindow);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    juce::String name, maker, info;
    juce::TextButton openBtn { "Open plugin window" };
};

// One line of the chain list: effect name, on/off, move up/down, remove.
// Rows can be dragged: within the list to reorder, onto a lane tab or a patchbay lane to move (hold Ctrl to copy).
class SlotRow : public juce::Component
{
public:
    SlotRow (int number, const juce::String& name, bool selected, bool bypassed, bool isPlugin = false);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
        if (onSelect) onSelect();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 8) return;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! c->isDragAndDropActive()) c->startDragging (wsdrag::make (dragChain, dragIndex), this);
    }
    void setDragInfo (int chain, int index) { dragChain = chain; dragIndex = index; }
    std::function<void()> onMenu;
    void setSelected (bool s) { if (s != selected) { selected = s; repaint(); } }
    void setTag (const juce::String& t) { if (t != tag) { tag = t; repaint(); } }   // L / R / M, plus the pan when it is not centred

    std::function<void()> onSelect, onRemove, onUp, onDown;
    std::function<void (bool)> onBypass;

private:
    int number, dragChain = 0, dragIndex = 0;
    juce::String name, tag;
    bool selected, plugin = false;
    juce::TextButton power { "On" }, up { "Up" }, down { "Dn" }, remove { "X" };
};

// A chain tab (Lane A..D, Stereo bus) that takes dropped effects.
class LaneTab : public juce::TextButton, public juce::DragAndDropTarget
{
public:
    explicit LaneTab (int c) : chain (c) {}
    const int chain;
    std::function<void (int fromChain, int from, bool copy)> onDrop;
    bool isInterestedInDragSource (const SourceDetails& d) override { int c, i; return wsdrag::parse (d.description, c, i); }
    void itemDragEnter (const SourceDetails&) override { hover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { hover = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        hover = false; repaint();
        int c, i;
        if (wsdrag::parse (d.description, c, i) && onDrop) onDrop (c, i, wsdrag::copyModifier());
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! hover) return;
        g.setColour (wslook::colour::hot);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 4.0f, 3.0f);
    }
private:
    bool hover = false;
};

// The chain list's holder: a drop between rows puts the effect there.
class RowsHolder : public juce::Component, public juce::DragAndDropTarget
{
public:
    int rowPitch = 50;
    std::function<void (int fromChain, int from, int insertAt, bool copy)> onDrop;
    bool isInterestedInDragSource (const SourceDetails& d) override { int c, i; return wsdrag::parse (d.description, c, i); }
    void itemDragMove (const SourceDetails& d) override { insertAt = juce::jmax (0, (d.localPosition.y + rowPitch / 2) / rowPitch); repaint(); }
    void itemDragExit (const SourceDetails&) override { insertAt = -1; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        const int at = juce::jmax (0, (d.localPosition.y + rowPitch / 2) / rowPitch);
        insertAt = -1; repaint();
        int c, i;
        if (wsdrag::parse (d.description, c, i) && onDrop) onDrop (c, i, at, wsdrag::copyModifier());
    }
    void paint (juce::Graphics& g) override              // the shelves that are still empty (each effect draws its own)
    {
        for (int i = getNumChildComponents(); i * rowPitch < getHeight(); ++i)
        {
            const juce::Rectangle<int> r (0, i * rowPitch, getWidth(), rowPitch - 4);
            if (g.clipRegionIntersects (r)) wslook::shelf (g, r.toFloat(), false, i + 1);
        }
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (insertAt < 0) return;
        g.setColour (wslook::colour::hot);
        g.fillRoundedRectangle (0.0f, (float) (insertAt * rowPitch) - 3.0f, (float) getWidth(), 3.0f, 1.5f);
    }
private:
    int insertAt = -1;
};

class WorkshopEditor : public juce::AudioProcessorEditor,
                       public juce::DragAndDropContainer,
                       private juce::ChangeListener,
                       private juce::Timer
{
public:
    explicit WorkshopEditor (WorkshopProcessor&);
    ~WorkshopEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void syncFromProcessor();
    void rebuildRows();
    void selectSlot (int index);
    void closeEmbedded();
    void showEmbedded();
    void layoutEmbedded();
    void showAddMenu();
    void showFolderMenu();
    void showRigsMenu();
    void showPacksMenu();
    void exportPack();
    void importPack();
    void syncSideControls();
    void updateRowTag (int index);
    void pickVst3();
    void startScan();
    void openPluginWindow (juce::AudioProcessor*, const juce::String& title);
    void closePluginWindows();
    void updateStatus();
    int  chain() const { return processor.selectedChain; }
    void selectChain (int);
    void layout();
    void moveOrCopy (int fromChain, int from, int toChain, int insertAt, bool copy);   // insertAt -1 = at the end
    void showRowMenu (int index);
    void setPatchbayShown (bool);
    void updateTabs();
    juce::AffineTransform contentTransform() const;
    void setupStripSlider (juce::Slider&, juce::Label&, const juce::String& title, const juce::String& suffix);

    void drawScene (juce::Graphics&) const;      // everything that never changes: the frame, the plates and their lettering
    void drawFrame (juce::Graphics&, juce::Rectangle<int> around) const;

    WorkshopProcessor& processor;
    wslook::SharedLook look;                     // before everything that uses it
    wslook::Still scene;

    juce::Component content;   // everything is drawn at a fixed base size and scaled to the window
    static constexpr int baseW = 1400, baseH = 910;

    juce::Viewport viewport;
    RowsHolder rowsHolder;
    std::vector<std::unique_ptr<SlotRow>> rows;

    std::array<std::unique_ptr<LaneTab>, WorkshopProcessor::kNumChains> tabs;     // in display order: A, B, C, D, Bus
    juce::TextButton patchBtn { "TheVirtualPatchbay" };
    std::unique_ptr<WorkshopPatchbayView> patchbay;
    bool patchbayShown = false;
    juce::ToggleButton busOn { "Bus on" };
    juce::Label statusLabel;
    std::unique_ptr<BA> busAtt;
    std::map<juce::AudioProcessor*, std::unique_ptr<PluginWindow>> pluginWindows;
    std::unique_ptr<juce::Thread> scanThread;
    juce::TextButton addBtn { "+ Add effect" }, saveBtn { "Save rig" }, loadBtn { "Load rig" },
                     rigsBtn { "Rigs" }, folderBtn { "Folder" }, packsBtn { "Packs" }, fullBtn { "Full page" };

    // side and pan of the selected slot
    juce::Label sideLabel, panLabel, alignLabel;
    juce::ComboBox sideBox;
    juce::Slider panSlider, alignSlider;
    juce::TextButton phaseBtn { juce::CharPointer_UTF8 ("\xc3\x98") };     // polarity of the selected slot
    juce::ComboBox inputBox;
    juce::Label inputLabel;
    juce::ToggleButton gateOn { "Gate" };
    juce::Slider gateThr, gateHold, gateRel;
    juce::Label gateThrL, gateHoldL, gateRelL;
    GateLed gateLed;
    bool maximiseReady = false;
    juce::ToggleButton bypassAll { "Bypass all" };
    juce::TextButton muteBtn { "Mute" };
    juce::Slider master, mix;
    juce::Label masterLabel, mixLabel;
    PeakMeter meterL, meterR, inMeter1, inMeter2;

    juce::Rectangle<int> leftPanel, rightPanel, captionBar, captionArea, effectArea, masterArea, scaleArea;
    std::unique_ptr<juce::AudioProcessorEditor> embedded;
    std::unique_ptr<Vst3Card> card;
    juce::AudioProcessor* embeddedFor = nullptr;
    int embeddedBaseW = 0, embeddedBaseH = 0;

    std::unique_ptr<SA> masterAtt, mixAtt;
    std::unique_ptr<BA> bypassAtt, gateAtt, muteAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inputAtt;
    std::unique_ptr<SA> thrAtt, holdAtt, relAtt;
    juce::Rectangle<int> stripArea;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WorkshopEditor)
};
