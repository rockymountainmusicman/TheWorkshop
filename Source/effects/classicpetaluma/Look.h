#pragma once
#include <PetalumaData.h>
#include <juce_gui_basics/juce_gui_basics.h>

// The front of a 1940s jukebox: typed title strips, ivory selector keys, Bakelite knobs with chrome caps, and bubble tubes for the equalizer.
namespace classicpetalumalook
{
const juce::Colour night { 0xff1a0e0d }, ivory { 0xfff6e9c8 }, card { 0xfff7eed6 }, amber { 0xffff9a32 }, red { 0xffc9301f }, mint { 0xff7ff0c4 };

#define UMBERFIELD_FONT(fn, res) inline juce::Font fn (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (PetalumaData::res, PetalumaData::res##Size); return juce::Font (juce::FontOptions (t).withHeight (h)); }
UMBERFIELD_FONT (typed, SpecialElite_ttf)
UMBERFIELD_FONT (sans, JosefinSansSemiBold_ttf)
UMBERFIELD_FONT (sansBold, JosefinSansBold_ttf)
#undef UMBERFIELD_FONT

class JukeLook : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    JukeLook()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, night);
        setColour (ComboBox::backgroundColourId, card); setColour (ComboBox::outlineColourId, night); setColour (ComboBox::textColourId, night); setColour (ComboBox::arrowColourId, red);
        setColour (PopupMenu::backgroundColourId, card); setColour (PopupMenu::textColourId, night); setColour (PopupMenu::headerTextColourId, red); setColour (PopupMenu::highlightedBackgroundColourId, red); setColour (PopupMenu::highlightedTextColourId, card);
        setColour (TextButton::textColourOffId, night); setColour (TextButton::textColourOnId, night); setColour (Label::textColourId, ivory);
        setColour (Slider::textBoxTextColourId, ivory); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack); setColour (Slider::textBoxHighlightColourId, amber.withAlpha (0.4f));
        setColour (TextEditor::textColourId, night); setColour (TextEditor::backgroundColourId, card); setColour (TextEditor::outlineColourId, night); setColour (TextEditor::focusedOutlineColourId, red); setColour (TextEditor::highlightColourId, amber.withAlpha (0.5f)); setColour (TextEditor::highlightedTextColourId, night); setColour (CaretComponent::caretColourId, red);
        setColour (AlertWindow::backgroundColourId, card); setColour (AlertWindow::textColourId, night); setColour (AlertWindow::outlineColourId, red);
        setColour (TooltipWindow::backgroundColourId, card); setColour (TooltipWindow::textColourId, night); setColour (TooltipWindow::outlineColourId, red);
        setDefaultSansSerifTypeface (sans (15.0f).getTypefacePtr());
    }

    juce::Font getLabelFont (juce::Label&) override { return sansBold (16.0f * scale); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return typed (15.5f * scale); }
    juce::Font getPopupMenuFont() override { return sans (16.0f * scale); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return sansBold (15.0f * scale); }

    // the ivory selector keys: they light up amber from behind
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f * scale); const bool on = b.getToggleState(), live = b.isEnabled(); const float round = 5.0f * scale;
        g.setColour (night); g.fillRoundedRectangle (r.expanded (1.0f * scale), round); const juce::Colour a (on ? 0xffffd873 : 0xfff6ebcf), c (on ? 0xffe8842a : 0xffcdbb93); const float dark = (live ? 0.0f : 0.55f) + (down ? 0.15f : over ? 0.05f : 0.0f);
        g.setGradientFill ({ a.darker (dark), 0, r.getY(), c.darker (dark), 0, r.getBottom(), false }); g.fillRoundedRectangle (r, round); g.setColour (juce::Colours::white.withAlpha (live ? 0.5f : 0.15f)); g.drawLine (r.getX() + round, r.getY() + 1.5f * scale, r.getRight() - round, r.getY() + 1.5f * scale, 1.2f * scale);
        if (b.hasKeyboardFocus (true)) { g.setColour (mint); g.drawRoundedRectangle (r, round, 1.6f * scale); }
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setColour (night.withAlpha (b.isEnabled() ? 1.0f : 0.75f)); g.setFont (getTextButtonFont (b, 0)); g.drawFittedText (b.getButtonText(), b.getLocalBounds().translated (0, juce::roundToInt (scale)), juce::Justification::centred, 1);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (card); g.fillRoundedRectangle (r, 4.0f * scale); g.setColour (red); g.drawRoundedRectangle (r, 4.0f * scale, 1.8f * scale);
        juce::Path p; const float x = (float) w - 14.0f * scale, y = (float) h * 0.5f, s = 4.5f * scale;
        p.addTriangle (x - s, y - s * 0.6f, x + s, y - s * 0.6f, x, y + s * 0.8f); g.fillPath (p);
    }

    // a fluted Bakelite knob with a chrome cap
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat(); const auto c = area.getCentre(); const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, ring = R * 0.68f, ang = a0 + pos * (a1 - a0); const bool on = s.isEnabled();
        const int marks = (int) s.getProperties().getWithDefault ("marks", 10); const bool numbers = marks == 10; const auto dim = [on] (juce::Colour k) { return on ? k : k.interpolatedWith (night, 0.68f); };
        g.setFont (sansBold (juce::jmax (11.0f * scale, R * 0.24f)));
        for (int i = 0; i <= marks; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) marks; const bool lit = on && (float) i / (float) marks <= pos + 0.001f; const auto q = c.getPointOnCircumference (ring * 1.15f, a); const float d = 2.0f * scale;
            if (lit) { g.setColour (amber.withAlpha (0.28f)); g.fillEllipse (q.x - d * 2.2f, q.y - d * 2.2f, d * 4.4f, d * 4.4f); }
            g.setColour (lit ? juce::Colour (0xffffd873) : juce::Colour (0xff6f4a35)); g.fillEllipse (q.x - d, q.y - d, d * 2, d * 2);
            if (numbers) { g.setColour (dim (ivory)); const auto t = c.getPointOnCircumference (R * 0.955f, a).translated (0, 1.5f * scale); g.drawText (juce::String (i), juce::Rectangle<float> (R * 0.4f, R * 0.26f).withCentre (t), juce::Justification::centred, false); }
        }
        const auto disc = [&] (float r, juce::Colour k, float dx = 0, float dy = 0) { g.setColour (k); g.fillEllipse (c.x - r + dx, c.y - r + dy, r * 2, r * 2); };
        disc (ring * 1.02f, juce::Colours::black.withAlpha (0.55f), 0, 4.0f * scale); disc (ring, juce::Colour (0xff0c0707));
        const float body = ring * 0.95f; g.setGradientFill ({ dim (juce::Colour (0xff8d2c22)), c.x - body * 0.6f, c.y - body, dim (juce::Colour (0xff33100f)), c.x + body * 0.6f, c.y + body, false }); g.fillEllipse (c.x - body, c.y - body, body * 2, body * 2);
        for (int i = 0; i < 30; ++i) { const float a = ang + juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / 30.0f; g.setColour (juce::Colour (0xff1a0808).withAlpha (0.8f)); g.drawLine ({ c.getPointOnCircumference (body * 0.74f, a), c.getPointOnCircumference (body * 0.98f, a) }, 1.6f * scale); g.setColour (dim (juce::Colour (0xffd77b62)).withAlpha (0.30f)); g.drawLine ({ c.getPointOnCircumference (body * 0.74f, a + 0.05f), c.getPointOnCircumference (body * 0.98f, a + 0.05f) }, 1.0f * scale); }
        const float cap = body * 0.70f; disc (cap * 1.05f, juce::Colour (0xff120808));
        {
            juce::Graphics::ScopedSaveState save (g); juce::Path cut; cut.addEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2); g.reduceClipRegion (cut);                                     // turned chrome: the shine stays put while the knob goes round
            for (int i = 0; i < 60; ++i) { const float t = juce::MathConstants<float>::twoPi * (float) i / 60.0f, b = 0.5f + 0.5f * std::cos (2.0f * (t - 0.7f)); juce::Path p; p.startNewSubPath (c); p.lineTo (c.getPointOnCircumference (cap * 1.1f, t)); p.lineTo (c.getPointOnCircumference (cap * 1.1f, t + 0.115f)); p.closeSubPath(); g.setColour (dim (juce::Colour (0xff63686c).interpolatedWith (juce::Colour (0xfff7f5ee), b * b))); g.fillPath (p); }
        }
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawEllipse (c.x - cap * 0.62f, c.y - cap * 0.62f, cap * 1.24f, cap * 1.24f, 1.0f * scale);
        { juce::Path hand; hand.addRoundedRectangle (-ring * 0.05f, -ring * 0.93f, ring * 0.10f, ring * 0.62f, ring * 0.05f); hand.applyTransform (juce::AffineTransform::rotation (ang).translated (c)); g.setColour (juce::Colour (0xff160909)); g.strokePath (hand, juce::PathStrokeType (2.4f * scale)); g.setColour (dim (juce::Colour (0xffff5a36))); g.fillPath (hand); }
        if (s.hasKeyboardFocus (true)) { g.setColour (mint); g.drawRoundedRectangle (area.reduced (1.0f), 4.0f, 1.5f); }
    }

    // an equalizer band as a bubble tube: the light stands as high as the slider, and the bubbles only rise that far
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const float half = 9.0f * scale, cx = (float) x + (float) w * 0.5f, top = (float) y - half * 0.4f, bottom = (float) (y + h) + half * 0.4f; const bool on = s.isEnabled(); const juce::Rectangle<float> tube (cx - half, top, half * 2, bottom - top);
        g.setColour (juce::Colour (0xff070405)); g.fillRoundedRectangle (tube.expanded (3 * scale), half + 3 * scale); g.setGradientFill ({ juce::Colour (0xff4a2c28), tube.getX(), 0, juce::Colour (0xff1c0f0f), tube.getRight(), 0, false }); g.fillRoundedRectangle (tube, half);
        const juce::Colour hue (tubes[(int) s.getProperties().getWithDefault ("tube", 0) % 5]), light = on ? hue : hue.withMultipliedSaturation (0.35f).darker (1.3f);
        {
            juce::Graphics::ScopedSaveState save (g); juce::Path cut; cut.addRoundedRectangle (tube, half); g.reduceClipRegion (cut); juce::ColourGradient fill (light.darker (0.5f), tube.getX(), 0, light.darker (0.7f), tube.getRight(), 0, false); fill.addColour (0.4, light.brighter (0.5f)); g.setGradientFill (fill); g.fillRect (juce::Rectangle<float> (tube.getX(), pos, half * 2, bottom - pos));
            const float t = (float) s.getProperties().getWithDefault ("time", 0.0f), run = bottom - pos; g.setColour (juce::Colours::white.withAlpha (on ? 0.75f : 0.2f));
            for (int i = 0; i < 9; ++i) { const float seed = (float) ((i * 37 + (int) s.getProperties().getWithDefault ("tube", 0) * 13) % 29) / 29.0f, up = std::fmod (t * (0.16f + 0.12f * seed) + seed * 3.1f, 1.0f), r = (1.4f + 1.9f * seed) * scale; const float by = bottom - up * run, bx = cx + half * 0.55f * std::sin (seed * 40.0f + up * 5.0f); if (by > pos + r) g.drawEllipse (bx - r, by - r, r * 2, r * 2, 1.1f * scale); }
            g.setColour (juce::Colours::white.withAlpha (0.28f)); g.fillRoundedRectangle (tube.getX() + half * 0.35f, top + half, half * 0.35f, bottom - top - half * 2, half * 0.2f);
        }
        const float mid = (float) y + (float) h * 0.5f; g.setColour (ivory.withAlpha (on ? 0.8f : 0.3f)); for (float side : { -1.0f, 1.0f }) g.drawLine (cx + side * (half + 5 * scale), mid, cx + side * (half + 10 * scale), mid, 1.4f * scale);
        const juce::Rectangle<float> ringR (cx - half - 5 * scale, pos - 5.5f * scale, half * 2 + 10 * scale, 11 * scale); g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (ringR.translated (0, 2 * scale), 3 * scale);
        juce::ColourGradient chrome (juce::Colour (0xfff7f5ee), 0, ringR.getY(), juce::Colour (0xff8a8f92), 0, ringR.getBottom(), false); chrome.addColour (0.5, juce::Colour (0xff565b5f)); chrome.addColour (0.62, juce::Colour (0xffd9d9d4)); g.setGradientFill (chrome); g.fillRoundedRectangle (ringR, 3 * scale); if (! on) { g.setColour (night.withAlpha (0.6f)); g.fillRoundedRectangle (ringR, 3 * scale); }
        if (s.hasKeyboardFocus (true)) { g.setColour (mint); g.drawRoundedRectangle (ringR.expanded (2 * scale), 4 * scale, 1.5f * scale); }
    }
    int getSliderThumbRadius (juce::Slider& s) override { return s.isRotary() ? 0 : juce::roundToInt (9 * scale); }
private:
    static constexpr juce::uint32 tubes[5] = { 0xffe5402a, 0xffff8a2a, 0xffffc53a, 0xff4fc78a, 0xff3fa7c9 };
};
}
