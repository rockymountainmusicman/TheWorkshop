#pragma once

#include "PluginProcessor.h"
#include "UserPresets.h"

// The face of Cabby: a 1940s taxi stand. Five cabs wait in a row, each with its number on the roof light, and the dispatcher's
// board above shows how they fit together. Army green, taxi yellow and checkers, all drawn in code.
namespace cabby
{
struct Fonts
{
    juce::Typeface::Ptr title, caps, label;
    Fonts();
    static juce::Font of (const juce::Typeface::Ptr& t, float h) { return juce::Font (juce::FontOptions (t).withHeight (h)); }
};

struct Look final : public juce::LookAndFeel_V4
{
    explicit Look (const Fonts&);
    juce::Font getComboBoxFont (juce::ComboBox&) override               { return Fonts::of (fonts.label, 16.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override      { return Fonts::of (fonts.label, 16.0f); }
    juce::Font getPopupMenuFont() override                              { return Fonts::of (fonts.label, 17.0f); }
    const Fonts& fonts;
};

// A steering wheel hub of a knob: cream on ink, with a yellow pointer.
class Knob final : public juce::Slider
{
public:
    Knob (const juce::String& name, const juce::String& help, float diameter, juce::Colour letters, const Fonts&);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent& e) override { over = true;  repaint(); juce::Slider::mouseEnter (e); }
    void mouseExit (const juce::MouseEvent& e) override  { over = false; repaint(); juce::Slider::mouseExit (e); }
    void placeAt (float cx, float cy);
private:
    juce::Point<float> centre() const { return { (float) getWidth() * 0.5f, d * 0.5f + 9.0f }; }
    const float d; const juce::Colour letters; const Fonts& fonts; bool over = false;
};

class Push final : public juce::Button
{
public:
    enum Kind { lamp, tab, small };                  // a lamp with words, a tab on the board, a small key on a cab
    Push (const juce::String& text, const juce::String& help, Kind, const Fonts&, juce::Colour lit);
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    const Kind kind; const Fonts& fonts; const juce::Colour litColour;
};

// The dispatcher's board: all cabinets over each other, or their first milliseconds
class Board final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Board (CabbyProcessor&, const Fonts&);
    void paint (juce::Graphics&) override;
    void show (std::shared_ptr<const Result> r) { result = std::move (r); repaint(); }
    void setTiming (bool t) { timing = t; repaint(); }
    void setFocus (int slot) { if (slot != focus) { focus = slot; repaint(); } }
    juce::String message() const;
private:
    void paintTone (juce::Graphics&, juce::Rectangle<float>);
    void paintTiming (juce::Graphics&, juce::Rectangle<float>);
    CabbyProcessor& processor; const Fonts& fonts; std::shared_ptr<const Result> result; bool timing = false; int focus = -1;
};
}

class CabbyEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit CabbyEditor (CabbyProcessor&);
    ~CabbyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void showTiming (bool);
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int x, int y) override;
    static constexpr int baseW = 1040, baseH = 720;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    // one cab: roof light with its number, the name (click for the list), two knobs, the small keys, and a line on how it fits
    struct Card final : juce::Component, juce::SettableTooltipClient
    {
        Card (CabbyEditor&, int slot);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        juce::Rectangle<int> nameArea() const { return { 46, 8, getWidth() - 54, 42 }; }
        CabbyEditor& owner; const int slot;
        cabby::Knob gain, balance; cabby::Push mute, solo, flip; juce::TextButton prev { "<" }, next { ">" }, swap { "Swap" }, keep { "Keep it" };
        juce::String name, line; bool misfit = false, loaded = false, sounding = false;
        std::unique_ptr<SA> gainTo, balanceTo;
    };

    void timerCallback() override;
    float get (const juce::String& id) const { return processor.apvts.getRawParameterValue (id)->load(); }
    void toggle (const juce::String& id);
    void set (const juce::String& id, float value);
    void paintBack (juce::Graphics&);
    void chooseFolder(); void chooseFile (int slot); void openFolder (const juce::File&);
    void showList (int slot); void showPicks (int slot);
    void say (const juce::String& error) { if (error.isNotEmpty()) { note = error; noteUntil = juce::Time::getMillisecondCounter() + 7000; } refresh(); }

    struct Back final : juce::Component { CabbyEditor* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintBack (g); } };

    CabbyProcessor& processor;
    cabby::Fonts fonts;                  // before everything that draws with them
    cabby::Look look { fonts };
    juce::Component content; Back back; juce::Path emblem;
    std::unique_ptr<ufx::PresetBar> presets;
    juce::TextButton folderButton { "Load a folder" }, fiveBack { "< Last five" }, fiveOn { "Next five >" };
    juce::Label folderLabel, boardLine;
    cabby::Push tone, timing, on, align, fixes;
    cabby::Board board;
    juce::OwnedArray<Card> cards;
    juce::OwnedArray<cabby::Knob> knobs;
    juce::ComboBox leaders[3], flavor;
    std::vector<std::unique_ptr<SA>> attachments; std::vector<std::unique_ptr<CA>> boxAttachments;
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<const cabby::Result> shown;
    juce::String note; juce::uint32 noteUntil = 0;
    juce::TooltipWindow tips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabbyEditor)
};
