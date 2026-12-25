#pragma once
#include <BumblebeeData.h>
#include <juce_gui_basics/juce_gui_basics.h>

// A 1930s racing cockpit: every knob is a round black instrument with a yellow needle, the switches are bat-handled levers, and the choices are enamel keys.
namespace thebumblebeelook
{
const juce::Colour ink { 0xff17130f }, cream { 0xfff7e9c4 }, honey { 0xfff6b51e }, amber { 0xffd9821c }, red { 0xffc23b22 }, face { 0xff1b1917 }, sky { 0xff7fc4b4 };

#define UMBERFIELD_FONT(fn, res) inline juce::Font fn (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (BumblebeeData::res, BumblebeeData::res##Size); return juce::Font (juce::FontOptions (t).withHeight (h)); }
UMBERFIELD_FONT (deco, Righteous_ttf)
UMBERFIELD_FONT (sans, JostMedium_ttf)
UMBERFIELD_FONT (sansBold, JostSemiBold_ttf)
#undef UMBERFIELD_FONT

class CockpitLook : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    CockpitLook()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, face);
        setColour (ComboBox::backgroundColourId, cream); setColour (ComboBox::outlineColourId, ink); setColour (ComboBox::textColourId, ink); setColour (ComboBox::arrowColourId, red);
        setColour (PopupMenu::backgroundColourId, cream); setColour (PopupMenu::textColourId, ink); setColour (PopupMenu::headerTextColourId, red); setColour (PopupMenu::highlightedBackgroundColourId, honey); setColour (PopupMenu::highlightedTextColourId, ink);
        setColour (TextButton::textColourOffId, ink); setColour (TextButton::textColourOnId, ink); setColour (Label::textColourId, ink);
        setColour (Slider::textBoxTextColourId, ink); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack); setColour (Slider::textBoxHighlightColourId, honey.withAlpha (0.5f));
        setColour (TextEditor::textColourId, ink); setColour (TextEditor::backgroundColourId, cream); setColour (TextEditor::outlineColourId, ink); setColour (TextEditor::focusedOutlineColourId, red); setColour (TextEditor::highlightColourId, honey.withAlpha (0.6f)); setColour (TextEditor::highlightedTextColourId, ink); setColour (CaretComponent::caretColourId, red);
        setColour (AlertWindow::backgroundColourId, cream); setColour (AlertWindow::textColourId, ink); setColour (AlertWindow::outlineColourId, amber);
        setColour (TooltipWindow::backgroundColourId, cream); setColour (TooltipWindow::textColourId, ink); setColour (TooltipWindow::outlineColourId, amber);
        setDefaultSansSerifTypeface (sans (15.0f).getTypefacePtr());
    }

    juce::Font getLabelFont (juce::Label&) override { return sansBold (16.5f * scale); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return sans (16.0f * scale); }
    juce::Font getPopupMenuFont() override { return sans (16.5f * scale); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return sansBold (16.0f * scale); }

    // enamel keys: cream when off, honey yellow when chosen
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f * scale); const bool on = b.getToggleState(); const float round = 4.0f * scale, dark = (b.isEnabled() ? 0.0f : 0.75f) + (down ? 0.15f : over ? 0.06f : 0.0f);
        g.setColour (ink); g.fillRoundedRectangle (r.expanded (1.0f * scale), round); const juce::Colour a (on ? 0xffffd75e : 0xfff9eecf), c (on ? 0xfff09a16 : 0xffd9c79b);
        g.setGradientFill ({ a.darker (dark), 0, r.getY(), c.darker (dark), 0, r.getBottom(), false }); g.fillRoundedRectangle (r, round);
        if (b.hasKeyboardFocus (true)) { g.setColour (red); g.drawRoundedRectangle (r, round, 1.8f * scale); }
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setColour (ink.withAlpha (b.isEnabled() ? 1.0f : 0.8f)); g.setFont (getTextButtonFont (b, 0)); g.drawFittedText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, 1);
    }

    // a bat-handled switch: up is on, with a small lamp above it
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto r = b.getLocalBounds().toFloat(); const bool on = b.getToggleState(), live = b.isEnabled(); const float s = scale; const juce::Point<float> c (r.getCentreX(), r.getY() + 53 * s); auto dim = [live] (juce::Colour k) { return live ? k : k.interpolatedWith (face, 0.70f); };
        const juce::Point<float> lamp (c.x, r.getY() + 9 * s); if (on && live) { g.setGradientFill ({ honey.withAlpha (0.75f), lamp.x, lamp.y, honey.withAlpha (0.0f), lamp.x + 14 * s, lamp.y, true }); g.fillEllipse (juce::Rectangle<float> (28 * s, 28 * s).withCentre (lamp)); }
        g.setColour (ink); g.fillEllipse (juce::Rectangle<float> (13 * s, 13 * s).withCentre (lamp)); g.setColour (on && live ? juce::Colour (0xffffe48a) : juce::Colour (0xff5b451c)); g.fillEllipse (juce::Rectangle<float> (9 * s, 9 * s).withCentre (lamp));
        juce::Path nut; nut.addPolygon (c, 6, 13 * s, 0.26f); g.setGradientFill ({ dim (juce::Colour (0xffefeee6)), c.x, c.y - 12 * s, dim (juce::Colour (0xff5d605e)), c.x, c.y + 12 * s, false }); g.fillPath (nut); g.setColour (ink); g.drawEllipse (juce::Rectangle<float> (14 * s, 14 * s).withCentre (c), 1.6f * s); g.fillEllipse (juce::Rectangle<float> (12 * s, 12 * s).withCentre (c));
        const float way = on ? -1.0f : 1.0f; juce::Path bat; bat.startNewSubPath (c.x - 3.0f * s, c.y); bat.lineTo (c.x - 6.0f * s, c.y + way * 20 * s); bat.quadraticTo (c.x, c.y + way * 30 * s, c.x + 6.0f * s, c.y + way * 20 * s); bat.lineTo (c.x + 3.0f * s, c.y); bat.closeSubPath();
        juce::ColourGradient metal (dim (juce::Colour (0xff70736f)), c.x - 6 * s, 0, dim (juce::Colour (0xff6a6d69)), c.x + 6 * s, 0, false); metal.addColour (0.35, dim (over ? juce::Colours::white : juce::Colour (0xfff6f4ea))); g.setGradientFill (metal); g.fillPath (bat); g.setColour (ink); g.strokePath (bat, juce::PathStrokeType (1.3f * s));
        g.setColour (dim (cream)); g.setFont (sansBold (15.5f * s)); g.drawText (b.getButtonText(), r.withTop (r.getBottom() - 19 * s), juce::Justification::centred, false);
        if (b.hasKeyboardFocus (true)) { g.setColour (honey); g.drawRoundedRectangle (r.reduced (1.0f), 4 * s, 1.5f * s); }
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (cream); g.fillRoundedRectangle (r, 4.0f * scale); g.setColour (ink); g.drawRoundedRectangle (r, 4.0f * scale, 1.8f * scale);
        juce::Path p; const float x = (float) w - 14.0f * scale, y = (float) h * 0.5f, s = 4.5f * scale;
        p.addTriangle (x - s, y - s * 0.6f, x + s, y - s * 0.6f, x, y + s * 0.8f); g.setColour (red); g.fillPath (p);
    }

    // a round flight instrument
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat(); const auto c = area.getCentre(); const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 1.5f * scale, ang = a0 + pos * (a1 - a0); const bool on = s.isEnabled(), big = R > 38 * scale;
        const auto& set = s.getProperties(); const int marks = (int) set.getWithDefault ("marks", 10), first = (int) set.getWithDefault ("first", 0); const bool numbers = (bool) set.getWithDefault ("numbers", true); const juce::Colour ground = (bool) set.getWithDefault ("onPlate", false) ? face : juce::Colour (0xffaaa598); const auto dim = [on, ground] (juce::Colour k) { return on ? k : k.interpolatedWith (ground, 0.62f); };
        const auto disc = [&] (float r, juce::Colour k, float dy = 0) { g.setColour (k); g.fillEllipse (c.x - r, c.y - r + dy, r * 2, r * 2); };
        disc (R, juce::Colours::black.withAlpha (on ? 0.35f : 0.12f), 2.5f * scale); disc (R, dim (ink));
        g.setGradientFill ({ dim (juce::Colour (0xfff4f2e8)), c.x - R * 0.5f, c.y - R, dim (juce::Colour (0xff4d504e)), c.x + R * 0.5f, c.y + R, false }); g.fillEllipse (c.x - R * 0.965f, c.y - R * 0.965f, R * 1.93f, R * 1.93f);
        g.setGradientFill ({ dim (juce::Colour (0xff3d403e)), c.x - R * 0.5f, c.y - R, dim (juce::Colour (0xffd9d7cc)), c.x + R * 0.5f, c.y + R, false }); g.fillEllipse (c.x - R * 0.885f, c.y - R * 0.885f, R * 1.77f, R * 1.77f);
        const float f = R * 0.845f; g.setGradientFill ({ dim (juce::Colour (0xff2b2824)), c.x, c.y - f, dim (juce::Colour (0xff0f0d0b)), c.x, c.y + f, false }); g.fillEllipse (c.x - f, c.y - f, f * 2, f * 2);
        { juce::Path arc; arc.addCentredArc (c.x, c.y, f * 0.93f, f * 0.93f, 0, a0, ang, true); g.setColour (dim (honey)); g.strokePath (arc, juce::PathStrokeType (f * 0.075f)); }                       // the part already travelled
        g.setFont (sansBold (big ? R * 0.31f : R * 0.40f));
        for (int i = 0; i <= marks; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) marks; g.setColour (dim (cream)); g.drawLine ({ c.getPointOnCircumference (f * 0.80f, a), c.getPointOnCircumference (f * 0.96f, a) }, (big ? 1.8f : 1.4f) * scale);
            if (numbers) g.drawText (juce::String (first + i), juce::Rectangle<float> (R * 0.5f, R * 0.34f).withCentre (c.getPointOnCircumference (f * 0.625f, a)), juce::Justification::centred, false);
        }
        juce::Path needle; needle.startNewSubPath (-f * 0.055f, f * 0.24f); needle.lineTo (-f * 0.045f, -f * 0.55f); needle.lineTo (0, -f * 0.90f); needle.lineTo (f * 0.045f, -f * 0.55f); needle.lineTo (f * 0.055f, f * 0.24f); needle.closeSubPath(); needle.applyTransform (juce::AffineTransform::rotation (ang).translated (c));
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillPath (needle, juce::AffineTransform::translation (1.5f * scale, 2.5f * scale)); g.setColour (dim (honey)); g.fillPath (needle); g.setColour (dim (ink)); g.strokePath (needle, juce::PathStrokeType (0.8f * scale));
        disc (f * 0.17f, dim (ink)); g.setGradientFill ({ dim (juce::Colour (0xffe9e6da)), c.x, c.y - f * 0.14f, dim (juce::Colour (0xff6a6c68)), c.x, c.y + f * 0.14f, false }); g.fillEllipse (c.x - f * 0.13f, c.y - f * 0.13f, f * 0.26f, f * 0.26f);
        { juce::Graphics::ScopedSaveState save (g); juce::Path cut; cut.addEllipse (c.x - f, c.y - f, f * 2, f * 2); g.reduceClipRegion (cut); g.setColour (juce::Colours::white.withAlpha (on ? 0.07f : 0.03f)); g.fillEllipse (c.x - f * 1.15f, c.y - f * 1.75f, f * 2.0f, f * 1.7f); }        // the glass
        if (s.hasKeyboardFocus (true)) { g.setColour (red); g.drawEllipse (c.x - R, c.y - R, R * 2, R * 2, 2.0f * scale); }
    }
    int getSliderThumbRadius (juce::Slider&) override { return 0; }
};
}
