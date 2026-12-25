#pragma once

// The Steward's face, after its icon: a painted steel meter cabinet on a wooden shelf, in front of sea green striped
// wallpaper. Everything is drawn in code in an engraved 1930s and '40s style: ink lines and hatching, with yellow only
// where something is lit.
#include <juce_gui_basics/juce_gui_basics.h>
#include "StewardFonts.h"

namespace steward
{
namespace colour
{
const juce::Colour ink (0xff1e2126), paper (0xffe9e6dc), ivory (0xfff0e3bd), steel (0xffbfc4c2), mint (0xffa9c1b3),
                   light (0xffeebe52), wood (0xffb2968a), hot (0xffb8432f);
}

struct Fonts
{
    juce::Typeface::Ptr title, caps, label;
    Fonts()
    {
        using namespace fontdata;
        title = juce::Typeface::createSystemTypefaceFor (abril, sizeof abril);
        caps  = juce::Typeface::createSystemTypefaceFor (spectral, sizeof spectral);
        label = juce::Typeface::createSystemTypefaceFor (barlow, sizeof barlow);
    }
    juce::Font titleFont (float h) const { return juce::Font (juce::FontOptions (title).withHeight (h)); }
    juce::Font capsFont  (float h) const { return juce::Font (juce::FontOptions (caps).withHeight (h)); }
    juce::Font labelFont (float h) const { return juce::Font (juce::FontOptions (label).withHeight (h)); }
};
using SharedFonts = juce::SharedResourcePointer<Fonts>;

// ---------------------------------------------------------------- engraving
using P = juce::Point<float>;
inline P turned (P c, float angle, float r) { return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r }; }

// a hand-cut line: thick in the middle and pointed at the ends
inline void cutLine (juce::Graphics& g, P a, P b, float w)
{
    const auto d = b - a;
    const float len = std::max (0.01f, d.getDistanceFromOrigin());
    const P n (-d.y / len * w * 0.5f, d.x / len * w * 0.5f), mid = a + d * 0.5f;
    juce::Path p;
    p.startNewSubPath (a);
    p.quadraticTo (mid + n * 2.0f, b);
    p.quadraticTo (mid - n * 2.0f, a);
    p.closeSubPath();
    g.fillPath (p);
}

