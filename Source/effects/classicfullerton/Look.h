#pragma once
#include <FullertonData.h>
#include <juce_gui_basics/juce_gui_basics.h>

// A 1940s orange crate from Fullerton, California: a printed label on top, the wooden crate below, and halved oranges for knobs.
namespace classicfullertonlook
{
const juce::Colour ink { 0xff1d1a1c }, cream { 0xfff6e7c4 }, wood { 0xffd2a468 }, orange { 0xffee7f1a }, flesh { 0xfff9ab3f }, red { 0xffb5301f }, leaf { 0xff2f6b3a }, blue { 0xff17456b }, sun { 0xfff6c64a };

#define UMBERFIELD_FONT(fn, res) inline juce::Font fn (float h) { static auto t = juce::Typeface::createSystemTypefaceFor (FullertonData::res, FullertonData::res##Size); return juce::Font (juce::FontOptions (t).withHeight (h)); }
UMBERFIELD_FONT (script, Yellowtail_ttf)
UMBERFIELD_FONT (poster, AbrilFatface_ttf)
UMBERFIELD_FONT (sans, BarlowMedium_ttf)
UMBERFIELD_FONT (sansBold, BarlowSemiBold_ttf)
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

class CrateLook : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    CrateLook()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, wood);
        setColour (ComboBox::backgroundColourId, cream); setColour (ComboBox::outlineColourId, ink); setColour (ComboBox::textColourId, ink); setColour (ComboBox::arrowColourId, ink);
        setColour (PopupMenu::backgroundColourId, cream); setColour (PopupMenu::textColourId, ink); setColour (PopupMenu::headerTextColourId, ink.withAlpha (0.7f));
        setColour (PopupMenu::highlightedBackgroundColourId, ink); setColour (PopupMenu::highlightedTextColourId, cream);
        setColour (TextButton::buttonColourId, cream); setColour (TextButton::buttonOnColourId, red); setColour (TextButton::textColourOffId, ink); setColour (TextButton::textColourOnId, cream);
        setColour (Label::textColourId, ink);
        setColour (Slider::textBoxTextColourId, ink); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack); setColour (Slider::textBoxHighlightColourId, orange.withAlpha (0.4f));
        setColour (TextEditor::textColourId, ink); setColour (TextEditor::backgroundColourId, cream); setColour (TextEditor::outlineColourId, ink); setColour (TextEditor::focusedOutlineColourId, red); setColour (TextEditor::highlightColourId, orange.withAlpha (0.4f)); setColour (TextEditor::highlightedTextColourId, ink); setColour (CaretComponent::caretColourId, ink);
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
        g.setColour (b.getToggleState() ? red : cream.darker (down ? 0.2f : over ? 0.08f : 0.0f)); g.fillRoundedRectangle (r, 4.0f * scale);
        g.setColour (ink.withAlpha (b.isEnabled() ? 1.0f : 0.4f)); g.drawRoundedRectangle (r, 4.0f * scale, 1.6f * scale);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (cream); g.fillRoundedRectangle (r, 4.0f * scale); g.setColour (ink); g.drawRoundedRectangle (r, 4.0f * scale, 1.6f * scale);
        juce::Path p; const float x = (float) w - 14.0f * scale, y = (float) h * 0.5f, s = 4.5f * scale;
        p.addTriangle (x - s, y - s * 0.6f, x + s, y - s * 0.6f, x, y + s * 0.8f); g.fillPath (p);
    }

    // half an orange: it turns with the knob, and the dark slice points at the number
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat(); const auto c = area.getCentre();
        const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, body = R * 0.71f, ang = a0 + pos * (a1 - a0); const bool on = s.isEnabled();
        const int marks = (int) s.getProperties().getWithDefault ("marks", 10); const bool numbers = marks == 10;
        g.setFont (sansBold (juce::jmax (9.5f * scale, R * 0.19f)));
        for (int i = 0; i <= marks; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) marks; g.setColour (ink);
            g.drawLine ({ c.getPointOnCircumference (body * 1.05f, a), c.getPointOnCircumference (body * 1.13f, a) }, 1.6f * scale);
            if (numbers) { const auto q = c.getPointOnCircumference (R * 0.915f, a); g.drawText (juce::String (i), juce::Rectangle<float> (R * 0.4f, R * 0.24f).withCentre (q), juce::Justification::centred, false); }
        }
        const auto grey = [on] (juce::Colour k) { return on ? k : k.withMultipliedSaturation (0.25f).interpolatedWith (wood, 0.35f); };
        g.setColour (ink.withAlpha (0.35f)); g.fillEllipse (c.x - body + 3 * scale, c.y - body + 5 * scale, body * 2, body * 2);
        juce::Path disc; disc.addEllipse (c.x - body, c.y - body, body * 2, body * 2); g.setColour (grey (orange)); g.fillPath (disc);
        hatch (g, disc, ink, 3.6f * scale, 0.35f, 1.0f, on ? 0.6f : 0.25f);
        const float pith = body * 0.84f, in = body * 0.77f;
        g.setColour (cream); g.fillEllipse (c.x - pith, c.y - pith, pith * 2, pith * 2); g.setColour (ink); g.drawEllipse (c.x - pith, c.y - pith, pith * 2, pith * 2, 1.0f * scale);
        for (int i = 0; i < 10; ++i)
        {
            const float mid = ang + juce::MathConstants<float>::twoPi * (float) i / 10.0f; const bool point = i == 0;
            juce::Path seg; const auto l = c.getPointOnCircumference (in * 0.94f, mid - 0.26f), r = c.getPointOnCircumference (in * 0.94f, mid + 0.26f);
            seg.startNewSubPath (c.getPointOnCircumference (in * 0.16f, mid)); seg.lineTo (l); seg.cubicTo (c.getPointOnCircumference (in * 1.04f, mid - 0.2f), c.getPointOnCircumference (in * 1.04f, mid + 0.2f), r); seg.closeSubPath();
            const juce::PathStrokeType soft (in * 0.035f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour (point ? (on ? ink : ink.withAlpha (0.55f)) : grey (i % 2 ? flesh : flesh.interpolatedWith (orange, 0.35f))); g.fillPath (seg); g.strokePath (seg, soft);
        }
        g.setColour (ink); g.strokePath (disc, juce::PathStrokeType (2.2f * scale));
        g.drawLine ({ c.getPointOnCircumference (in * 0.9f, ang), c.getPointOnCircumference (body, ang) }, 4.5f * scale);
        if (s.hasKeyboardFocus (true)) { g.setColour (red); g.drawRoundedRectangle (area.reduced (1.0f), 4.0f, 1.5f); }
    }
};
}
