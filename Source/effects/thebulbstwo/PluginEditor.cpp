#include "PluginEditor.h"
#include "common/Emblem.h"
#include <BulbsTwoFonts.h>

namespace
{
    using Box = juce::Rectangle<float>;
    using C = juce::Colour;
    const C ink { 0xff10201c }, jadeDark { 0xff123a31 }, cream { 0xfff6e7c1 }, brass { 0xffd2a24a }, brassDark { 0xff7a5520 }, butter { 0xffe0912f }, glowColour { 0xffffa63d }, night { 0xff1a100a };
    const char* const tubeLabels[6] = { "12AY7", "6SL7", "EF86", "EL84", "6L6", "6550" };

    juce::Typeface::Ptr face (const void* d, int n) { return juce::Typeface::createSystemTypefaceFor (d, (size_t) n); }
    juce::Font script (float h) { static auto t = face (BulbsTwoFonts::GrandHotelRegular_ttf, BulbsTwoFonts::GrandHotelRegular_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
    juce::Font deco (float h)   { static auto t = face (BulbsTwoFonts::FederoRegular_ttf, BulbsTwoFonts::FederoRegular_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
    juce::Font plain (float h)  { static auto t = face (BulbsTwoFonts::BarlowMedium_ttf, BulbsTwoFonts::BarlowMedium_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
    juce::Font bold (float h)   { static auto t = face (BulbsTwoFonts::BarlowSemiBold_ttf, BulbsTwoFonts::BarlowSemiBold_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }

    void brassFill (juce::Graphics& g, Box b)
    {
        juce::ColourGradient m (C (0xfff7dd9a), 0, b.getY(), brassDark, 0, b.getBottom(), false); m.addColour (0.35, brass); m.addColour (0.55, C (0xffa87830)); m.addColour (0.7, C (0xffe3b964));
        g.setGradientFill (m);
    }

    // a brass bezel around a sunk window
    void bezel (juce::Graphics& g, Box b, float corner, float w)
    {
        g.setColour (ink); g.fillRoundedRectangle (b.expanded (w + 1.5f), corner + w + 1.5f);
        brassFill (g, b.expanded (w)); g.fillRoundedRectangle (b.expanded (w), corner + w);
        g.setColour (ink); g.fillRoundedRectangle (b.expanded (1.0f), corner + 1.0f);
    }

    // marbled jade: swirls of light and dark run through the casting
    juce::Image marble (int w, int h)
    {
        juce::Image im (juce::Image::RGB, w, h, false); juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
        const C a (0xff1d5a4b), b (0xff2f7f68), v (0xff7fbd9a);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
        {
            const float X = (float) x / 150.0f, Y = (float) y / 118.0f;
            const float q = std::sin (1.3f * X + 1.9f * std::sin (0.9f * Y + 0.6f)) + 0.7f * std::sin (2.1f * Y - 1.4f * X + 1.7f), r = std::sin (1.7f * Y + 1.1f * q + 0.5f) + 0.5f * std::sin (3.7f * X - 1.3f * q);
            const float t = 0.5f + 0.5f * std::sin (1.6f * X + 1.1f * Y + 1.5f * r), vein = std::pow (juce::jmax (0.0f, 1.0f - std::abs (std::sin (0.9f * Y - 0.7f * X + 1.3f * q)) * 6.0f), 1.5f), thread = juce::jmax (0.0f, 1.0f - std::abs (std::sin (2.3f * Y + 1.1f * X + 1.9f * r)) * 9.0f);
            d.setPixelColour (x, y, a.interpolatedWith (b, t).interpolatedWith (v, juce::jmin (0.5f, 0.40f * vein + 0.16f * thread)));
        }
        return im;
    }

    const Box glassWindow { 24.0f, 64.0f, 872.0f, 184.0f };
}

//==============================================================================
RadioLook::RadioLook()
{
    using B = juce::ComboBox; using M = juce::PopupMenu; using S = juce::Slider; using T = juce::TextButton; using A = juce::AlertWindow; using E = juce::TextEditor; using I = juce::TooltipWindow;
    setColour (B::backgroundColourId, cream); setColour (B::textColourId, ink); setColour (B::outlineColourId, ink); setColour (B::arrowColourId, ink);
    setColour (T::buttonColourId, cream); setColour (T::textColourOffId, ink); setColour (T::textColourOnId, ink);
    setColour (M::backgroundColourId, cream); setColour (M::textColourId, ink); setColour (M::headerTextColourId, ink.withAlpha (0.65f)); setColour (M::highlightedBackgroundColourId, jadeDark); setColour (M::highlightedTextColourId, cream);
    setColour (S::textBoxTextColourId, cream); setColour (S::textBoxBackgroundColourId, C (0xff0e2a23)); setColour (S::textBoxOutlineColourId, brass.withAlpha (0.75f)); setColour (S::textBoxHighlightColourId, butter.withAlpha (0.5f));
    setColour (A::backgroundColourId, cream); setColour (A::textColourId, ink); setColour (A::outlineColourId, ink);
    setColour (E::backgroundColourId, C (0xfffffaf0)); setColour (E::textColourId, ink); setColour (E::outlineColourId, ink); setColour (E::focusedOutlineColourId, butter); setColour (E::highlightColourId, butter.withAlpha (0.4f)); setColour (E::highlightedTextColourId, ink); setColour (juce::CaretComponent::caretColourId, ink);
    setColour (I::backgroundColourId, ink); setColour (I::textColourId, cream); setColour (I::outlineColourId, brass);
    setDefaultSansSerifTypeface (plain (15.0f).getTypefacePtr());
}

juce::Font RadioLook::getComboBoxFont (juce::ComboBox&) { return plain (17.0f); }
juce::Font RadioLook::getTextButtonFont (juce::TextButton&, int) { return plain (16.0f); }
juce::Font RadioLook::getPopupMenuFont() { return plain (17.0f); }

juce::Label* RadioLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s); l->setFont (bold (15.0f));
    l->setColour (juce::TextEditor::textColourId, cream); l->setColour (juce::TextEditor::backgroundColourId, C (0xff0e2a23)); l->setColour (juce::CaretComponent::caretColourId, cream);
    return l;
}

void RadioLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const C& fill, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f); const float a = b.isEnabled() ? 1.0f : 0.6f;
    g.setColour (fill.darker (down ? 0.2f : over ? 0.08f : 0.0f).withMultipliedAlpha (a)); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (ink.withMultipliedAlpha (a)); g.drawRoundedRectangle (r, 5.0f, 1.5f);
}

void RadioLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = Box (0, 0, (float) w, (float) h).reduced (1.0f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 5.0f); g.setColour (ink); g.drawRoundedRectangle (r, 5.0f, 1.5f);
    juce::Path p; const float cx = (float) w - 16.0f, cy = (float) h * 0.5f; p.addTriangle (cx - 5.0f, cy - 3.0f, cx + 5.0f, cy - 3.0f, cx, cy + 4.0f); g.fillPath (p);
}

// a fluted butterscotch knob on a cream dial
void RadioLook::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float start, float end, juce::Slider& s)
{
    const auto b = Box ((float) x, (float) y, (float) width, (float) height).reduced (4.0f);
    const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f, body = R * 0.70f, angle = start + pos * (end - start); const auto c = b.getCentre();
    auto disc = [&] (float r) { return Box (c.x - r, c.y - r, r * 2.0f, r * 2.0f); };
    g.setColour (ink); g.fillEllipse (disc (R)); brassFill (g, disc (R - 1.2f)); g.fillEllipse (disc (R - 1.2f)); g.setColour (ink); g.fillEllipse (disc (R - 3.0f)); g.setColour (cream); g.fillEllipse (disc (R - 3.8f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f; const bool big = i % 5 == 0;
        g.setColour (ink); g.drawLine ({ c.getPointOnCircumference (R - (big ? 10.5f : 8.5f), a), c.getPointOnCircumference (R - 5.0f, a) }, big ? 2.2f : 1.2f);
    }
    g.setColour (ink.withAlpha (0.30f)); g.fillEllipse (disc (body + 1.0f).translated (1.5f, 3.0f));
    juce::Path flutes; const int n = 24;
    for (int i = 0; i <= n * 6; ++i) { const float a = juce::MathConstants<float>::twoPi * (float) i / (float) (n * 6); const auto q = c.getPointOnCircumference (body - 1.4f + 1.4f * std::cos (a * n), a + angle); if (i == 0) flutes.startNewSubPath (q); else flutes.lineTo (q); }
    flutes.closeSubPath();
    g.setGradientFill (juce::ColourGradient (C (0xfff0ad4c), c.x - body * 0.5f, c.y - body, C (0xffa9581a), c.x + body * 0.5f, c.y + body, false)); g.fillPath (flutes);
    g.setColour (ink); g.strokePath (flutes, juce::PathStrokeType (1.6f));
    for (int i = 0; i < n; ++i) { const float a = angle + juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / (float) n; g.setColour (ink.withAlpha (0.45f)); g.drawLine ({ c.getPointOnCircumference (body * 0.80f, a), c.getPointOnCircumference (body - 3.0f, a) }, 1.0f); }
    const auto cap = disc (body * 0.72f); g.setGradientFill (juce::ColourGradient (C (0xffffc873), c.x - 6.0f, cap.getY(), C (0xffc97524), c.x + 6.0f, cap.getBottom(), false)); g.fillEllipse (cap); g.setColour (ink.withAlpha (0.55f)); g.drawEllipse (cap, 1.0f);
    {
        juce::Graphics::ScopedSaveState save (g); juce::Path clip; clip.addEllipse (cap); g.reduceClipRegion (clip); g.setColour (C (0x4dfff0c8));   // the casting's own swirl turns with the knob
        for (int i = 0; i < 3; ++i) { juce::Path sw; sw.addCentredArc (0.0f, body * (0.9f - 0.42f * (float) i), body * 1.1f, body * 0.7f, 0.0f, -1.2f, 1.2f, true); g.strokePath (sw, juce::PathStrokeType (2.4f - 0.5f * (float) i), juce::AffineTransform::rotation (angle).translated (c.x, c.y)); }
    }
    juce::Path hand; hand.addRoundedRectangle (-2.4f, -R + 11.5f, 4.8f, R * 0.56f, 2.0f); const auto turn = juce::AffineTransform::rotation (angle).translated (c.x, c.y);
    g.setColour (ink); g.strokePath (hand, juce::PathStrokeType (2.4f), turn); g.setColour (cream); g.fillPath (hand, turn);
    if (s.isMouseOverOrDragging()) { g.setColour (C (0x22ffffff)); g.fillEllipse (cap); }
}

//==============================================================================
void RadioCabinet::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    static const auto stone = marble (920, 560);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (stone, all);
    g.setGradientFill (juce::ColourGradient (C (0x30ffffff), 0, 0, C (0x00ffffff), 0, 26.0f, false)); g.fillRect (all.withHeight (26.0f));
    g.setGradientFill (juce::ColourGradient (C (0x00000000), 0, all.getBottom() - 60.0f, C (0x59000000), 0, all.getBottom(), false)); g.fillRect (all.withTop (all.getBottom() - 60.0f));

    // name, as a brass script badge
    const auto title = Box (24.0f, 8.0f, 330.0f, 50.0f);
    g.setFont (script (47.0f)); g.setColour (ink); for (auto o : { juce::Point<float> (1.5f, 2.0f), { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 2.0f, 3.0f } }) g.drawText ("The Bulbs Two", title + o, juce::Justification::centredLeft, false);
    g.setColour (C (0xfff3cf83)); g.drawText ("The Bulbs Two", title, juce::Justification::centredLeft, false);

    // the tube window: a dark box with a sunburst on its back wall and a brass shelf
    bezel (g, glassWindow, 22.0f, 4.0f);
    {
        juce::Graphics::ScopedSaveState save (g); juce::Path clip; clip.addRoundedRectangle (glassWindow, 22.0f); g.reduceClipRegion (clip);
        g.setColour (night); g.fillRect (glassWindow);
        const juce::Point<float> sun (glassWindow.getCentreX(), glassWindow.getBottom() + 40.0f);
        for (int i = 0; i < 30; ++i) { const float a = juce::MathConstants<float>::pi * ((float) i / 30.0f - 0.5f), b = a + juce::MathConstants<float>::pi / 60.0f; juce::Path ray; ray.addTriangle (sun, sun.getPointOnCircumference (900.0f, a), sun.getPointOnCircumference (900.0f, b)); g.setColour (C (0xff2f1c10)); g.fillPath (ray); }
        const Box shelf (glassWindow.getX(), 219.0f, glassWindow.getWidth(), 29.0f);
        brassFill (g, shelf); g.fillRect (shelf); g.setColour (ink); g.fillRect (shelf.withHeight (1.6f));
    }

    // the dial's frame
    bezel (g, Box (28.0f, 264.0f, 242.0f, 182.0f), 16.0f, 4.0f);

    // maker's plate under the dial
    const Box plate (24.0f, 470.0f, 250.0f, 46.0f);
    g.setColour (ink); g.fillRoundedRectangle (plate.expanded (1.5f), 9.5f); brassFill (g, plate); g.fillRoundedRectangle (plate, 8.0f); g.setColour (ink.withAlpha (0.7f)); g.drawRoundedRectangle (plate.reduced (4.0f), 5.0f, 1.0f);
    auto mark = juce::Drawable::parseSVGPath (thebulbstwopedal::emblemPath); mark.setUsingNonZeroWinding (false);
    g.setColour (ink); g.fillPath (mark, juce::AffineTransform::scale (26.0f / 1024.0f).translated (plate.getX() + 16.0f, plate.getY() + 10.0f));
    g.setFont (deco (22.0f)); g.drawText ("Umberfield Audio", plate.withTrimmedLeft (52.0f), juce::Justification::centredLeft, false);

    // speaker louvres in the open corner
    const Box grille (764.0f, 416.0f, 118.0f, 118.0f);
    g.setColour (ink); g.fillEllipse (grille.expanded (5.5f)); brassFill (g, grille.expanded (4.0f)); g.fillEllipse (grille.expanded (4.0f)); g.setColour (ink); g.fillEllipse (grille);
    {
        juce::Graphics::ScopedSaveState save (g); juce::Path clip; clip.addEllipse (grille.reduced (1.0f)); g.reduceClipRegion (clip); g.setColour (C (0xff3a2113)); g.fillRect (grille);
        g.setColour (C (0xff6e4522)); for (float d = -130.0f; d < 130.0f; d += 5.0f) { g.drawLine (grille.getX() + d, grille.getY(), grille.getX() + d + 130.0f, grille.getBottom(), 0.9f); g.drawLine (grille.getX() + d + 130.0f, grille.getY(), grille.getX() + d, grille.getBottom(), 0.9f); }
        for (int i = 0; i < 6; ++i) { const Box bar (grille.getX(), grille.getY() + 9.0f + (float) i * 18.8f, grille.getWidth(), 9.0f); g.setColour (ink); g.fillRect (bar.expanded (0.0f, 1.4f)); g.setGradientFill (juce::ColourGradient (C (0xfff0ad4c), 0, bar.getY(), C (0xffa9581a), 0, bar.getBottom(), false)); g.fillRect (bar); }
    }
}

//==============================================================================
void ThebulbstwoBulbCurveView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (4.0f);
    juce::Path glass; glass.addRoundedRectangle (b, 16.0f); g.reduceClipRegion (glass);
    g.setGradientFill (juce::ColourGradient (C (0xfffff1c6), b.getCentreX(), b.getCentreY(), C (0xffe0ab55), b.getX(), b.getY(), true)); g.fillRect (b);   // lit from behind