// a jewel lamp in an ink bezel
inline void drawLamp (juce::Graphics& g, P c, float r, bool on, juce::Colour lit)
{
    const auto box = juce::Rectangle<float> (r * 2, r * 2).withCentre (c);
    if (on)
    {
        g.setGradientFill (juce::ColourGradient (lit.withAlpha (0.6f), c, lit.withAlpha (0.0f), c.translated (r * 1.7f, 0), true));
        g.fillEllipse (box.expanded (r * 0.7f));
    }
    g.setColour (on ? lit : colour::ink.interpolatedWith (colour::paper, 0.22f));
    g.fillEllipse (box);
    g.setColour (colour::ink);
    g.drawEllipse (box, 2.2f);
    if (on)
    {
        juce::Path shine;
        shine.addCentredArc (c.x, c.y, r * 0.55f, r * 0.55f, 0, -1.3f, -0.2f, true);
        g.setColour (colour::paper);
        g.strokePath (shine, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

inline void drawScrew (juce::Graphics& g, P c, float r, float angle)
{
    g.setColour (colour::paper); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
    g.setColour (colour::ink);   g.drawEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c), 1.4f);
    g.drawLine ({ turned (c, angle, r * 0.8f), turned (c, angle, -r * 0.8f) }, 1.6f);
}

// a picture that is drawn once for each window size, so the meters can move without redrawing what never changes
class Still
{
public:
    template <typename Draw>
    void paint (juce::Graphics& g, int w, int h, Draw&& draw)
    {
        const float s = juce::jlimit (0.25f, 8.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const int pw = juce::jmax (1, juce::roundToInt ((float) w * s)), ph = juce::jmax (1, juce::roundToInt ((float) h * s));
        if (image.getWidth() != pw || image.getHeight() != ph)
        {
            image = juce::Image (juce::Image::RGB, pw, ph, true);
            juce::Graphics ig (image);
            ig.addTransform (juce::AffineTransform::scale ((float) pw / (float) w, (float) ph / (float) h));
            draw (ig);
        }
        g.drawImageTransformed (image, juce::AffineTransform::scale ((float) w / (float) pw, (float) h / (float) ph));
    }
private:
    juce::Image image;
};

// ---------------------------------------------------------------- the look of the standard controls
class Look final : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        using namespace colour;
        const auto clear = juce::Colours::transparentBlack;
        setDefaultSansSerifTypeface (fonts->label);
        setColour (juce::ComboBox::backgroundColourId, paper);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::outlineColourId, ink);
        setColour (juce::ComboBox::arrowColourId, ink);
        setColour (juce::TextButton::buttonColourId, paper);
        setColour (juce::TextButton::textColourOffId, ink);
        setColour (juce::TextButton::textColourOnId, ink);
        setColour (juce::ToggleButton::textColourId, ink);
        setColour (juce::Label::textColourId, ink);
        setColour (juce::Slider::textBoxTextColourId, ink);
        setColour (juce::Slider::textBoxOutlineColourId, clear);
        setColour (juce::Slider::textBoxBackgroundColourId, clear);
        setColour (juce::Slider::textBoxHighlightColourId, light);
        setColour (juce::PopupMenu::backgroundColourId, paper);
        setColour (juce::PopupMenu::textColourId, ink);
        setColour (juce::PopupMenu::headerTextColourId, ink.withAlpha (0.6f));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, ink);
        setColour (juce::PopupMenu::highlightedTextColourId, paper);
        setColour (juce::TooltipWindow::backgroundColourId, ink);
        setColour (juce::TooltipWindow::textColourId, paper);
        setColour (juce::AlertWindow::backgroundColourId, paper);
        setColour (juce::AlertWindow::textColourId, ink);
        setColour (juce::AlertWindow::outlineColourId, ink);
        setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
        setColour (juce::TextEditor::textColourId, ink);
        setColour (juce::TextEditor::outlineColourId, ink);
        setColour (juce::TextEditor::focusedOutlineColourId, ink);
        setColour (juce::TextEditor::highlightColourId, light);
        setColour (juce::TextEditor::highlightedTextColourId, ink);
        setColour (juce::CaretComponent::caretColourId, ink);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return fonts->labelFont (17.0f); }
    juce::Font getPopupMenuFont() override                { return fonts->labelFont (17.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return fonts->labelFont (17.0f); }
    juce::Font getLabelFont (juce::Label& l) override
    {
        return dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr ? fonts->labelFont (17.0f)
                                                                               : LookAndFeel_V4::getLabelFont (l);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (down ? colour::light : over ? c.brighter (0.5f) : c);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (colour::ink.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawRoundedRectangle (r, 4.0f, b.hasKeyboardFocus (false) ? 2.4f : 1.5f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (colour::ink);
        g.drawRoundedRectangle (r, 4.0f, box.hasKeyboardFocus (false) ? 2.4f : 1.5f);
        const float x = (float) w - 16.0f, y = (float) h * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath (x - 5.5f, y - 2.5f); arrow.lineTo (x, y + 2.5f); arrow.lineTo (x + 5.5f, y - 2.5f);
        g.strokePath (arrow, juce::PathStrokeType (2.2f));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const float h = (float) b.getHeight(), r = 8.5f;
        drawLamp (g, { r + 5.0f, h * 0.5f }, r, b.getToggleState(), colour::light);
        g.setColour (colour::ink);
        g.setFont (fonts->titleFont (15.5f));
        const auto text = juce::Rectangle<float> (r * 2 + 13.0f, 0, (float) b.getWidth() - r * 2 - 13.0f, h);
        g.drawText (b.getButtonText(), text, juce::Justification::centredLeft, false);
        if (over || b.hasKeyboardFocus (false))
            g.fillRect (text.getX(), h * 0.5f + 9.0f,
                        juce::GlyphArrangement::getStringWidth (fonts->titleFont (15.5f), b.getButtonText()), 1.3f);
    }

    // a scalloped knob with a turned cap; the light stays at the upper left as it turns
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float startAngle, float endAngle,
                           juce::Slider& s) override
    {
        const P c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
        const float r = juce::jmin ((float) w, (float) h) * 0.5f - 11.0f, angle = startAngle + pos * (endAngle - startAngle);

        g.setColour (colour::ink);
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (endAngle - startAngle) * (float) i / 10.0f;
            const bool major = i % 5 == 0;
            g.drawLine ({ turned (c, a, r + 4.0f), turned (c, a, r + (major ? 10.0f : 7.5f)) }, major ? 2.2f : 1.2f);
        }

        juce::Path body;
        const int lobes = 12;
        for (int i = 0; i < lobes * 8; ++i)
        {
            const float t = juce::MathConstants<float>::twoPi * (float) i / (float) (lobes * 8);
            const auto pt = turned (c, t + angle, r * (0.96f + 0.04f * std::cos (t * (float) lobes)));
            if (i == 0) body.startNewSubPath (pt); else body.lineTo (pt);
        }
        body.closeSubPath();
        g.fillPath (body, juce::AffineTransform::translation (r * 0.05f, r * 0.09f));
        g.setColour (colour::paper);
        g.fillPath (body);
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (body);
            g.setColour (colour::ink);
            const float gap = juce::jmax (1.9f, r * 0.085f);
            for (float d = -r; d < r; d += gap)      // hatching: heavier towards the lower right
            {
                const float half = std::sqrt (juce::jmax (0.0f, r * r - d * d)), low = (d / r + 1) * 0.5f;
                cutLine (g, { c.x + half * (0.75f - 1.6f * low), c.y + d }, { c.x + half * 1.05f, c.y + d + r * 0.05f },
                         gap * (0.3f + low * 0.7f));
            }
        }
        g.setColour (colour::ink);
        g.strokePath (body, juce::PathStrokeType (2.0f));

        const float cap = r * 0.62f;
        const auto capBox = [&] (float q) { return juce::Rectangle<float> (q * 2, q * 2).withCentre (c); };
        g.setColour (colour::paper); g.fillEllipse (capBox (cap));
        g.setColour (colour::ink);   g.drawEllipse (capBox (cap), 1.8f);
        for (float k : { 0.78f, 0.56f, 0.34f }) g.drawEllipse (capBox (cap * k), 0.8f);

        juce::Path pointer;
        const float pw = juce::jmax (4.0f, r * 0.13f);
        pointer.addRoundedRectangle (-pw * 0.5f, -r * 0.95f, pw, r * 0.75f, pw * 0.5f);
        pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (c.x, c.y));
        g.strokePath (pointer, juce::PathStrokeType (3.4f));
        g.setColour (colour::light);
        g.fillPath (pointer);
        if (s.hasKeyboardFocus (false)) { g.setColour (colour::ink); g.drawEllipse (capBox (r + 2.5f), 1.2f); }
    }

    SharedFonts fonts;
};

