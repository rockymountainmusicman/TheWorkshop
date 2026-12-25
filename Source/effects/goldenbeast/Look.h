#pragma once
#include <GoldenBeastData.h>
#include <juce_gui_basics/juce_gui_basics.h>

// A 1930s variety theatre bill from Hanwell, west London, set in wood type, with snare drums for knobs.
namespace goldenbeastlook
{
const juce::Colour ink { 0xff1b1819 }, paper { 0xffefe2c3 }, skin { 0xfffaf4e4 }, red { 0xffc22a20 }, blue { 0xff1f4a73 }, chrome { 0xffb9bdba }, tile { 0xff17372f };

#define UMBERFIELD_FONT(fn, res) inline juce::Font fn (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (GoldenBeastData::res, GoldenBeastData::res##Size); return juce::Font (juce::FontOptions (t).withHeight (h)); }
UMBERFIELD_FONT (slab, AlfaSlabOne_ttf)
UMBERFIELD_FONT (tall, LeagueGothic_ttf)
UMBERFIELD_FONT (sans, ZillaSlabMedium_ttf)
UMBERFIELD_FONT (sansBold, ZillaSlabBold_ttf)
#undef UMBERFIELD_FONT

// engraver's shading inside a shape: level lines that swell towards the right
inline void hatch (juce::Graphics& g, const juce::Path& shape, juce::Colour c, float step, float from, float to, float weight = 0.6f)
{
    juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (shape); const auto b = shape.getBounds(); g.setColour (c);
    for (float y = b.getY(); y < b.getBottom(); y += step)
    {
        juce::Path wedge; const float x0 = b.getX() + b.getWidth() * from, x1 = b.getX() + b.getWidth() * to, t = step * weight;
        wedge.addTriangle (x0, y + t * 0.5f, x1, y, x1, y + t); g.fillPath (wedge);
    }
}

class BillLook : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    BillLook()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, paper);
        setColour (ComboBox::backgroundColourId, skin); setColour (ComboBox::outlineColourId, ink); setColour (ComboBox::textColourId, ink); setColour (ComboBox::arrowColourId, ink);
        setColour (PopupMenu::backgroundColourId, skin); setColour (PopupMenu::textColourId, ink); setColour (PopupMenu::headerTextColourId, ink.withAlpha (0.7f));
        setColour (PopupMenu::highlightedBackgroundColourId, ink); setColour (PopupMenu::highlightedTextColourId, skin);
        setColour (TextButton::buttonColourId, skin); setColour (TextButton::buttonOnColourId, red); setColour (TextButton::textColourOffId, ink); setColour (TextButton::textColourOnId, skin);
        setColour (Label::textColourId, ink);
        setColour (Slider::textBoxTextColourId, ink); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack); setColour (Slider::textBoxHighlightColourId, red.withAlpha (0.4f));
        setColour (TextEditor::textColourId, ink); setColour (TextEditor::backgroundColourId, skin); setColour (TextEditor::outlineColourId, ink); setColour (TextEditor::focusedOutlineColourId, red); setColour (TextEditor::highlightColourId, red.withAlpha (0.4f)); setColour (TextEditor::highlightedTextColourId, ink); setColour (CaretComponent::caretColourId, ink);
        setColour (AlertWindow::backgroundColourId, skin); setColour (AlertWindow::textColourId, ink); setColour (AlertWindow::outlineColourId, ink);
        setColour (TooltipWindow::backgroundColourId, ink); setColour (TooltipWindow::textColourId, skin); setColour (TooltipWindow::outlineColourId, ink);
        setDefaultSansSerifTypeface (sans (15.0f).getTypefacePtr());
    }

    juce::Font getLabelFont (juce::Label&) override { return sansBold (16.0f * scale); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return sans (15.5f * scale); }
    juce::Font getPopupMenuFont() override { return sans (16.0f * scale); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return sansBold (15.0f * scale); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (b.getToggleState() ? red : skin.darker (down ? 0.2f : over ? 0.08f : 0.0f)); g.fillRoundedRectangle (r, 4.0f * scale);
        g.setColour (ink.withAlpha (b.isEnabled() ? 1.0f : 0.4f)); g.drawRoundedRectangle (r, 4.0f * scale, 1.6f * scale);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (skin); g.fillRoundedRectangle (r, 4.0f * scale); g.setColour (ink); g.drawRoundedRectangle (r, 4.0f * scale, 1.6f * scale);
        juce::Path p; const float x = (float) w - 14.0f * scale, y = (float) h * 0.5f, s = 4.5f * scale;
        p.addTriangle (x - s, y - s * 0.6f, x + s, y - s * 0.6f, x, y + s * 0.8f); g.fillPath (p);
    }

    // a snare drum from above: it turns with the knob, and the drumstick points at the number
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat(); const auto c = area.getCentre();
        const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, hoop = R * 0.68f, ang = a0 + pos * (a1 - a0); const bool on = s.isEnabled();
        const int marks = (int) s.getProperties().getWithDefault ("marks", 10); const bool numbers = marks == 10;
        const auto dim = [on] (juce::Colour k) { return on ? k : k.withMultipliedSaturation (0.3f).interpolatedWith (paper, 0.62f); };
        g.setFont (sansBold (juce::jmax (11.0f * scale, R * 0.23f)));
        for (int i = 0; i <= marks; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) marks; g.setColour (dim (ink));
            g.drawLine ({ c.getPointOnCircumference (hoop * 1.11f, a), c.getPointOnCircumference (hoop * 1.19f, a) }, 1.7f * scale);
            if (numbers) { const auto q = c.getPointOnCircumference (R * 0.925f, a); g.drawText (juce::String (i), juce::Rectangle<float> (R * 0.4f, R * 0.24f).withCentre (q), juce::Justification::centred, false); }
        }
        const auto disc = [&] (float r, juce::Colour k, float dx = 0, float dy = 0) { g.setColour (k); g.fillEllipse (c.x - r + dx, c.y - r + dy, r * 2, r * 2); };
        disc (hoop * 1.03f, ink.withAlpha (on ? 0.35f : 0.12f), 2.5f * scale, 4.0f * scale);
        for (int i = 0; i < 8; ++i)                                                                                    // tension rods
        {
            juce::Path lug; lug.addRoundedRectangle (-hoop * 0.085f, -hoop * 1.09f, hoop * 0.17f, hoop * 0.3f, hoop * 0.04f); lug.applyTransform (juce::AffineTransform::rotation (ang + 0.3927f + juce::MathConstants<float>::twoPi * (float) i / 8.0f).translated (c));
            g.setColour (dim (chrome)); g.fillPath (lug); g.setColour (dim (ink)); g.strokePath (lug, juce::PathStrokeType (1.3f * scale));
        }
        disc (hoop, dim (ink)); disc (hoop - 2.0f * scale, dim (red)); disc (hoop * 0.86f, dim (ink)); disc (hoop * 0.86f - 1.6f * scale, dim (skin));
        { juce::Path head; const float r = hoop * 0.82f; head.addEllipse (c.x - r, c.y - r, r * 2, r * 2); hatch (g, head, dim (ink).withAlpha (on ? 0.5f : 0.15f), 3.4f * scale, 0.62f, 1.0f, 0.42f); }
        juce::Path stick; const float t = hoop * 0.055f; stick.startNewSubPath (-t * 1.5f, hoop * 0.62f); stick.lineTo (-t * 0.75f, -hoop * 0.62f); stick.lineTo (t * 0.75f, -hoop * 0.62f); stick.lineTo (t * 1.5f, hoop * 0.62f); stick.quadraticTo (0, hoop * 0.70f, -t * 1.5f, hoop * 0.62f); stick.closeSubPath();
        juce::Path tip; tip.addEllipse (-t * 1.6f, -hoop * 0.90f, t * 3.2f, hoop * 0.32f); const auto turn = juce::AffineTransform::rotation (ang).translated (c); stick.applyTransform (turn); tip.applyTransform (turn);
        g.setColour (dim (ink)); g.strokePath (stick, juce::PathStrokeType (2.6f * scale)); g.strokePath (tip, juce::PathStrokeType (2.6f * scale)); g.setColour (dim (juce::Colour (0xffd9a55a))); g.fillPath (stick); g.setColour (dim (ink)); g.fillPath (tip);
        if (s.hasKeyboardFocus (true)) { g.setColour (blue); g.drawRoundedRectangle (area.reduced (1.0f), 4.0f, 1.5f); }
    }
};
}
