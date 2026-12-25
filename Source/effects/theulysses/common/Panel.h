#pragma once
#include "Emblem.h"
#include "Processor.h"
#include "UserPresets.h"
#include <PedalFonts.h>

// What every pedal's panel is made of. How it all looks is up to the pedal: it gives the drawing for its knobs, switch and picture.
namespace theulyssespedal
{
using P = juce::Point<float>; using Box = juce::Rectangle<float>;

inline juce::Typeface::Ptr face (const void* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); }
inline juce::Font label (float h) { static auto t = face (PedalFonts::BarlowMedium_ttf, PedalFonts::BarlowMedium_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
inline juce::Font labelBold (float h) { static auto t = face (PedalFonts::BarlowSemiBold_ttf, PedalFonts::BarlowSemiBold_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
inline P turned (P c, float angle, float r) { return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r }; }

// a hand-cut line: thick in the middle and pointed at the ends
inline void cutLine (juce::Graphics& g, P a, P b, float w)
{
    const auto d = b - a; const float len = juce::jmax (0.01f, d.getDistanceFromOrigin()); const P n (-d.y / len * w, d.x / len * w), mid = a + d * 0.5f;
    juce::Path p; p.startNewSubPath (a); p.quadraticTo (mid + n, b); p.quadraticTo (mid - n, a); p.closeSubPath(); g.fillPath (p);
}

// engraver's shading inside a shape: lines that swell from left (from) to right (to)
inline void hatch (juce::Graphics& g, const juce::Path& shape, float step, float from, float to, float weight = 0.6f)
{
    juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (shape); const auto b = shape.getBounds();
    for (float y = b.getY(); y < b.getBottom() + step; y += step)
    {
        juce::Path w; const float x0 = b.getX() + b.getWidth() * from, x1 = b.getX() + b.getWidth() * to, t = step * weight;
        w.addTriangle (x0, y + t * 0.5f, x1, y, x1, y + t); g.fillPath (w);
    }
}

struct Colours { juce::Colour paper, ink, accent; };

class Look final : public juce::LookAndFeel_V4
{
public:
    explicit Look (Colours c)
    {
        using C = juce::ComboBox; using B = juce::TextButton; using M = juce::PopupMenu; using T = juce::TooltipWindow; using A = juce::AlertWindow; using E = juce::TextEditor;
        setColour (C::backgroundColourId, c.paper); setColour (C::textColourId, c.ink); setColour (C::outlineColourId, c.ink); setColour (C::arrowColourId, c.ink);
        setColour (B::buttonColourId, c.paper); setColour (B::textColourOffId, c.ink); setColour (B::textColourOnId, c.ink);
        setColour (M::backgroundColourId, c.paper); setColour (M::textColourId, c.ink); setColour (M::headerTextColourId, c.ink.withAlpha (0.65f)); setColour (M::highlightedBackgroundColourId, c.ink); setColour (M::highlightedTextColourId, c.paper);
        setColour (T::backgroundColourId, c.ink); setColour (T::textColourId, c.paper); setColour (T::outlineColourId, c.paper);
        setColour (A::backgroundColourId, c.paper); setColour (A::textColourId, c.ink); setColour (A::outlineColourId, c.ink);
        setColour (E::backgroundColourId, juce::Colours::white); setColour (E::textColourId, c.ink); setColour (E::outlineColourId, c.ink); setColour (E::focusedOutlineColourId, c.accent); setColour (E::highlightColourId, c.accent.withAlpha (0.35f)); setColour (E::highlightedTextColourId, c.ink); setColour (juce::CaretComponent::caretColourId, c.ink);
        setDefaultSansSerifTypeface (label (15.0f).getTypefacePtr());
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return label (16.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return label (16.0f); }
    juce::Font getPopupMenuFont() override { return label (17.0f); }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& fill, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f); const float a = b.isEnabled() ? 1.0f : 0.45f;
        g.setColour (fill.darker (down ? 0.2f : over ? 0.08f : 0.0f).withMultipliedAlpha (a)); g.fillRoundedRectangle (r, 3.0f); g.setColour (findColour (juce::ComboBox::outlineColourId).withMultipliedAlpha (a)); g.drawRoundedRectangle (r, 3.0f, 1.4f);
    }
};

class Knob final : public juce::Slider
{
public:
    static constexpr float sweep = 2.35f;                       // about 135 degrees each way
    using Draw = std::function<void (juce::Graphics&, const Knob&, P centre, float radius, float angle)>;
    Draw draw; bool over = false;
    Knob()
    {
        setSliderStyle (RotaryHorizontalVerticalDrag); setTextBoxStyle (NoTextBox, false, 0, 0); setMouseDragSensitivity (220); setWantsKeyboardFocus (true);
    }
    void place (float cx, float cy, float radius) { r = radius; const float w = juce::jmax (r + 24.0f, 58.0f); setBounds (Box (cx - w, cy - r - 18, w * 2, r * 2 + 72).toNearestInt()); }
    P middle() const { return { (float) getWidth() * 0.5f, r + 18.0f }; }
    float turn() const { return (float) const_cast<Knob*> (this)->valueToProportionOfLength (getValue()); }
    Box words() const { return getLocalBounds().toFloat().withTop (middle().y + r + 10.0f); }
    void paint (juce::Graphics& g) override { if (draw) draw (g, *this, middle(), r, (turn() * 2.0f - 1.0f) * sweep); }
    bool hitTest (int x, int y) override { return middle().getDistanceFrom ({ (float) x, (float) y }) <= r + 8.0f; }
    void mouseEnter (const juce::MouseEvent& e) override { over = true; repaint(); juce::Slider::mouseEnter (e); }
    void mouseExit (const juce::MouseEvent& e) override { over = false; repaint(); juce::Slider::mouseExit (e); }
    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }
private:
    float r = 40.0f;
};

// One button that belongs to a choice (or to bypass). The pedal draws it.
class Press final : public juce::Button
{
public:
    using Draw = std::function<void (juce::Graphics&, Box, const juce::String&, bool on, bool over)>;
    Draw draw;
    Press (const juce::String& words, const juce::String& help) : juce::Button (words) { setTooltip (help); setTitle (words); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool over, bool) override { if (draw) draw (g, getLocalBounds().toFloat(), getName(), getToggleState(), over || hasKeyboardFocus (true)); }
};

class Panel : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    Panel (Processor& p, int w, int h, Colours c) : AudioProcessorEditor (p), proc (p), look (c), baseW (w), baseH (h)
    {
        setLookAndFeel (&look); addAndMakeVisible (content); back.owner = this; back.setBounds (0, 0, w, h); content.addAndMakeVisible (back); picture.owner = this; picture.setInterceptsMouseClicks (false, false); content.addAndMakeVisible (picture);
        presets = std::make_unique<ufx::PresetBar> (proc, proc.spec.name, proc.presetNames(), [this] (int i) { proc.applyPreset (i); }); content.addAndMakeVisible (*presets);
        static const char* ids[] = { "drive", "tone", "level", "trim" };
        for (int i = 0; i < 4; ++i)
        {
            auto& k = knobs[i]; k.setName (i < 3 ? proc.spec.knob[i] : "Input"); k.setTitle (k.getName());
            k.setTooltip (i < 3 ? proc.spec.help[i] : "How hot the guitar goes in. Turn it up for a quiet recording, down if everything breaks up too soon");
            attached.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ids[i], k));
            k.setDoubleClickReturnValue (true, proc.apvts.getParameter (ids[i])->convertFrom0to1 (proc.apvts.getParameter (ids[i])->getDefaultValue())); content.addAndMakeVisible (k);
        }
        for (int i = 0; i < proc.spec.voices.size(); ++i) { auto* b = voices.add (new Press (proc.spec.voices[i], proc.spec.voiceHelp)); b->onClick = [this, i] { put ("voice", (float) i); }; content.addAndMakeVisible (b); }
        on.onClick = [this] { put ("bypass", get ("bypass") > 0.5f ? 0.0f : 1.0f); }; content.addAndMakeVisible (on);
        emblem = juce::Drawable::parseSVGPath (emblemPath);
    }
    ~Panel() override { stopTimer(); setLookAndFeel (nullptr); }
    void resized() override { content.setBounds (0, 0, baseW, baseH); content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW)); proc.apvts.state.setProperty ("width", getWidth(), nullptr); }
    void pose (float level, float atPhase) { stopTimer(); swell = level; phase = atPhase; sync(); repaint(); }

