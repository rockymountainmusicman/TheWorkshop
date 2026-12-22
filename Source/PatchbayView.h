#pragma once

#include "PluginProcessor.h"

// Drag-and-drop of a chain's slot (from the chain list): "wsslot:<chain>:<index>"
namespace wsdrag
{
    inline juce::var make (int chain, int index) { return "wsslot:" + juce::String (chain) + ":" + juce::String (index); }
    inline bool parse (const juce::var& v, int& chain, int& index)
    {
        const auto s = v.toString();
        if (! s.startsWith ("wsslot:")) return false;
        const auto parts = juce::StringArray::fromTokens (s.fromFirstOccurrenceOf ("wsslot:", false, false), ":", "");
        if (parts.size() != 2) return false;
        chain = parts[0].getIntValue(); index = parts[1].getIntValue();
        return true;
    }
    inline bool copyModifier() { return juce::ModifierKeys::currentModifiers.isCtrlDown() || juce::ModifierKeys::currentModifiers.isAltDown(); }
}

// TheVirtualPatchbay: the whole signal path as a patchbay. The input on the left, the four lanes with their cables (from the
// input or from another lane), the mix, the stereo bus and the output. Each lane has its source, input side, out, level, pan,
// mute, solo and polarity right on its box, and effects can be dropped onto a lane from the chain list.
class WorkshopPatchbayView : public juce::Component,
                     private juce::Timer
{
public:
    explicit WorkshopPatchbayView (WorkshopProcessor&);
    ~WorkshopPatchbayView() override;

    void refresh();                                       // after the routing or the chains changed
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;    // click a cable to disconnect it
    void mouseMove (const juce::MouseEvent&) override;

    static juce::String cablesText (unsigned from);       // "the input", "lane A + lane B", "nothing (disconnected)"

    std::function<void (int chain)> onEditChain;          // show that chain's effects in the list
    std::function<void (int fromChain, int from, int toChain, bool copy)> onSlotDropped;

private:
    class LaneBox : public juce::Component, public juce::DragAndDropTarget
    {
    public:
        LaneBox (WorkshopPatchbayView&, int lane);
        void paint (juce::Graphics&) override;
        void resized() override;
        void sync();
        void tick();                             // meters

        bool isInterestedInDragSource (const SourceDetails& d) override { int c, i; return wsdrag::parse (d.description, c, i); }
        void itemDragEnter (const SourceDetails&) override { hover = true; repaint(); }
        void itemDragExit (const SourceDetails&) override { hover = false; repaint(); }
        void itemDropped (const SourceDetails&) override;

        juce::Point<float> inJack() const;       // where cables come in (left edge)
        juce::Point<float> mixJack() const;      // to the mix (right edge, upper)
        juce::Point<float> thruJack() const;     // to other lanes (right edge, lower)

    private:
        WorkshopPatchbayView& owner;
        const int lane;
        bool hover = false;
        void showPatchMenu();
        juce::TextButton patchBtn;               // the lane's cables in, its sends out, and the mix
        juce::ComboBox inputBox, outBox;
        juce::TextButton post { "POST" };
        juce::Slider level, pan, align;
        juce::Label levelL, panL, alignL;
        float meterDb = -60.0f, corr = 0.0f;
        bool corrValid = false;
        juce::Rectangle<int> meterArea, phaseArea;
        juce::TextButton mute { "M" }, solo { "S" }, invert { juce::CharPointer_UTF8 ("\xc3\x98") }, edit { "Edit" };
        friend class WorkshopPatchbayView;
    };

    void timerCallback() override;
    void showConfigMenu();
    juce::Rectangle<float> inputNode() const, mixNode() const, busNode() const, outNode() const;
    void connect (int lane, int src, bool on);           // src -1 = the input, 0..3 = a lane
    void setToMix (int lane, bool on);

    struct CableHit { juce::Path path; int lane; int src; };   // src -1 = the input, 0..3 = a lane, -3 = the lane to the mix
    std::vector<CableHit> cables;
    int hitCable (juce::Point<float>) const;
    int hoverCable = -1;

    WorkshopProcessor& processor;
    std::array<std::unique_ptr<LaneBox>, wslane::kNumLanes> boxes;
    juce::TextButton configBtn { "Configurations" }, busEdit { "Edit bus" };
    juce::ToggleButton busOn { "Bus on" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> busAtt;
    juce::Label hint;
    wslane::Plan plan;
    int ticks = 0;
    juce::Rectangle<int> diagram;
    std::unique_ptr<juce::FileChooser> chooser;
};
