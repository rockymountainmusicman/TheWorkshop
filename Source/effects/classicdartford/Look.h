#pragma once
#include <DartfordData.h>
#include <juce_gui_basics/juce_gui_basics.h>

// A 1930s railway poster of Dartford, Kent, next to a maroon locomotive plate with brass hand-wheels for knobs.
namespace classicdartfordlook
{
const juce::Colour ink { 0xff1c1a20 }, cream { 0xfff3e8cd }, maroon { 0xff5c1620 }, deep { 0xff3a0d15 }, brass { 0xffd0a045 }, shine { 0xfff4d98c }, dark { 0xff7a5518 }, red { 0xffc0392b }, green { 0xff4f7a42 }, sky { 0xff9fc4c4 };

#define UMBERFIELD_FONT(fn, res) inline juce::Font fn (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (DartfordData::res, DartfordData::res##Size); return juce::Font (juce::FontOptions (t).withHeight (h)); }
UMBERFIELD_FONT (poster, CabinBold_ttf)
UMBERFIELD_FONT (sans, CabinMedium_ttf)
UMBERFIELD_FONT (sansBold, CabinSemiBold_ttf)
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

class PlateLook : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    PlateLook()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, maroon);
        setColour (ComboBox::backgroundColourId, cream); setColour (ComboBox::outlineColourId, ink); setColour (ComboBox::textColourId, ink); setColour (ComboBox::arrowColourId, ink);
        setColour (PopupMenu::backgroundColourId, cream); setColour (PopupMenu::textColourId, ink); setColour (PopupMenu::headerTextColourId, ink.withAlpha (0.7f));
        setColour (PopupMenu::highlightedBackgroundColourId, ink); setColour (PopupMenu::highlightedTextColourId, cream);
        setColour (TextButton::buttonColourId, cream); setColour (TextButton::buttonOnColourId, brass); setColour (TextButton::textColourOffId, ink); setColour (TextButton::textColourOnId, ink);
        setColour (Label::textColourId, cream);
        setColour (Slider::textBoxTextColourId, cream); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack); setColour (Slider::textBoxHighlightColourId, brass.withAlpha (0.4f));
        setColour (TextEditor::textColourId, ink); setColour (TextEditor::backgroundColourId, cream); setColour (TextEditor::outlineColourId, ink); setColour (TextEditor::focusedOutlineColourId, red); setColour (TextEditor::highlightColourId, brass.withAlpha (0.4f)); setColour (TextEditor::highlightedTextColourId, ink); setColour (CaretComponent::caretColourId, ink);
        setColour (AlertWindow::backgroundColourId, cream); setColour (AlertWindow::textColourId, ink); setColour (AlertWindow::outlineColourId, ink);
        setColour (TooltipWindow::backgroundColourId, ink); setColour (TooltipWindow::textColourId, cream); setColour (TooltipWindow::outlineColourId, ink);
        setDefaultSansSerifTypeface (sans (15.0f).getTypefacePtr());
    }

    juce::Font getLabelFont (juce::Label&) override { return sansBold (16.0f * scale); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return sans (15.5f * scale); }
    juce::Font getPopupMenuFont() override { return sans (16.0f * scale); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return sansBold (15.0f * scale); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (b.getToggleState() ? brass : cream.darker (down ? 0.2f : over ? 0.08f : 0.0f)); g.fillRoundedRectangle (r, 4.0f * scale);
        g.setColour (ink.withAlpha (b.isEnabled() ? 1.0f : 0.4f)); g.drawRoundedRectangle (r, 4.0f * scale, 1.6f * scale);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (cream); g.fillRoundedRectangle (r, 4.0f * scale); g.setColour (ink); g.drawRoundedRectangle (r, 4.0f * scale, 1.6f * scale);
        juce::Path p; const float x = (float) w - 14.0f * scale, y = (float) h * 0.5f, s = 4.5f * scale;
        p.addTriangle (x - s, y - s * 0.6f, x + s, y - s * 0.6f, x, y + s * 0.8f); g.fillPath (p);
    }

    // a brass hand-wheel: it turns with the knob, and the red spoke points at the number
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat(); const auto c = area.getCentre();
        const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, rim = R * 0.70f, ang = a0 + pos * (a1 - a0); const bool on = s.isEnabled();
        const int marks = (int) s.getProperties().getWithDefault ("marks", 10); const bool numbers = marks == 10;
        const auto dim = [on] (juce::Colour k) { return on ? k : k.withMultipliedSaturation (0.4f).interpolatedWith (maroon, 0.6f); };
        g.setFont (sansBold (juce::jmax (10.0f * scale, R * 0.21f)));
        for (int i = 0; i <= marks; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) marks; g.setColour (dim (cream));
            g.drawLine ({ c.getPointOnCircumference (rim * 1.06f, a), c.getPointOnCircumference (rim * 1.14f, a) }, 1.6f * scale);
            if (numbers) { const auto q = c.getPointOnCircumference (R * 0.92f, a); g.drawText (juce::String (i), juce::Rectangle<float> (R * 0.4f, R * 0.24f).withCentre (q), juce::Justification::centred, false); }
        }
        g.setColour (deep); g.fillEllipse (c.x - rim, c.y - rim, rim * 2, rim * 2);                                   // the hollow behind the wheel
        const auto ring = [&] (float r, float thick, juce::Colour k, float dx = 0, float dy = 0) { g.setColour (k); g.drawEllipse (c.x - r + dx, c.y - r + dy, r * 2, r * 2, thick); };
        ring (rim * 0.88f, rim * 0.22f, juce::Colours::black.withAlpha (0.45f), 2.5f * scale, 4.0f * scale);
        for (int i = 5; --i >= 0;)                                                                                     // spokes, the red one last and on top
        {
            const float a = ang + juce::MathConstants<float>::twoPi * (float) i / 5.0f; juce::Path p; const float w0 = rim * 0.10f, w1 = rim * (i == 0 ? 0.075f : 0.06f);
            p.startNewSubPath (-w0, 0); p.quadraticTo (-w1, -rim * 0.4f, -w1, -rim * 0.82f); p.lineTo (w1, -rim * 0.82f); p.quadraticTo (w1, -rim * 0.4f, w0, 0); p.closeSubPath();
            p.applyTransform (juce::AffineTransform::rotation (a).translated (c)); g.setColour (dim (i == 0 ? red : brass)); g.fillPath (p); g.setColour (ink); g.strokePath (p, juce::PathStrokeType (1.2f * scale));
        }
        ring (rim * 0.88f, rim * 0.24f, ink); ring (rim * 0.88f, rim * 0.24f - 3.0f * scale, dim (brass)); ring (rim * 0.93f, rim * 0.045f, dim (shine)); ring (rim * 0.81f, rim * 0.05f, dim (dark));
        for (int i = 0; i < 20; ++i) { if (i == 0) continue; const float a = ang + juce::MathConstants<float>::twoPi * (float) i / 20.0f; g.setColour (dim (dark)); g.drawLine ({ c.getPointOnCircumference (rim * 0.94f, a), c.getPointOnCircumference (rim * 1.0f, a) }, 1.3f * scale); }
        const float hub = rim * 0.24f; g.setColour (dim (brass)); g.fillEllipse (c.x - hub, c.y - hub, hub * 2, hub * 2); ring (hub, 1.6f * scale, ink);
        juce::Path nut; nut.addPolygon (c, 6, hub * 0.62f, ang); g.setColour (dim (dark)); g.fillPath (nut); g.setColour (dim (shine)); g.strokePath (nut, juce::PathStrokeType (1.1f * scale));
        juce::Path tip; const float t = rim * 0.13f; tip.addTriangle (-t, -rim * 0.80f, t, -rim * 0.80f, 0, -rim * 1.04f); tip.applyTransform (juce::AffineTransform::rotation (ang).translated (c)); g.setColour (dim (red)); g.fillPath (tip); g.setColour (ink); g.strokePath (tip, juce::PathStrokeType (1.2f * scale));
        if (s.hasKeyboardFocus (true)) { g.setColour (shine); g.drawRoundedRectangle (area.reduced (1.0f), 4.0f, 1.5f); }
    }
};
}
