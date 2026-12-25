#pragma once

#include "PluginProcessor.h"
#include "WorkshopLook.h"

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

// TheVirtualPatchbay: the whole signal path as a patchbay. The input on the left, the four lanes, the mix, the stereo bus and the
// output. Drag from an output jack (the input's or a lane's) onto a later lane or the mix to add a cable; the others stay. Click a
// cable to take it out, or its tag to choose what it carries (stereo, mono, left, right). Clicking the mix opens its mixer. Each
// lane has its level, pan, mute, solo and polarity on its box, and effects can be dropped onto it from the chain list.
class WorkshopPatchbayView : public juce::Component,
                     private juce::Timer
{
public:
    explicit WorkshopPatchbayView (WorkshopProcessor&);
    ~WorkshopPatchbayView() override;

    void refresh();                                       // after the routing or the chains changed
    void paint (juce::Graphics&) override;
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;    // the cable being dragged
    void mouseDown (const juce::MouseEvent&) override;    // cables, their tags and the mix
    void mouseMove (const juce::MouseEvent&) override;

    static juce::String cablesText (unsigned from);       // "the input", "lane A + lane B", "nothing yet"

    // the cables, as the mouse makes them. src: -1 = the input, 0..3 = a lane; to: 0..3 = a lane, kMix = the mix
    static constexpr int kMix = wslane::kNumLanes;
    bool canConnect (int src, int to) const;
    bool isConnected (int src, int to) const;
    void connect (int src, int to, bool on);
    void setMixerShown (bool);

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
        juce::Point<float> outJack() const;      // where they start (right edge)

    private:
        WorkshopPatchbayView& owner;
        const int lane;
        bool hover = false;
        juce::TextButton post { "POST" };
        juce::Slider level, pan, align;
        juce::Label levelL, panL, alignL;
        float meterDb = -60.0f, corr = 0.0f;
        bool corrValid = false;
        juce::Rectangle<int> meterArea, phaseArea;
        juce::TextButton mute { "M" }, solo { "S" }, invert { juce::CharPointer_UTF8 ("\xc3\x98") }, edit { "Edit" };
        friend class WorkshopPatchbayView;
    };

    // An output's jack: cables are pulled out of it.
    class Jack : public juce::Component
    {
    public:
        Jack (WorkshopPatchbayView& o, int s) : owner (o), src (s) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setRepaintsOnMouseActivity (true); }
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
    private:
        WorkshopPatchbayView& owner;
        const int src;
    };

    // The mix as a mixer: what each lane sends into it.
    class Mixer : public juce::Component
    {
    public:
        explicit Mixer (WorkshopPatchbayView&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void sync();
    private:
        struct Strip
        {
            juce::ToggleButton on { "In the mix" };
            juce::ComboBox mode;
            juce::Slider level, pan;
            juce::TextButton mute { "M" }, solo { "S" };
            juce::Rectangle<int> area, meter;
        };
        WorkshopPatchbayView& owner;
        std::array<Strip, wslane::kNumLanes> strips;
        juce::TextButton back { "Back to the patchbay" };
    };

    void timerCallback() override;
    void showConfigMenu();
    juce::Rectangle<float> inputNode() const, mixNode() const, busNode() const, outNode() const;
    juce::Point<float> jackPoint (int src) const;
    int targetAt (juce::Point<float>) const;              // a lane, kMix or -1
    void dragCable (int src, juce::Point<float>);
    void dropCable (int src, juce::Point<float>);
    std::atomic<int>& cableMode (int src, int to) const;
    void showCableMenu (int src, int to, juce::Point<int> screen);

    struct Cable { juce::Path path; int src, to; juce::Rectangle<float> tag; };
    std::vector<Cable> cables;
    int dragSrc = -2, dragTo = -1;                         // -2 = none
    juce::Point<float> dragAt;
    int hitCable (juce::Point<float>) const;
    int hoverCable = -1;

    WorkshopProcessor& processor;
    wslook::SharedLook look;
    std::array<std::unique_ptr<LaneBox>, wslane::kNumLanes> boxes;
    std::array<std::unique_ptr<Jack>, wslane::kNumLanes + 1> jacks;      // the input's, then the lanes'
    std::unique_ptr<Mixer> mixer;
    juce::TextButton configBtn { "Configurations" }, busEdit { "Edit bus" };
    juce::ToggleButton busOn { "Bus on" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> busAtt;
    juce::Label hint;
    wslane::Plan plan;
    int ticks = 0;
    juce::Rectangle<int> diagram;
    std::unique_ptr<juce::FileChooser> chooser;
};
