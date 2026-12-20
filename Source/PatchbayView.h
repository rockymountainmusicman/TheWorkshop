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
class PatchbayView : public juce::Component,
                     private juce::Timer
{
public:
    explicit PatchbayView (WorkshopProcessor&);
    ~PatchbayView() override;

    void refresh();                                       // after the routing or the chains changed
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (int chain)> onEditChain;          // show that chain's effects in the list
    std::function<void (int fromChain, int from, int toChain, bool copy)> onSlotDropped;

private:
    class LaneBox : public juce::Component, public juce::DragAndDropTarget
    {
    public:
        LaneBox (PatchbayView&, int lane);
        void paint (juce::Graphics&) override;
        void resized() override;
        void sync();

        bool isInterestedInDragSource (const SourceDetails& d) override { int c, i; return wsdrag::parse (d.description, c, i); }
        void itemDragEnter (const SourceDetails&) override { hover = true; repaint(); }
        void itemDragExit (const SourceDetails&) override { hover = false; repaint(); }
        void itemDropped (const SourceDetails&) override;

        juce::Point<float> inJack() const;       // where cables come in (left edge)
        juce::Point<float> mixJack() const;      // to the mix (right edge, upper)
        juce::Point<float> thruJack() const;     // to other lanes (right edge, lower)

    private:
        PatchbayView& owner;
        const int lane;
        bool hover = false;
        juce::ComboBox sourceBox, inputBox, outBox;
        juce::Slider level, pan;
        juce::Label levelL, panL;
        juce::TextButton mute { "M" }, solo { "S" }, invert { juce::CharPointer_UTF8 ("\xc3\x98") }, edit { "Edit" };
        friend class PatchbayView;
    };

    void timerCallback() override;
    void showConfigMenu();
    juce::Rectangle<float> inputNode() const, mixNode() const, busNode() const, outNode() const;

    WorkshopProcessor& processor;
    std::array<std::unique_ptr<LaneBox>, wslane::kNumLanes> boxes;
    juce::TextButton configBtn { "Configurations" }, busEdit { "Edit bus" };
    juce::ToggleButton busOn { "Bus on" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> busAtt;
    juce::Label hint;
    wslane::Plan plan;
    juce::Rectangle<int> diagram;
    std::unique_ptr<juce::FileChooser> chooser;
};
