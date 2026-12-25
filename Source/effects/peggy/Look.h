#pragma once
#include <PeggyData.h>
#include <juce_gui_basics/juce_gui_basics.h>

// A 1930s theatre: the name Peggy on the stage, and a walnut radio cabinet with bakelite knobs for the front of it.
namespace peggylook
{
const juce::Colour ink { 0xff1d1512 }, paper { 0xffeadcb8 }, skin { 0xfff1e8d0 }, ivory { 0xffe6d6ae }, red { 0xff9c3b2a }, teal { 0xff3f6a66 }, gold { 0xffc4933c }, bakelite { 0xff3a2016 };

#define UMBERFIELD_FONT(fn, res) inline juce::Font fn (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (PeggyData::res, PeggyData::res##Size); return juce::Font (juce::FontOptions (t).withHeight (h)); }
UMBERFIELD_FONT (marquee, Limelight_ttf)
UMBERFIELD_FONT (sans, JosefinSansSemiBold_ttf)
UMBERFIELD_FONT (sansBold, JosefinSansBold_ttf)
#undef UMBERFIELD_FONT

class StageLook : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    StageLook()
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

    // a fluted bakelite radio knob with an ivory pointer, over a printed dial
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat(); const auto c = area.getCentre(); using juce::MathConstants;
        const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, ring = R * 0.68f, ang = a0 + pos * (a1 - a0); const bool on = s.isEnabled();
        const int marks = (int) s.getProperties().getWithDefault ("marks", 10); const bool numbers = marks == 10;
        const auto dim = [on] (juce::Colour k) { return on ? k : k.interpolatedWith (ivory, 0.62f); };
        g.setFont (sansBold (juce::jmax (11.0f * scale, R * 0.24f)));
        { juce::Path arc; arc.addCentredArc (c.x, c.y, ring * 1.13f, ring * 1.13f, 0, a0, a1, true); g.setColour (dim (red)); g.strokePath (arc, juce::PathStrokeType (1.4f * scale)); }
        for (int i = 0; i <= marks; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) marks; g.setColour (dim (ink));
            g.drawLine ({ c.getPointOnCircumference (ring * 1.07f, a), c.getPointOnCircumference (ring * 1.18f, a) }, 1.8f * scale);
            if (numbers) { const auto q = c.getPointOnCircumference (R * 0.93f, a).translated (0, 1.5f * scale); g.drawText (juce::String (i), juce::Rectangle<float> (R * 0.4f, R * 0.26f).withCentre (q), juce::Justification::centred, false); }
        }
        const auto disc = [&] (float r, juce::Colour k, float dx = 0, float dy = 0) { g.setColour (k); g.fillEllipse (c.x - r + dx, c.y - r + dy, r * 2, r * 2); };
        disc (ring, ink.withAlpha (on ? 0.35f : 0.10f), 2.0f * scale, 5.0f * scale);
        juce::Path rim; const int teeth = 28; for (int i = 0; i < teeth * 4; ++i) { const auto q = c.getPointOnCircumference (ring * ((i & 3) < 2 ? 1.0f : 0.945f), ang + MathConstants<float>::twoPi * ((float) i + 0.5f) / (float) (teeth * 4)); if (i) rim.lineTo (q); else rim.startNewSubPath (q); } rim.closeSubPath();
        g.setColour (dim (bakelite)); g.fillPath (rim); g.setColour (dim (ink)); g.strokePath (rim, juce::PathStrokeType (1.8f * scale, juce::PathStrokeType::curved));
        const float in = ring * 0.80f; g.setGradientFill ({ dim (juce::Colour (0xff8a5434)), c.x - in * 0.6f, c.y - in, dim (juce::Colour (0xff2c160e)), c.x + in * 0.5f, c.y + in, false }); g.fillEllipse (c.x - in, c.y - in, in * 2, in * 2); g.setColour (dim (ink)); g.drawEllipse (c.x - in, c.y - in, in * 2, in * 2, 1.6f * scale);
        const float cap = ring * 0.36f; g.setGradientFill ({ dim (juce::Colour (0xffe0b865)), c.x - cap, c.y - cap, dim (juce::Colour (0xff8a5f22)), c.x + cap, c.y + cap, false }); g.fillEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2); g.setColour (dim (ink)); g.drawEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2, 1.6f * scale);
        { juce::Path hand; hand.addRoundedRectangle (-ring * 0.055f, -ring * 0.97f, ring * 0.11f, ring * 0.56f, ring * 0.05f); hand.applyTransform (juce::AffineTransform::rotation (ang).translated (c)); g.setColour (dim (ink)); g.strokePath (hand, juce::PathStrokeType (2.0f * scale)); g.setColour (dim (skin)); g.fillPath (hand); }
        { juce::Path glare; glare.addCentredArc (c.x, c.y, in * 0.86f, in * 0.86f, 0, -1.25f, -0.35f, true); g.setColour (skin.withAlpha (on ? 0.35f : 0.12f)); g.strokePath (glare, juce::PathStrokeType (2.6f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        if (s.hasKeyboardFocus (true)) { g.setColour (red); g.drawRoundedRectangle (area.reduced (1.0f), 4.0f, 1.5f); }
    }
};
}
