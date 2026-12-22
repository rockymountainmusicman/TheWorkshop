#pragma once
#include <SandPlateData.h>
#include <juce_gui_basics/juce_gui_basics.h>

// Ink on misty gray, like a hand-tinted engraving. Knobs are shaded with drawn lines.
namespace look
{
const juce::Colour mist { 0xffc9cdc9 }, pale { 0xffdfe2dd }, ink { 0xff1c1f20 }, spark { 0xff1d3fd0 }, copper { 0xffb9693f }, iron { 0xff6d7a7e };

inline juce::Font serif (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (SandPlateData::OldStandardBold_ttf, SandPlateData::OldStandardBold_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
inline juce::Font sans (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (SandPlateData::BarlowMedium_ttf, SandPlateData::BarlowMedium_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
inline juce::Font sansBold (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (SandPlateData::BarlowSemiBold_ttf, SandPlateData::BarlowSemiBold_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }

class Engraved : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    Engraved()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, mist);
        setColour (ComboBox::backgroundColourId, pale); setColour (ComboBox::outlineColourId, ink); setColour (ComboBox::textColourId, ink); setColour (ComboBox::arrowColourId, ink);
        setColour (PopupMenu::backgroundColourId, pale); setColour (PopupMenu::textColourId, ink); setColour (PopupMenu::headerTextColourId, ink.withAlpha (0.7f));
        setColour (PopupMenu::highlightedBackgroundColourId, ink); setColour (PopupMenu::highlightedTextColourId, pale);
        setColour (TextButton::buttonColourId, pale); setColour (TextButton::buttonOnColourId, ink); setColour (TextButton::textColourOffId, ink); setColour (TextButton::textColourOnId, pale);
        setColour (Label::textColourId, ink);
        setColour (Slider::textBoxTextColourId, ink); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack); setColour (Slider::textBoxHighlightColourId, spark.withAlpha (0.3f));
        setColour (Slider::rotarySliderFillColourId, spark);
        setColour (TextEditor::textColourId, ink); setColour (TextEditor::backgroundColourId, Colours::white.withAlpha (0.6f)); setColour (TextEditor::outlineColourId, ink); setColour (TextEditor::focusedOutlineColourId, spark); setColour (TextEditor::highlightColourId, spark.withAlpha (0.3f)); setColour (TextEditor::highlightedTextColourId, ink); setColour (CaretComponent::caretColourId, ink);
        setColour (AlertWindow::backgroundColourId, pale); setColour (AlertWindow::textColourId, ink); setColour (AlertWindow::outlineColourId, ink);
        setColour (TooltipWindow::backgroundColourId, ink); setColour (TooltipWindow::textColourId, pale); setColour (TooltipWindow::outlineColourId, ink);
        setDefaultSansSerifTypeface (sans (15.0f).getTypefacePtr());
    }

    juce::Font getLabelFont (juce::Label&) override { return sans (15.0f * scale); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return sans (15.0f * scale); }
    juce::Font getPopupMenuFont() override { return sans (16.0f * scale); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return sans (14.5f * scale); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (0.75f);
        const bool on = b.getToggleState();
        g.setColour (on ? ink : pale.darker (down ? 0.2f : over ? 0.08f : 0.0f)); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (ink.withAlpha (b.isEnabled() ? 1.0f : 0.35f)); g.drawRoundedRectangle (r, 3.0f, 1.3f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.75f);
        g.setColour (pale); g.fillRoundedRectangle (r, 3.0f); g.setColour (ink); g.drawRoundedRectangle (r, 3.0f, 1.3f);
        juce::Path p; const float x = (float) w - 14.0f * scale, y = (float) h * 0.5f, s = 4.0f * scale;
        p.addTriangle (x - s, y - s * 0.6f, x + s, y - s * 0.6f, x, y + s * 0.8f); g.fillPath (p);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat(); const auto c = area.getCentre();
        const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 1.0f, body = R * 0.72f, ang = a0 + pos * (a1 - a0);
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
        for (int i = 0; i <= 30; ++i)
        {
            const float t = (float) i / 30.0f, a = a0 + t * (a1 - a0); const bool lit = t <= pos + 0.001f, big = i % 5 == 0;
            g.setColour (lit ? accent : ink.withAlpha (0.55f));
            g.drawLine ({ c.getPointOnCircumference (R * (big ? 0.82f : 0.87f), a), c.getPointOnCircumference (R, a) }, (lit ? 1.9f : 1.0f) * scale);
        }
        juce::Path disc; disc.addEllipse (c.x - body, c.y - body, body * 2, body * 2);
        g.setColour (juce::Colour (0xffeceee9)); g.fillPath (disc);
        {   // shade from the lower right, the line getting heavier with the shadow
            juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (disc); g.setColour (ink);
            const float step = 3.1f * scale;
            for (float d = -body; d < body; d += step)
            {
                const float half = std::sqrt (juce::jmax (0.0f, body * body - d * d)), shade = juce::jlimit (0.0f, 1.0f, 0.25f + 0.75f * d / body);
                juce::Path l; const auto p0 = c + juce::Point<float> (d - half, d + half) * 0.7071f, p1 = c + juce::Point<float> (d + half, d - half) * 0.7071f;
                l.startNewSubPath (p0); l.lineTo (p1); if (shade > 0.02f) g.strokePath (l, juce::PathStrokeType (step * 0.62f * shade * shade + 0.12f));
            }
        }
        const float cap = body * 0.66f;
        g.setColour (juce::Colour (0xffeceee9)); g.fillEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2);
        g.setColour (ink); g.drawEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2, 1.0f); g.strokePath (disc, juce::PathStrokeType (1.6f * scale));
        g.drawLine ({ c.getPointOnCircumference (cap * 0.2f, ang), c.getPointOnCircumference (body * 0.97f, ang) }, 3.0f * scale);
        if (s.hasKeyboardFocus (true)) { g.setColour (spark); g.drawRect (area, 1.5f); }
    }
};
}
