#pragma once

// The Workshop's own window: a 1930s workbench panel, after its engraving. Sea green paint in a wooden frame, steel plates,
// effects on wooden shelves with paper labels, cloth covered cables. Drawn in code, with yellow only where something is lit.
// The effects' panels keep their own looks (see WorkshopEditor::showEmbedded).
#include <juce_gui_basics/juce_gui_basics.h>
#include "effects/steward/StewardFonts.h"

namespace wslook
{
namespace colour
{
const juce::Colour ink (0xff1e2126), paper (0xffe9e6dc), ivory (0xfff0e3bd), steel (0xffbfc4c2), mint (0xffa9c1b3),
                   light (0xffeebe52), wood (0xffb2968a), hot (0xffb8432f), leaf (0xff5f8f74);
// the four lanes' cables: brick, cream, bottle green, slate
const juce::Colour lane[4] = { juce::Colour (0xffc7654a), juce::Colour (0xfff0e3bd), juce::Colour (0xff4f8a75), juce::Colour (0xff7d8894) };
}

struct Fonts
{
    juce::Typeface::Ptr title, caps, label;
    Fonts()
    {
        using namespace steward::fontdata;
        title = juce::Typeface::createSystemTypefaceFor (abril, sizeof abril);
        caps  = juce::Typeface::createSystemTypefaceFor (spectral, sizeof spectral);
        label = juce::Typeface::createSystemTypefaceFor (barlow, sizeof barlow);
    }
};

inline juce::Font titleFont (float h) { juce::SharedResourcePointer<Fonts> f; return juce::Font (juce::FontOptions (f->title).withHeight (h)); }
inline juce::Font capsFont  (float h) { juce::SharedResourcePointer<Fonts> f; return juce::Font (juce::FontOptions (f->caps).withHeight (h)); }
inline juce::Font labelFont (float h) { juce::SharedResourcePointer<Fonts> f; return juce::Font (juce::FontOptions (f->label).withHeight (h)); }

// ---------------------------------------------------------------- engraving
using P = juce::Point<float>;
using R = juce::Rectangle<float>;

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

inline void screw (juce::Graphics& g, P c, float r, float angle)
{
    const auto box = R (r * 2, r * 2).withCentre (c);
    const P d (std::sin (angle) * r * 0.8f, -std::cos (angle) * r * 0.8f);
    g.setColour (colour::paper); g.fillEllipse (box);
    g.setColour (colour::ink);   g.drawEllipse (box, 1.4f);
    g.drawLine ({ c + d, c - d }, 1.6f);
}

inline void lamp (juce::Graphics& g, P c, float r, bool on, juce::Colour lit)
{
    const auto box = R (r * 2, r * 2).withCentre (c);
    if (on)
    {
        g.setGradientFill (juce::ColourGradient (lit.withAlpha (0.6f), c, lit.withAlpha (0.0f), c.translated (r * 1.6f, 0), true));
        g.fillEllipse (box.expanded (r * 0.6f));
    }
    g.setColour (on ? lit : colour::ink.interpolatedWith (colour::paper, 0.22f));
    g.fillEllipse (box);
    g.setColour (colour::ink);
    g.drawEllipse (box, 1.8f);
    if (on)
    {
        juce::Path shine;
        shine.addCentredArc (c.x, c.y, r * 0.55f, r * 0.55f, 0, -1.3f, -0.2f, true);
        g.setColour (colour::paper);
        g.strokePath (shine, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

// a letter or number in an ink disc
inline void roundel (juce::Graphics& g, P c, float r, const juce::String& text, float size, juce::Colour disc = colour::ink)
{
    g.setColour (disc);
    g.fillEllipse (R (r * 2, r * 2).withCentre (c));
    g.setColour (colour::paper);
    g.setFont (titleFont (size));
    g.drawText (text, R (r * 2 + 4, r * 2).withCentre (c), juce::Justification::centred, false);
}

// upright ribs behind the shelves
inline void ribs (juce::Graphics& g, R r, float alpha, int seed)
{
    juce::Random rnd (seed);
    g.setColour (colour::ink.withAlpha (alpha));
    for (float x = r.getX() + 3.0f; x < r.getRight() - 1.0f; x += 5.0f)
        cutLine (g, { x + rnd.nextFloat() * 0.8f, r.getY() - r.getHeight() * 0.25f }, { x + rnd.nextFloat() * 0.8f, r.getBottom() + r.getHeight() * 0.25f },
                 1.3f + rnd.nextFloat() * 0.7f);
}

// planks: wood with its grain along the longer side
inline void plank (juce::Graphics& g, R r, int seed)
{
    juce::Random rnd (seed);
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.toNearestInt());
    g.setColour (colour::wood);
    g.fillRect (r);
    g.setColour (colour::ink.withAlpha (0.8f));
    const bool flat = r.getWidth() >= r.getHeight();
    const float length = flat ? r.getWidth() : r.getHeight(), across = flat ? r.getHeight() : r.getWidth();
    for (float y = across < 8.0f ? 1.6f : 2.2f; y < across - 1.0f; y += 3.2f)
        for (float x = -50.0f * rnd.nextFloat(); x < length;)
        {
            const float len = 40.0f + rnd.nextFloat() * 150.0f, w = 0.7f + rnd.nextFloat() * 0.9f, y1 = y + rnd.nextFloat(), y2 = y + rnd.nextFloat();
            if (flat) cutLine (g, { r.getX() + x, r.getY() + y1 }, { r.getX() + x + len, r.getY() + y2 }, w);
            else      cutLine (g, { r.getX() + y1, r.getY() + x }, { r.getX() + y2, r.getY() + x + len }, w);
            x += len + 8.0f + rnd.nextFloat() * 50.0f;
        }
}

// a steel plate with an ink edge, lit from the upper left
inline void plate (juce::Graphics& g, R r, juce::Colour fill = colour::steel, bool shadow = true)
{
    g.setColour (colour::ink);
    if (shadow) g.fillRoundedRectangle (r.translated (2.0f, 2.5f), 5.0f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (colour::ink);
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.6f);
}

inline void brushed (juce::Graphics& g, R r, int count, int seed)
{
    juce::Random rnd (seed);
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.reduced (3.0f).toNearestInt());
    g.setColour (colour::ink.withAlpha (0.10f));
    for (int i = 0; i < count; ++i)
    {
        const float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
        cutLine (g, { x, y }, { x + 14.0f + rnd.nextFloat() * 60.0f, y + rnd.nextFloat() }, 0.9f);
    }
}

// one shelf of the rack: ribs behind, a plank below. lit = the one being worked on
inline void shelf (juce::Graphics& g, R r, bool lit, int seed)
{
    const auto board = r.removeFromBottom (9.0f);
    g.setColour (lit ? colour::light : colour::steel);
    g.fillRect (r);
    ribs (g, r, lit ? 0.28f : 0.42f, seed);
    g.setColour (colour::ink);
    g.drawRect (r, 1.2f);
    g.fillRect (board);
    plank (g, board.withTrimmedTop (1.0f).withTrimmedBottom (2.0f), seed + 7);
}

// a level: ivory paper with a scale, -60 to +6 dB
inline juce::Colour levelColour (float db) { return db > -3.0f ? colour::hot : db > -12.0f ? colour::light : colour::leaf; }

// a cloth covered cable
inline void cable (juce::Graphics& g, const juce::Path& p, juce::Colour c, bool live, bool lit = false)
{
    using S = juce::PathStrokeType;
    g.setColour (colour::ink.withAlpha (live ? 1.0f : 0.45f));
    g.strokePath (p, S (lit ? 9.0f : 7.0f, S::curved, S::rounded));
    g.setColour (lit ? colour::light : live ? c : c.interpolatedWith (colour::steel, 0.6f));
    g.strokePath (p, S (lit ? 6.0f : 4.4f, S::curved, S::rounded));
    juce::Path twist;
    const float dashes[] = { 1.3f, 4.2f };
    S (lit ? 6.0f : 4.4f, S::curved, S::butt).createDashedStroke (twist, p, dashes, 2);
    g.setColour (colour::ink.withAlpha (live ? 0.55f : 0.25f));
    g.fillPath (twist);
}

inline juce::Path cableCurve (P a, P b)
{
    juce::Path p;
    p.startNewSubPath (a);
    const float dx = juce::jmax (30.0f, std::abs (b.x - a.x) * 0.5f);
    p.cubicTo (a.x + dx, a.y, b.x - dx, b.y, b.x, b.y);
    return p;
}

// a picture that is drawn once for each window size
class Still
{
public:
    template <typename Draw>
    void paint (juce::Graphics& g, int w, int h, Draw&& draw)
    {
        const float s = juce::jlimit (0.25f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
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
class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        using namespace colour;
        const auto clear = juce::Colours::transparentBlack;
        setColour (juce::ResizableWindow::backgroundColourId, steel);
        setColour (juce::ComboBox::backgroundColourId, paper);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::outlineColourId, ink);
        setColour (juce::ComboBox::arrowColourId, ink);
        setColour (juce::TextButton::buttonColourId, paper);
        setColour (juce::TextButton::buttonOnColourId, light);
        setColour (juce::TextButton::textColourOffId, ink);
        setColour (juce::TextButton::textColourOnId, ink);
        setColour (juce::ToggleButton::textColourId, ink);
        setColour (juce::Label::textColourId, ink);
        setColour (juce::Label::textWhenEditingColourId, ink);
        setColour (juce::Slider::textBoxTextColourId, ink);
        setColour (juce::Slider::textBoxOutlineColourId, ink);
        setColour (juce::Slider::textBoxBackgroundColourId, ivory);
        setColour (juce::Slider::textBoxHighlightColourId, light);
        setColour (juce::PopupMenu::backgroundColourId, paper);
        setColour (juce::PopupMenu::textColourId, ink);
        setColour (juce::PopupMenu::headerTextColourId, hot);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, ink);
        setColour (juce::PopupMenu::highlightedTextColourId, paper);
        setColour (juce::TooltipWindow::backgroundColourId, ivory);
        setColour (juce::TooltipWindow::textColourId, ink);
        setColour (juce::TooltipWindow::outlineColourId, ink);
        setColour (juce::ListBox::backgroundColourId, paper);
        setColour (juce::ListBox::textColourId, ink);
        setColour (juce::ListBox::outlineColourId, ink);
        setColour (juce::ScrollBar::thumbColourId, ink);
        setColour (juce::TextEditor::backgroundColourId, paper);
        setColour (juce::TextEditor::textColourId, ink);
        setColour (juce::TextEditor::outlineColourId, ink);
        setColour (juce::TextEditor::focusedOutlineColourId, hot);
        setColour (juce::TextEditor::highlightColourId, light);
        setColour (juce::TextEditor::highlightedTextColourId, ink);
        setColour (juce::CaretComponent::caretColourId, ink);
        setColour (juce::Label::backgroundWhenEditingColourId, clear);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return labelFont (17.0f); }
    juce::Font getPopupMenuFont() override                { return labelFont (18.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return labelFont (juce::jmin (17.0f, (float) h * 0.62f)); }
    juce::Font getLabelFont (juce::Label& l) override
    {
        return dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr ? labelFont (16.0f) : LookAndFeel_V4::getLabelFont (l);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (down ? colour::light : over ? c.brighter (0.3f) : c);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (colour::ink.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawRoundedRectangle (r, 4.0f, b.hasKeyboardFocus (false) ? 2.4f : 1.5f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                         .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.8f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = R (0, 0, (float) w, (float) h).reduced (1.0f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (colour::ink);
        g.drawRoundedRectangle (r, 4.0f, box.hasKeyboardFocus (false) ? 2.4f : 1.5f);
        const float x = (float) w - 15.0f, y = (float) h * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath (x - 5.0f, y - 2.3f); arrow.lineTo (x, y + 2.3f); arrow.lineTo (x + 5.0f, y - 2.3f);
        g.strokePath (arrow, juce::PathStrokeType (2.0f));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
    {
        l.setBounds (4, 1, box.getWidth() - 28, box.getHeight() - 2);
        l.setFont (getComboBoxFont (box));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const float h = (float) b.getHeight(), r = 7.0f;
        lamp (g, { r + 3.0f, h * 0.5f }, r, b.getToggleState(), b.getProperties().contains ("red") ? colour::hot : colour::light);
        g.setColour (colour::ink);
        g.setFont (titleFont (15.0f));
        const auto text = R (r * 2 + 8.0f, 0, (float) b.getWidth() - r * 2 - 8.0f, h);
        g.drawText (b.getButtonText(), text, juce::Justification::centredLeft, false);
        if (over || b.hasKeyboardFocus (false))
            g.fillRect (text.getX(), h * 0.5f + 9.0f,
                        juce::jmin (text.getWidth(), juce::GlyphArrangement::getStringWidth (titleFont (15.0f), b.getButtonText())), 1.3f);
    }

    int getSliderThumbRadius (juce::Slider&) override { return 10; }

    // a slot in the plate, with a turned brass bead running in it
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        const bool up = style == juce::Slider::LinearVertical;
        const float midX = (float) x + (float) w * 0.5f, midY = (float) y + (float) h * 0.5f;
        const auto slot = up ? R (midX - 2.5f, (float) y, 5.0f, (float) h) : R ((float) x, midY - 2.5f, (float) w, 5.0f);
        g.setColour (colour::ink.withMultipliedAlpha (0.75f));
        for (int i = 0; i <= 10; ++i)
        {
            const float t = (float) i / 10.0f, len = i % 5 == 0 ? 8.0f : 6.0f;
            if (up) g.fillRect (R (len * 2.0f, 1.0f).withCentre ({ midX, (float) y + t * (float) h }));
            else    g.fillRect (R (1.0f, len * 2.0f).withCentre ({ (float) x + t * (float) w, midY }));
        }
        g.setColour (colour::ink);
        g.fillRoundedRectangle (slot.expanded (1.0f), 3.0f);

        const P c = up ? P (midX, pos) : P (pos, midY);
        const float r = s.isMouseOverOrDragging() ? 8.6f : 7.8f;
        g.fillEllipse (R (r * 2, r * 2).withCentre (c.translated (1.2f, 1.6f)));
        g.setColour (colour::light);
        g.fillEllipse (R (r * 2, r * 2).withCentre (c));
        g.setColour (colour::ink);
        g.drawEllipse (R (r * 2, r * 2).withCentre (c), 1.6f);
        g.drawEllipse (R (r, r).withCentre (c), 1.0f);
        if (s.hasKeyboardFocus (false)) g.drawEllipse (R (r * 2 + 6, r * 2 + 6).withCentre (c), 1.0f);
    }

    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        // a value typed on a paper slip
        auto* slider = dynamic_cast<juce::Slider*> (l.getParentComponent());
        if (slider == nullptr) { LookAndFeel_V4::drawLabel (g, l); return; }
        const auto r = l.getLocalBounds().toFloat().reduced (0.75f);
        g.setColour (slider->findColour (juce::Slider::textBoxBackgroundColourId));
        g.fillRoundedRectangle (r, 2.5f);
        g.setColour (colour::ink);
        g.drawRoundedRectangle (r, 2.5f, 1.1f);
        if (l.isBeingEdited()) return;
        g.setFont (getLabelFont (l));
        g.drawText (l.getText(), l.getLocalBounds(), juce::Justification::centred, false);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int start, int size, bool over, bool down) override
    {
        const auto track = R ((float) x, (float) y, (float) w, (float) h);
        g.setColour (colour::ink.withAlpha (0.25f));
        g.fillRect (vertical ? track.withSizeKeepingCentre (2.0f, (float) h) : track.withSizeKeepingCentre ((float) w, 2.0f));
        if (size <= 0) return;
        const auto thumb = vertical ? R ((float) x, (float) start, (float) w, (float) size) : R ((float) start, (float) y, (float) size, (float) h);
        g.setColour (over || down ? colour::light : colour::paper);
        g.fillRoundedRectangle (thumb.reduced (1.5f), 3.0f);
        g.setColour (colour::ink);
        g.drawRoundedRectangle (thumb.reduced (1.5f), 3.0f, 1.3f);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (colour::paper);
        g.setColour (colour::ink);
        g.drawRect (0, 0, w, h, 2);
    }

    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
    {
        g.setColour (colour::ink);
        g.setFont (titleFont (16.0f));
        g.drawFittedText (name, area.reduced (12, 0), juce::Justification::centredLeft, 1);
        g.fillRect (area.getX() + 12, area.getBottom() - 2, area.getWidth() - 24, 1);
    }

private:
    juce::SharedResourcePointer<Fonts> keepFonts;       // so the lettering is loaded once
};
using SharedLook = juce::SharedResourcePointer<Look>;
}