// ---------------------------------------------------------------- the scene behind the controls
inline void drawScene (juce::Graphics& g, const Fonts& f, juce::Rectangle<float> cabinet, float w, float h)
{
    using namespace colour;
    juce::Random rnd (1938);
    auto jitter = [&] (float amount) { return (rnd.nextFloat() - 0.5f) * 2.0f * amount; };
    const float rail = cabinet.getY() - 13.0f, shelf = cabinet.getBottom(), shelfH = 17.0f;

    // wallpaper, with a plain band above the picture rail for the name
    g.setColour (mint); g.fillAll();
    g.setColour (ink);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (0, (int) rail, (int) w, (int) (h - rail));
        for (float x = 3.0f; x < w; x += 6.0f)
            cutLine (g, { x + jitter (0.6f), rail - 120.0f }, { x + jitter (0.6f), shelf + 120.0f }, 2.1f + jitter (0.5f));
    }
    g.fillRect (0.0f, rail - 1.0f, w, 2.4f);
    g.fillRect (0.0f, rail - 4.5f, w, 1.0f);

    // the cabinet, lit from the upper left
    g.fillRoundedRectangle (cabinet.expanded (3.0f).translated (3.0f, 0.0f), 9.0f);
    g.fillRoundedRectangle (cabinet.expanded (3.0f), 9.0f);
    g.setColour (steel);
    g.fillRoundedRectangle (cabinet, 6.0f);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (cabinet.toNearestInt());
        g.setColour (ink.withAlpha (0.10f));
        for (int i = 0; i < 260; ++i)               // brushed paint
        {
            const float x = cabinet.getX() + rnd.nextFloat() * cabinet.getWidth(), y = cabinet.getY() + rnd.nextFloat() * cabinet.getHeight();
            cutLine (g, { x, y }, { x + 14.0f + rnd.nextFloat() * 60.0f, y + jitter (0.8f) }, 0.9f);
        }
        g.setColour (ink);
        for (float y = cabinet.getY() + 22.0f; y < cabinet.getBottom() - 20.0f; y += 5.0f)      // the shaded side
            cutLine (g, { cabinet.getRight() - 9.0f + jitter (2.5f), y }, { cabinet.getRight() + 5.0f, y + jitter (0.4f) }, 2.0f);
    }
    for (auto c : { cabinet.getTopLeft().translated (9, 9), cabinet.getTopRight().translated (-9, 9),
                    cabinet.getBottomLeft().translated (9, -9), cabinet.getBottomRight().translated (-9, -9) })
        drawScrew (g, c, 4.2f, rnd.nextFloat() * 3.0f);

    // the shelf and the dark below it
    g.setColour (ink);  g.fillRect (0.0f, shelf, w, h - shelf);
    g.setColour (wood); g.fillRect (0.0f, shelf + 2.5f, w, shelfH - 4.0f);
    g.setColour (ink);
    for (int row = 0; row < 3; ++row)
        for (float x = -40.0f * rnd.nextFloat(); x < w;)
        {
            const float len = 60.0f + rnd.nextFloat() * 170.0f, y = shelf + 5.5f + 4.0f * (float) row;
            cutLine (g, { x, y + jitter (0.6f) }, { x + len, y + jitter (0.6f) }, 1.0f + rnd.nextFloat() * 1.2f);
            x += len + 8.0f + rnd.nextFloat() * 40.0f;
        }

    g.setColour (ink);
    g.setFont (f.titleFont (32.0f));
    g.drawText ("The Steward", juce::Rectangle<float> (20, 5, 270, 42), juce::Justification::centredLeft, false);

    // foot: what it does, and the maker
    const float mid = (shelf + shelfH + h) * 0.5f;
    g.setColour (paper);
    g.setFont (f.capsFont (14.0f));
    g.drawText ("Automatic Level and Limiter", juce::Rectangle<float> (22, mid - 10, 300, 20), juce::Justification::centredLeft, false);

    const juce::Rectangle<float> mark (w - 137.0f, mid - 11.0f, 22.0f, 22.0f);
    g.fillRoundedRectangle (mark, 4.0f);
    juce::Path u;
    u.startNewSubPath (mark.getX() + 6.5f, mark.getY() + 4.5f);
    u.lineTo (mark.getX() + 6.5f, mark.getY() + 12.0f);
    u.addCentredArc (mark.getCentreX(), mark.getY() + 12.0f, 4.5f, 4.5f, 0, -juce::MathConstants<float>::halfPi, -juce::MathConstants<float>::halfPi * 3.0f, false);
    u.lineTo (mark.getX() + 15.5f, mark.getY() + 4.5f);
    g.setColour (ink);
    g.strokePath (u, juce::PathStrokeType (3.6f));
    g.setColour (paper);
    g.setFont (f.titleFont (16.0f));
    g.drawText ("Umberfield", juce::Rectangle<float> (mark.getRight() + 7, mid - 11, 100, 22), juce::Justification::centredLeft, false);
}
}
