#pragma once
// The house look of the 1930s and 40s faces: ink on printed paper, hatching for shade, typed values. Each plugin adds its
// own panel picture, lettering, colours and knobs, so no two look alike.
// (The same file as in SpaceWheel, in a namespace of its own because The Workshop holds both.)
#include <juce_gui_basics/juce_gui_basics.h>

namespace spacemodprint
{
using P = juce::Point<float>;
inline P turned (P c, float angle, float r) { return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r }; }

// a hand-cut line: thick in the middle and pointed at the ends
inline void cutLine (juce::Graphics& g, P a, P b, float w)
{
    const auto d = b - a;
    const float len = std::max (0.01f, d.getDistanceFromOrigin());
    const P n (-d.y / len * w * 0.5f, d.x / len * w * 0.5f), mid = a + d * 0.5f;
    juce::Path p;
    p.startNewSubPath (a); p.quadraticTo (mid + n * 2.0f, b); p.quadraticTo (mid - n * 2.0f, a); p.closeSubPath();
    g.fillPath (p);
}

// horizontal hatching inside a round shape, heavier towards the lower right: the light is at the upper left
inline void hatchRound (juce::Graphics& g, const juce::Path& shape, P c, float r, float gap)
{
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (shape);
    for (float y = -r; y < r; y += gap)
    {
        const float half = std::sqrt (std::max (0.0f, r * r - y * y)), low = (y / r + 1.0f) * 0.5f;
        if (half < gap) continue;
        cutLine (g, { c.x - half * (0.15f + low * 0.85f) + (1.0f - low) * half * 0.9f, c.y + y },
                    { c.x + half * 1.05f, c.y + y + r * 0.05f }, gap * (0.35f + low * 0.75f));
    }
}

struct Colours
{
    juce::Colour ink, paper, letters, lit;      // letters: on the panel itself
};

class Look : public juce::LookAndFeel_V4
{
public:
    Look (Colours c, juce::Typeface::Ptr titleFace, juce::Typeface::Ptr labelFace)
        : colours (c), title (std::move (titleFace)), label (std::move (labelFace))
    {
        setDefaultSansSerifTypeface (label);
        setColour (juce::ComboBox::backgroundColourId, c.paper);
        setColour (juce::ComboBox::textColourId, c.ink);
        setColour (juce::ComboBox::outlineColourId, c.ink);
        setColour (juce::ComboBox::arrowColourId, c.ink);
        setColour (juce::ComboBox::focusedOutlineColourId, c.lit);
        setColour (juce::TextButton::buttonColourId, c.paper);
        setColour (juce::TextButton::buttonOnColourId, c.lit);
        setColour (juce::TextButton::textColourOffId, c.ink);
        setColour (juce::TextButton::textColourOnId, c.ink);
        setColour (juce::PopupMenu::backgroundColourId, c.paper);
        setColour (juce::PopupMenu::textColourId, c.ink);
        setColour (juce::PopupMenu::headerTextColourId, c.ink.withAlpha (0.65f));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, c.ink);
        setColour (juce::PopupMenu::highlightedTextColourId, c.paper);
        setColour (juce::Slider::textBoxTextColourId, c.letters);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, c.letters);
        setColour (juce::Label::textWhenEditingColourId, c.ink);
        setColour (juce::Label::backgroundWhenEditingColourId, c.paper);
        setColour (juce::TextEditor::textColourId, c.ink);
        setColour (juce::TextEditor::backgroundColourId, c.paper);
        setColour (juce::TextEditor::highlightColourId, c.lit.withAlpha (0.5f));
        setColour (juce::TextEditor::highlightedTextColourId, c.ink);
        setColour (juce::CaretComponent::caretColourId, c.ink);
        setColour (juce::ToggleButton::textColourId, c.letters);
        setColour (juce::TooltipWindow::backgroundColourId, c.ink);
        setColour (juce::TooltipWindow::textColourId, c.paper);
        setColour (juce::TooltipWindow::outlineColourId, c.ink);
        setColour (juce::AlertWindow::backgroundColourId, c.paper);
        setColour (juce::AlertWindow::textColourId, c.ink);
        setColour (juce::AlertWindow::outlineColourId, c.ink);
    }

    juce::Font titleFont (float h) const { return juce::Font (juce::FontOptions (title).withHeight (h)); }
    juce::Font labelFont (float h) const { return juce::Font (juce::FontOptions (label).withHeight (h)); }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return labelFont (17.0f); }
    juce::Font getPopupMenuFont() override { return labelFont (18.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return labelFont (16.0f); }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (labelFont (17.0f));
        return l;
    }

    // a jewel lamp that glows when it is on
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const float y = (float) b.getHeight() * 0.5f;
        const juce::Rectangle<float> bulb (6.0f, y - 9.0f, 18.0f, 18.0f);
        if (b.getToggleState())
        {
            g.setGradientFill (juce::ColourGradient (colours.lit.withAlpha (0.7f), bulb.getCentre(),
                                                     colours.lit.withAlpha (0.0f), bulb.getCentre().translated (15.0f, 0.0f), true));
            g.fillEllipse (bulb.expanded (6.0f));
        }
        g.setColour (b.getToggleState() ? colours.lit : colours.ink.interpolatedWith (colours.paper, 0.2f));
        g.fillEllipse (bulb);
        g.setColour (colours.ink);
        g.drawEllipse (bulb, 2.2f);
        g.setColour (colours.paper.withAlpha (b.getToggleState() ? 0.9f : 0.35f));
        g.fillEllipse (bulb.getX() + 4.5f, bulb.getY() + 4.0f, 4.5f, 3.5f);
        if (over || b.hasKeyboardFocus (false))
        {
            g.setColour (colours.letters);
            g.drawEllipse (bulb.expanded (2.5f), 1.2f);
        }
        g.setColour (colours.letters);
        g.setFont (labelFont (17.0f));
        g.drawText (b.getButtonText(), juce::Rectangle<float> (31.0f, 0.0f, (float) b.getWidth() - 31.0f, (float) b.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    // dial marks round a knob; the ones up to the value are lit. The knob itself is each plugin's own.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float from, float to, juce::Slider& s) override
    {
        const auto box = juce::Rectangle<int> (x, y, w, h).toFloat();
        const float r = juce::jmin (box.getWidth(), box.getHeight()) * 0.5f - 11.0f;
        const auto c = box.getCentre();
        const float angle = from + pos * (to - from);
        const int marks = 21;
        for (int i = 0; i < marks; ++i)
        {
            const float t = (float) i / (float) (marks - 1), a = from + t * (to - from);
            const bool big = i % 10 == 0;
            g.setColour (t <= pos + 0.001f ? markOn : markOff);
            g.drawLine ({ turned (c, a, r + 4.0f), turned (c, a, r + (big ? 10.5f : 8.5f)) }, big ? 2.2f : 1.5f);
        }
        drawKnob (g, c, r, angle);
        if (s.hasKeyboardFocus (false))
        {
            g.setColour (colours.letters.withAlpha (0.7f));
            g.drawEllipse (c.x - r - 2.0f, c.y - r - 2.0f, r * 2.0f + 4.0f, r * 2.0f + 4.0f, 1.2f);
        }
    }

    virtual void drawKnob (juce::Graphics&, P centre, float radius, float angle) = 0;

    const Colours colours;

protected:
    juce::Colour markOn, markOff;

private:
    juce::Typeface::Ptr title, label;
};
} // namespace spacemodprint