protected:
    virtual void drawBack (juce::Graphics&) = 0;                // the parts that never move
    virtual void drawPicture (juce::Graphics&) = 0;             // the part that follows the guitar, in the picture's own coordinates
    void open()                                                 // last in the pedal's constructor
    {
        sync(); startTimerHz (30); const int w = juce::jlimit (baseW * 2 / 3, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));
        setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH); setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2); setSize (w, juce::roundToInt ((float) w * (float) baseH / (float) baseW));
    }
    float get (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void drawMaker (juce::Graphics& g, float x, float y, float h, juce::Colour c) const
    {
        g.setColour (c); g.fillPath (emblem, juce::AffineTransform::scale (h / 1024.0f).translated (x, y));
        g.setFont (labelBold (h * 0.62f)); g.drawText ("Umberfield Audio", Box (x + h * 1.25f, y, 200, h), juce::Justification::centredLeft, false);
    }

    Processor& proc; Look look; const int baseW, baseH;
    juce::Component content; std::unique_ptr<ufx::PresetBar> presets; Knob knobs[4]; juce::OwnedArray<Press> voices; Press on { "On", "On, or off to hear the guitar alone" };
    float swell = 0.0f, phase = 0.0f;                           // how loud the playing is (0 to 1, falling slowly) and a clock
    struct Layer final : juce::Component { Panel* owner = nullptr; void paint (juce::Graphics& g) override { this == &owner->back ? owner->drawBack (g) : owner->drawPicture (g); } };
    Layer back, picture;

private:
    void put (const char* id, float v) { auto* q = proc.apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); sync(); }
    void sync() { const int v = juce::roundToInt (get ("voice")); for (int i = 0; i < voices.size(); ++i) voices[i]->setToggleState (i == v, juce::dontSendNotification); on.setToggleState (get ("bypass") < 0.5f, juce::dontSendNotification); }
    void timerCallback() override
    {
        sync(); const float goal = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (proc.loudest.exchange (0.0f), -60.0f) / 42.0f), before = swell;
        swell += (goal - swell) * (goal > swell ? 0.45f : 0.07f); if (swell < 0.004f) swell = 0.0f;
        if (swell > 0.0f || before > 0.0f) { phase += 0.035f + 0.09f * swell; picture.repaint(); }
    }
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attached; juce::Path emblem; juce::TooltipWindow tips { this, 600 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Panel)
};
}