    auto xFor = [&] (double x) { return b.getCentreX() + b.getWidth() * 0.5f * (float) (x / 1.5); };
    auto yFor = [&] (double y) { return b.getCentreY() - b.getHeight() * 0.5f * (float) (y / 1.5); };

    for (double v : { -1.0, 0.0, 1.0 })
    {
        g.setColour (ink.withAlpha (std::abs (v) < 0.5 ? 0.55f : 0.28f));
        g.fillRect (Box (xFor (v) - 0.5f, b.getY(), 1.0f, b.getHeight())); g.fillRect (Box (b.getX(), yFor (v) - 0.5f, b.getWidth(), 1.0f));
    }
    g.setColour (ink.withAlpha (0.55f));
    for (int i = -14; i <= 14; ++i) { const float h = i % 5 == 0 ? 5.0f : 3.0f; g.fillRect (Box (xFor (i * 0.1) - 0.5f, b.getCentreY() - h, 1.0f, h * 2.0f)); g.fillRect (Box (b.getCentreX() - h, yFor (i * 0.1) - 0.5f, h * 2.0f, 1.0f)); }

    const auto op = bulbs2::makeOperating (proc.readTubeParams());
    juce::Path p;
    const int steps = juce::jmax (60, (int) b.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double x = -1.5 + 3.0 * i / steps;
        const float px = xFor (x), py = yFor (bulbs2::transfer (x, op));
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.setColour (C (0xffb3261a));
    g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (C (0x30ffffff)); juce::Path shine; shine.addQuadrilateral (b.getX() + 20.0f, b.getY(), b.getX() + 70.0f, b.getY(), b.getX() + 10.0f, b.getBottom(), b.getX() - 40.0f, b.getBottom()); g.fillPath (shine);
}

//==============================================================================
ThebulbstwoBulbSelector::ThebulbstwoBulbSelector (juce::RangedAudioParameter& param)
    : attachment (param, [this] (float v) { selected = juce::jlimit (0, 5, juce::roundToInt (v)); repaint(); })
{
    attachment.sendInitialUpdate();
}

juce::Rectangle<float> ThebulbstwoBulbSelector::cellFor (int i) const
{
    const float w = (float) getWidth() / 6.0f;
    return { w * (float) i, 0.0f, w, (float) getHeight() };
}

int ThebulbstwoBulbSelector::indexAt (juce::Point<float> pt) const
{
    return juce::jlimit (0, 5, (int) (pt.x / ((float) getWidth() / 6.0f)));
}

void ThebulbstwoBulbSelector::mouseDown (const juce::MouseEvent& e)
{
    const int i = indexAt (e.position);
    attachment.setValueAsCompleteGesture ((float) i);
}

void ThebulbstwoBulbSelector::paint (juce::Graphics& g)
{
    // glass outlines: straight little miniatures, coke-bottle shoulders for the older octals, each its own size
    static constexpr float heights[6] { 84.0f, 96.0f, 86.0f, 104.0f, 118.0f, 122.0f }, widths[6] { 40.0f, 54.0f, 40.0f, 42.0f, 60.0f, 68.0f };
    static constexpr bool shouldered[6] { false, true, false, false, true, true };

    for (int i = 0; i < 6; ++i)
    {
        const auto cell = cellFor (i); const bool on = i == selected; const float cx = cell.getCentreX(), foot = 142.0f, gh = heights[i], gw = widths[i], top = foot - gh;
        const float lit = on ? juce::jlimit (0.35f, 1.0f, 0.55f + glow * 1.6f) : 0.0f;

        juce::Path env;
        if (shouldered[i])
        {
            const float n = gw * 0.34f, w = gw * 0.5f, dome = gw * 0.30f;
            env.startNewSubPath (cx - n, foot); env.cubicTo (cx - n, foot - gh * 0.18f, cx - w, foot - gh * 0.20f, cx - w, foot - gh * 0.42f); env.cubicTo (cx - w, foot - gh * 0.66f, cx - dome, foot - gh * 0.66f, cx - dome, foot - gh * 0.80f);
            env.cubicTo (cx - dome, top, cx + dome, top, cx + dome, foot - gh * 0.80f); env.cubicTo (cx + dome, foot - gh * 0.66f, cx + w, foot - gh * 0.66f, cx + w, foot - gh * 0.42f); env.cubicTo (cx + w, foot - gh * 0.20f, cx + n, foot - gh * 0.18f, cx + n, foot); env.closeSubPath();
        }
        else
        {
            const float w = gw * 0.5f; env.startNewSubPath (cx - w, foot); env.lineTo (cx - w, top + w * 0.9f); env.cubicTo (cx - w, top + 6.0f, cx - 4.0f, top + 8.0f, cx, top - 4.0f); env.cubicTo (cx + 4.0f, top + 8.0f, cx + w, top + 6.0f, cx + w, top + w * 0.9f); env.lineTo (cx + w, foot); env.closeSubPath();
        }

        if (on)
        {
            const juce::Point<float> c (cx, foot - gh * 0.45f); const float r = 84.0f;
            juce::ColourGradient halo (glowColour.withAlpha (0.62f * lit), c.x, c.y, glowColour.withAlpha (0.0f), c.x + r, c.y, true); g.setGradientFill (halo); g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
            g.setColour (C (0xffffd58a).withAlpha (0.35f + 0.6f * lit));   // the same cut rays as on the icon
            for (int k = 0; k < 11; ++k) { const float a = -1.75f + 0.35f * (float) k, r0 = gh * 0.60f + 9.0f, r1 = r0 + (k % 2 == 0 ? 15.0f : 9.0f); const auto p0 = c + juce::Point<float> (std::sin (a) * r0 * 0.86f, -std::cos (a) * r0), p1 = c + juce::Point<float> (std::sin (a) * r1 * 0.86f, -std::cos (a) * r1); if (p1.y > 3.0f) g.drawLine ({ p0, p1 }, 2.4f); }
        }

        // glass, with the plate and the hot wire inside
        g.setGradientFill (on ? juce::ColourGradient (C (0xffffcf78), cx, foot, C (0xfff09a35), cx, top, false) : juce::ColourGradient (C (0xff6b5a44), cx, foot, C (0xff45382b), cx, top, false)); g.fillPath (env);
        {
            juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (env); g.setColour (on ? C (0xff8a4314) : night);
            for (float y = top + 6.0f; y < foot; y += 5.0f) { juce::Path cut; const float len = gw * (0.24f + 0.07f * std::sin (y * 1.7f + (float) i)); cut.addTriangle (cx + gw * 0.5f, y, cx + gw * 0.5f, y + 2.6f, cx + gw * 0.5f - len, y + 1.6f); g.fillPath (cut); }
            g.setColour (C (0x70fff4d8)); juce::Path shine; shine.addRoundedRectangle (cx - gw * 0.5f + 5.0f, foot - gh * 0.42f, 3.6f, gh * 0.30f, 1.8f); g.fillPath (shine);
        }
        const Box plate (cx - gw * 0.24f, foot - gh * 0.62f, gw * 0.48f, gh * 0.46f);
        g.setColour (ink); g.fillRect (plate.expanded (1.6f)); g.setColour (on ? C (0xff6b3513) : C (0xff2b2621)); g.fillRect (plate);
        g.setColour (ink); g.drawLine (cx - gw * 0.12f, plate.getBottom(), cx - gw * 0.12f, foot, 1.6f); g.drawLine (cx + gw * 0.12f, plate.getBottom(), cx + gw * 0.12f, foot, 1.6f);
        g.setColour (on ? C (0xffb8551a).interpolatedWith (C (0xfffff0c0), lit) : C (0xff75675a)); g.fillRoundedRectangle (cx - 1.8f, plate.getY() + 5.0f, 3.6f, plate.getHeight() - 10.0f, 1.8f);
        g.setColour (on ? ink : C (0xffa08a68)); g.strokePath (env, juce::PathStrokeType (on ? 2.2f : 1.5f));

        // bakelite base, standing on the shelf
        const float bw = shouldered[i] ? gw * 0.76f : gw + 4.0f; const Box base (cx - bw * 0.5f, foot - 1.0f, bw, 20.0f);
        g.setGradientFill (juce::ColourGradient (C (0xff6a3d20), base.getX(), 0, C (0xff24120a), base.getRight(), 0, false)); g.fillRoundedRectangle (base, 2.5f); g.setColour (ink); g.drawRoundedRectangle (base, 2.5f, 1.5f); g.setColour (C (0x55f0c080)); g.fillRect (base.getX() + 3.0f, base.getY() + 5.0f, bw - 6.0f, 1.2f);

        // its number, stamped in the brass
        const Box tag (cx - 34.0f, 165.5f, 68.0f, 21.0f);
        if (on) { g.setColour (ink); g.fillRoundedRectangle (tag, 4.0f); }
        g.setColour (on ? C (0xffffd58a) : ink); g.setFont (bold (17.0f)); g.drawText (tubeLabels[i], tag, juce::Justification::centred, false);
    }
    g.setColour (C (0x0effffff)); juce::Path pane; pane.addQuadrilateral (90.0f, 6.0f, 190.0f, 6.0f, 110.0f, 160.0f, 10.0f, 160.0f); g.fillPath (pane);
}

//==============================================================================
BulbsTwoEditor::BulbsTwoEditor (BulbsTwoProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      selector (*p.apvts.getParameter ("tube")), curve (p)
{
    setLookAndFeel (&look);

    content.addAndMakeVisible (cabinet);
    content.addAndMakeVisible (selector);
    content.addAndMakeVisible (curve);

    setupKnob (drive,  "drive",  "Drive",     "");
    setupKnob (bias,   "bias",   "Bias",      "");
    setupKnob (mix,    "mix",    "Mix",       " %");
    setupKnob (hp,     "hp",     "High-pass", " Hz");
    setupKnob (lp,     "lp",     "Low-pass",  " Hz");
    setupKnob (output, "output", "Output",    " dB");

    modeBox.addItemList ({ "Triode", "Pentode" }, 1);
    content.addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<CA> (processor.apvts, "mode", modeBox);
    setupLabel (modeLabel, "Wiring");

    juce::StringArray factory;
    for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "The Bulbs Two", factory, [this] (int i) { processor.applyPreset (i); });
    content.addAndMakeVisible (*presets);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (20);
}

BulbsTwoEditor::~BulbsTwoEditor()
{
    stopTimer();
    for (auto* k : { &drive, &bias, &mix, &hp, &lp, &output }) k->s.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void BulbsTwoEditor::timerCallback()
{
    const float pk = processor.outPeak.load();
    selector.setGlow (juce::jlimit (0.0f, 1.0f, pk));
    curve.repaint();
}

void BulbsTwoEditor::setupLabel (juce::Label& l, const juce::String& title)
{
    l.setText (title, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setBorderSize ({});
    l.setColour (juce::Label::textColourId, cream);
    l.setFont (deco (18.0f));
    content.addAndMakeVisible (l);
}

void BulbsTwoEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
{
    k.s.setLookAndFeel (&look);   // before the value box is made, so that it gets this look too
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    k.s.setTextValueSuffix (suffix);
    content.addAndMakeVisible (k.s);

    setupLabel (k.l, title);

    k.att = std::make_unique<SA> (processor.apvts, id, k.s);
}

void BulbsTwoEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    cabinet.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 18);
    auto top = r.removeFromTop (34);
    presets->setBounds (top.removeFromRight (440));

    r.removeFromTop (6);
    selector.setBounds (r.removeFromTop (190));
    r.removeFromTop (12);

    // lower half: curve on the left, knobs on the right
    auto curveArea = r.removeFromLeft (250);
    curve.setBounds (curveArea.removeFromTop (190));
    r.removeFromLeft (16);

    auto row = r;
    const int cellW = row.getWidth() / 4;
    auto place = [&] (Knob& k, juce::Rectangle<int> c)
    {
        k.l.setBounds (c.removeFromTop (18));
        k.s.setBounds (c);
    };
    auto top4 = row.removeFromTop (row.getHeight() / 2);
    place (drive, top4.removeFromLeft (cellW));
    place (bias,  top4.removeFromLeft (cellW));
    place (mix,   top4.removeFromLeft (cellW));
    place (output, top4);
    place (hp, row.removeFromLeft (cellW));
    place (lp, row.removeFromLeft (cellW));
    auto wiring = row.removeFromLeft (cellW).reduced (10, 0);
    modeLabel.setBounds (wiring.removeFromTop (18));
    modeBox.setBounds (wiring.removeFromTop (30).withTrimmedTop (4));
}
