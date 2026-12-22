#pragma once

// PreAmble's face: a row of model tabs, one panel for the chosen model and a strip the models share. Everything is drawn
// in code in an engraved style: ink lines, hatching, and yellow only where something is lit. It talks to its controls
// through the Controls interface, so the plugin routes changes through its host parameters.
#include <juce_gui_basics/juce_gui_basics.h>
#include "PreambleFonts.h"
#include "dsp/PreambleEngine.h"

namespace preamble
{
struct Controls
{
    virtual ~Controls() = default;
    virtual float get (int id) = 0;
    virtual void set (int id, float v) = 0;
    virtual void begin (int) {}
    virtual void end (int) {}
    void tap (int id, float v) { begin (id); set (id, v); end (id); }
};

// ---------------------------------------------------------------- colours and lettering
namespace colour
{
const juce::Colour ink (0xff1e2126), paper (0xffe9e6dc), fog (0xffc7c9c4), light (0xffeebe52), wood (0xffb2968a), hot (0xffb8432f);
}
struct Theme { juce::uint32 panel, lettering; };
inline Theme themeOf (int m)
{
    static const std::array<Theme, kModels> t { {
        { 0xffb0beb6, 0xff1e2126 }, { 0xffbcc1c0, 0xff1e2126 }, { 0xffc6c3b2, 0xff1e2126 }, { 0xffa9bab4, 0xff1e2126 }, { 0xffb9c0ae, 0xff1e2126 },
        { 0xffc6aeb4, 0xff1e2126 }, { 0xffb3c4cc, 0xff1e2126 }, { 0xffa7b2be, 0xff1e2126 }, { 0xff94a3b3, 0xff1e2126 }, { 0xff2b3038, 0xffe9e6dc }, { 0xff4a3c37, 0xffe9e6dc },
    } };
    return t[(size_t) m];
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
    static juce::Font of (const juce::Typeface::Ptr& t, float h) { return juce::Font (juce::FontOptions (t).withHeight (h)); }
};
struct Look final : juce::LookAndFeel_V4
{
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::of (fonts.label, 16); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return Fonts::of (fonts.label, 16); }
    juce::Font getPopupMenuFont() override { return Fonts::of (fonts.label, 17); }
    const Fonts& fonts;
    explicit Look (const Fonts& f) : fonts (f)
    {
        using namespace colour;
        setDefaultSansSerifTypeface (f.label);
        setColour (juce::ComboBox::backgroundColourId, paper);      setColour (juce::ComboBox::textColourId, ink);   setColour (juce::ComboBox::outlineColourId, ink); setColour (juce::ComboBox::arrowColourId, ink);
        setColour (juce::TextButton::buttonColourId, paper);        setColour (juce::TextButton::textColourOffId, ink); setColour (juce::TextButton::textColourOnId, ink);
        setColour (juce::PopupMenu::backgroundColourId, paper);     setColour (juce::PopupMenu::textColourId, ink);  setColour (juce::PopupMenu::headerTextColourId, ink.withAlpha (0.6f));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, ink); setColour (juce::PopupMenu::highlightedTextColourId, paper);
        setColour (juce::TooltipWindow::backgroundColourId, ink);   setColour (juce::TooltipWindow::textColourId, paper); setColour (juce::TooltipWindow::outlineColourId, ink);
        setColour (juce::AlertWindow::backgroundColourId, paper);   setColour (juce::AlertWindow::textColourId, ink); setColour (juce::AlertWindow::outlineColourId, ink);
        setColour (juce::TextEditor::backgroundColourId, juce::Colours::white); setColour (juce::TextEditor::textColourId, ink); setColour (juce::TextEditor::outlineColourId, ink);
        setColour (juce::CaretComponent::caretColourId, ink);
    }
};

// ---------------------------------------------------------------- engraving
using P = juce::Point<float>;
inline P turned (P c, float angle, float r) { return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r }; }

// a hand-cut line: thick in the middle and pointed at the ends
inline void cutLine (juce::Graphics& g, P a, P b, float w)
{
    const auto d = b - a; const float len = std::max (0.01f, d.getDistanceFromOrigin()); const P n (-d.y / len * w * 0.5f, d.x / len * w * 0.5f), mid = a + d * 0.5f;
    juce::Path p; p.startNewSubPath (a); p.quadraticTo (mid + n * 2.0f, b); p.quadraticTo (mid - n * 2.0f, a); p.closeSubPath(); g.fillPath (p);
}
// the outline of a panel or window with an arched top
inline juce::Path arched (juce::Rectangle<float> r, float rise)
{
    juce::Path p; p.startNewSubPath (r.getX(), r.getBottom()); p.lineTo (r.getX(), r.getY() + rise);
    p.cubicTo (r.getX() + r.getWidth() * 0.22f, r.getY() - rise * 0.32f, r.getRight() - r.getWidth() * 0.22f, r.getY() - rise * 0.32f, r.getRight(), r.getY() + rise);
    p.lineTo (r.getRight(), r.getBottom()); p.closeSubPath(); return p;
}
constexpr float kSweep = 2.35f;       // knobs turn about 135 degrees each way

// a scalloped knob with a spun metal cap; the light comes from the upper left and stays there as it turns
inline void drawKnob (juce::Graphics& g, P c, float r, float angle)
{
    using namespace colour;
    juce::Path body; const int lobes = 14;
    for (int i = 0; i <= lobes * 8; ++i)
    {
        const float t = juce::MathConstants<float>::twoPi * (float) i / (float) (lobes * 8), q = r * (0.965f + 0.035f * std::cos (t * (float) lobes)); const auto pt = turned (c, t + angle, q);
        if (i == 0) body.startNewSubPath (pt); else body.lineTo (pt);
    }
    body.closeSubPath();
    g.setColour (ink); g.fillPath (body, juce::AffineTransform::translation (r * 0.05f, r * 0.08f));
    g.setColour (paper); g.fillPath (body);
    {
        juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (body); g.setColour (ink);
        const float gap = std::max (1.9f, r * 0.075f);
        for (float y = -r; y < r; y += gap)          // hatching: heavier towards the lower right
        {
            const float half = std::sqrt (std::max (0.0f, r * r - y * y)), low = (y / r + 1) * 0.5f;
            cutLine (g, { c.x - half * (0.15f + low * 0.85f) + (1 - low) * half * 0.9f, c.y + y }, { c.x + half * 1.05f, c.y + y + r * 0.05f }, gap * (0.35f + low * 0.75f));
        }
    }
    g.setColour (ink); g.strokePath (body, juce::PathStrokeType (std::max (1.3f, r * 0.055f)));
    const float cap = r * 0.62f;
    g.setColour (paper); g.fillEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2); g.setColour (ink);
    const int rays = (int) (cap * 3.4f);
    for (int i = 0; i < rays; ++i)                   // spun metal: two bright fans, two dark
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / (float) rays, dark = std::pow (0.5f - 0.5f * std::cos (2 * (a - 0.75f * juce::MathConstants<float>::pi - juce::MathConstants<float>::halfPi)), 1.6f) * (0.55f + 0.45f * std::sin (a - 0.6f));
        if (dark > 0.08f) cutLine (g, turned (c, a, cap * 0.12f), turned (c, a, cap * 0.97f), dark * 2.0f);
    }
    g.drawEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2, std::max (1.0f, r * 0.04f));
    const auto from = turned (c, angle, r * 0.22f), to = turned (c, angle, r * 0.93f); const float w = std::max (2.2f, r * 0.10f);
    juce::Path line; line.startNewSubPath (from); line.lineTo (to);
    g.setColour (ink); g.strokePath (line, juce::PathStrokeType (w * 2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (paper); g.strokePath (line, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// each model's emblem, drawn in a 100 x 100 square: line for the drawing, fill for what is solid, lit for what glows
inline void drawEmblem (juce::Graphics& g, int m, juce::Rectangle<float> box, juce::Colour line, juce::Colour fill, juce::Colour lit, bool fine)
{
    juce::Graphics::ScopedSaveState save (g);
    const float s = std::min (box.getWidth(), box.getHeight()) / 100.0f;
    g.addTransform (juce::AffineTransform::scale (s).translated (box.getCentreX() - 50 * s, box.getCentreY() - 50 * s));
    const float w = fine ? 2.2f : 5.0f;
    auto shape = [&] (const juce::Path& p, juce::Colour f) { g.setColour (f); g.fillPath (p); g.setColour (line); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved)); };
    auto stroke = [&] (P a, P b, float k = 1) { g.setColour (line); g.drawLine ({ a, b }, w * k); };
    auto hatch = [&] (float x0, float x1, float y0, float y1, int n) { if (! fine) return; g.setColour (line); for (int i = 0; i < n; ++i) { const float t = (float) i / (float) std::max (1, n - 1); cutLine (g, { x0 + (x1 - x0) * t * 0.4f, y0 + (y1 - y0) * t }, { x1, y0 + (y1 - y0) * t }, 1.5f); } };
    auto arc = [&] (P c, float r, float a, float b, juce::Colour k, float t) { juce::Path p; p.addCentredArc (c.x, c.y, r, r, 0, a, b, true); g.setColour (k); g.strokePath (p, juce::PathStrokeType (t)); };
    auto disc = [&] (P c, float r, juce::Colour f) { juce::Path p; p.addEllipse (c.x - r, c.y - r, r * 2, r * 2); shape (p, f); };
    switch (m)
    {
        case mSingle:           // a valve
        {
            juce::Path p; p.startNewSubPath (30, 78); p.lineTo (30, 34); p.cubicTo (30, 14, 46, 18, 48, 6); p.lineTo (52, 6); p.cubicTo (54, 18, 70, 14, 70, 34); p.lineTo (70, 78); p.closeSubPath(); shape (p, fill);
            juce::Path e; e.addRoundedRectangle (40, 34, 20, 32, 3); shape (e, lit); hatch (52, 60, 38, 62, 7);
            stroke ({ 44, 66 }, { 44, 78 }); stroke ({ 56, 66 }, { 56, 78 }); juce::Path b; b.addRectangle (27, 78, 46, 10); shape (b, line); for (float x : { 34.0f, 44.0f, 56.0f, 66.0f }) stroke ({ x, 88 }, { x, 96 });
            break;
        }
        case mMeasure:          // a rule and its pointer
        {
            juce::Path p; p.addRectangle (30, 6, 26, 88); shape (p, fill);
            for (int i = 0; i <= 10; ++i) if (fine || i % 2 == 0) stroke ({ 30, 12 + 7.6f * (float) i }, { i % 5 == 0 ? 47.0f : 39.0f, 12 + 7.6f * (float) i }, 0.8f);
            juce::Path a; a.addTriangle (56, 42, 82, 30, 82, 54); shape (a, lit);
            break;
        }
        case mLathe:            // a disc under the cutter
            disc ({ 46, 56 }, 38, fill); if (fine) for (float r : { 33.0f, 29.0f, 25.0f, 21.0f, 17.0f }) arc ({ 46, 56 }, r, 0.3f, 5.6f, line, 1.3f); disc ({ 46, 56 }, 12, lit); disc ({ 46, 56 }, 2, line);
            stroke ({ 92, 8 }, { 66, 34 }, 2.4f); stroke ({ 66, 34 }, { 62, 44 }, 1.4f); break;
        case mBroadcast:        // a mast and its waves
        {
            stroke ({ 50, 30 }, { 30, 94 }, 1.3f); stroke ({ 50, 30 }, { 70, 94 }, 1.3f); for (int i = 0; i < 4; ++i) { const float y = 42 + 15 * (float) i, h = (y - 30) * 0.3125f, k = (y - 15) * 0.3125f; stroke ({ 50 - h, y }, { 50 + h, y }, 0.8f); if (fine) { stroke ({ 50 - h, y }, { 50 + k, y + 15 }, 0.6f); stroke ({ 50 + h, y }, { 50 - k, y + 15 }, 0.6f); } }
            for (float r : { 16.0f, 27.0f, 38.0f }) { arc ({ 50, 26 }, r, 0.9f, 2.2f, lit, w * 1.3f); arc ({ 50, 26 }, r, -2.2f, -0.9f, lit, w * 1.3f); } disc ({ 50, 26 }, 6, lit); break;
        }
        case mSummit:           // a mountain
        {
            juce::Path p; p.startNewSubPath (4, 88); p.lineTo (32, 46); p.lineTo (40, 54); p.lineTo (58, 14); p.lineTo (96, 88); p.closeSubPath(); shape (p, fill); hatch (62, 88, 46, 86, 11);
            juce::Path c; c.startNewSubPath (58, 14); c.lineTo (46, 41); c.lineTo (54, 36); c.lineTo (60, 44); c.lineTo (66, 36); c.lineTo (71, 39); c.closeSubPath(); shape (c, lit); break;
        }
        case mFoxglove:         // a spire of bells
        {
            juce::Path st; st.startNewSubPath (48, 96); st.quadraticTo (54, 50, 48, 6); g.setColour (line); g.strokePath (st, juce::PathStrokeType (w * 1.3f));
            for (int i = 0; i < 5; ++i) { const float y = 16 + 14 * (float) i, k = 0.5f + 0.14f * (float) i, sx = i % 2 ? 1.0f : -1.0f; juce::Path b; b.startNewSubPath (50, y); b.quadraticTo (50 + sx * 22 * k, y - 4 * k, 50 + sx * 30 * k, y + 16 * k); b.quadraticTo (50 + sx * 20 * k, y + 24 * k, 50 + sx * 14 * k, y + 19 * k); b.quadraticTo (50 + sx * 8 * k, y + 10 * k, 50, y); b.closeSubPath(); shape (b, i % 2 ? lit : fill); }
            break;
        }
        case mClearwater:       // a drop
        {
            juce::Path p; p.startNewSubPath (50, 6); p.cubicTo (60, 30, 80, 46, 80, 66); p.cubicTo (80, 104, 20, 104, 20, 66); p.cubicTo (20, 46, 40, 30, 50, 6); shape (p, lit);
            if (fine) { arc ({ 50, 66 }, 22, 1.7f, 3.0f, line, 2.4f); arc ({ 50, 66 }, 16, 1.8f, 2.9f, line, 1.6f); } break;
        }
        case mThorn3: case mThorn4:   // a stone bridge over the beck
        {
            const int n = m == mThorn3 ? 3 : 4; juce::Path p; p.setUsingNonZeroWinding (false); p.startNewSubPath (2, 74); p.lineTo (2, 38); p.quadraticTo (50, 22, 98, 38); p.lineTo (98, 74); p.closeSubPath();
            const float each = 92.0f / (float) n, a = each * 0.36f; juce::Path holes;
            for (int i = 0; i < n; ++i) { const float x = 4 + each * ((float) i + 0.5f); juce::Path h; h.startNewSubPath (x - a, 75); h.lineTo (x - a, 58); h.addCentredArc (x, 58, a, a, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi); h.lineTo (x + a, 75); h.closeSubPath(); holes.addPath (h); }
            shape (p, fill); shape (holes, lit); for (int i = 0; i < (fine ? 3 : 1); ++i) { g.setColour (line); cutLine (g, { 6.0f + 8 * (float) i, 82.0f + 6 * (float) i }, { 94.0f - 8 * (float) i, 82.0f + 6 * (float) i }, w * 1.2f); } break;
        }
        case mModern: case mClassic:  // a ridge, by day and by night
        {
            if (m == mModern) { disc ({ 62, 32 }, 16, lit); if (fine) for (int i = 0; i < 12; ++i) { const float a = 0.5236f * (float) i; g.setColour (lit); g.drawLine ({ turned ({ 62, 32 }, a, 21), turned ({ 62, 32 }, a, 28) }, 2.4f); } }
            else { juce::Path moon; moon.startNewSubPath (58, 8); moon.cubicTo (86, 12, 86, 50, 58, 52); moon.cubicTo (72, 42, 72, 18, 58, 8); moon.closeSubPath(); shape (moon, lit); if (fine) for (P q : { P (22, 16), P (36, 30), P (88, 14) }) { g.setColour (lit); g.fillEllipse (q.x - 1.8f, q.y - 1.8f, 3.6f, 3.6f); } }
            juce::Path p; p.startNewSubPath (2, 92); p.lineTo (2, 64); p.lineTo (18, 52); p.lineTo (30, 62); p.lineTo (46, 44); p.lineTo (62, 64); p.lineTo (76, 54); p.lineTo (98, 72); p.lineTo (98, 92); p.closeSubPath(); shape (p, fill); hatch (50, 92, 66, 88, 6); break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------- widgets
inline juce::String valueText (int id, float v)
{
    const auto& c = table().c[(size_t) id];
    if (c.kind == Kind::toggle) return v > 0.5f ? "On" : "Off";
    if (c.kind == Kind::step)
    {
        const juce::String s (c.steps[(size_t) std::clamp ((int) std::lround (v), 0, (int) c.steps.size() - 1)]);
        if (c.unit == "dB") return s + " dB";
        return s == "Off" || s == "Both" || c.id == "model" ? s : s.endsWith ("k") ? s.dropLastCharacters (1) + " kHz" : s + " Hz";
    }
    if (c.unit == "dB") return (v > 0.04f && c.lo < 0 ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB";
    if (c.unit == "%") return juce::String ((int) std::lround (v)) + "%";
    if (c.id == "foxglove_fader") { const double d = faderDb (v); return d < -100 ? "Closed" : (d > 0.04 ? "+" : "") + juce::String (std::abs (d) < 0.05 ? 0.0 : d, 1) + " dB"; }
    return juce::String (v, 1);
}
inline juce::String helpText (int id)
{
    const juce::String s (table().c[(size_t) id].id), local = s.fromFirstOccurrenceOf ("_", false, false);
    if (s == "input") return "Level into the preamp";
    if (s == "right") return "Drives the right channel harder or softer than the left";
    if (s == "colour") return "How much the circuit distorts: 100% is the model as designed, 0% is clean until it clips";
    if (s == "output") return "Level after the preamp";
    if (s == "auto") return "Turns the output down as the gain goes up, so you hear the tone change and not the volume";
    if (s == "polarity") return "Flips the signal upside down";
    if (s == "hiss") return "Adds the noise a real unit has at this gain";
    if (s == "classic_tap") return "Works the amplifier 9.5 dB harder for the same output level";
    if (local == "gain") return "Gain. The higher it is, the harder the circuit works and the more colour it adds";
    if (local == "pad") return "20 dB less into the preamp";
    if (local == "lowz") return "A heavier load on the microphone: slightly softer highs";
    if (local == "band") return "The broadcast band limits, 40 Hz to 15 kHz";
    if (local == "soft") return "A gentle roll-off from 3 kHz, 6 dB down at 15 kHz";
    if (local == "eq") return "Switches the EQ bands in and out; the cuts stay";
    if (local == "lmq" || local == "hmq") return "A narrower band";
    if (local == "lb" || local == "hb") return "A bell in place of the shelf";
    if (local == "fader") return "The desk's own output fader; 6.5 is unity";
    return {};
}

struct Place { int id; float x, y, d; bool caption = true; };      // a control's centre on the face and, for a knob, its diameter

class Knob final : public juce::Slider
{
public:
    Knob (Place p, const Fonts& f, juce::Colour letters) : id (p.id), d (p.d), fonts (f), lettering (letters), c (table().c[(size_t) p.id])
    {
        setSliderStyle (RotaryHorizontalVerticalDrag); setTextBoxStyle (NoTextBox, false, 0, 0);
        setRange (c.lo, c.hi, c.kind == Kind::step ? 1.0 : c.unit == "%" ? 1.0 : 0.1);
        setDoubleClickReturnValue (true, c.def); setMouseDragSensitivity (c.kind == Kind::step && c.steps.size() < 12 ? 130 : 220);
        setTitle (c.name); setTooltip (helpText (id)); setWantsKeyboardFocus (true);
        if (c.kind == Kind::step)
        {
            const bool many = c.steps.size() > 16;
            for (auto& s : c.steps) marks.add (many && juce::String (s).getIntValue() % 10 != 0 ? juce::String() : juce::String (s));
        }
        else if (c.unit == "dB" && c.lo > 0) for (int v = (int) c.lo; v <= (int) c.hi; v += 5) marks.add (juce::String (v));
        else if (c.unit.empty()) for (int v = 0; v <= (int) c.hi; ++v) marks.add (juce::String (v));
        setBounds (juce::Rectangle<float> (p.d + 56, p.d + 58).withCentre ({ p.x, p.y + 6 }).toNearestInt());
    }
    juce::String getTextFromValue (double v) override { return valueText (id, (float) v); }
    bool hitTest (int x, int y) override { return centre().getDistanceFrom ({ (float) x, (float) y }) <= d * 0.5f + 6; }
    void mouseEnter (const juce::MouseEvent& e) override { over = true; repaint(); juce::Slider::mouseEnter (e); }
    void mouseExit (const juce::MouseEvent& e) override { over = false; repaint(); juce::Slider::mouseExit (e); }
    void paint (juce::Graphics& g) override
    {
        const auto m = centre(); const float r = d * 0.5f, angle = ((float) valueToProportionOfLength (getValue()) * 2 - 1) * kSweep;
        g.setColour (lettering);
        const int n = marks.isEmpty() ? 11 : marks.size(); const float size = d > 70 ? 12.5f : 10.5f;
        g.setFont (Fonts::of (fonts.label, size));
        for (int i = 0; i < n; ++i)
        {
            const float a = ((float) i / (float) (n - 1) * 2 - 1) * kSweep; const bool named = marks.isEmpty() ? i % 5 == 0 : marks[i].isNotEmpty(), here = c.kind == Kind::step && i == (int) std::lround (getValue());
            g.drawLine ({ turned (m, a, r + 4), turned (m, a, r + (named ? 8.5f : 6.5f)) }, named ? 1.7f : 1.0f);
            if (! marks.isEmpty() && named)
            {
                const auto at = turned (m, a, r + 8.5f + size * 0.72f); const auto box = juce::Rectangle<float> (26, size + 2).withCentre (at);
                g.setColour (here ? lettering : lettering.withAlpha (0.72f)); g.drawText (marks[i], box, juce::Justification::centred, false);
                if (here) g.fillRect (juce::Rectangle<float> (std::min (20.0f, 5.0f * (float) marks[i].length()), 1.4f).withCentre ({ at.x, at.y + size * 0.52f }));
                g.setColour (lettering);
            }
        }
        drawKnob (g, m, r, angle);
        if (hasKeyboardFocus (false)) { g.setColour (lettering.withAlpha (0.6f)); g.drawEllipse (m.x - r - 2.5f, m.y - r - 2.5f, d + 5, d + 5, 1.2f); }
        g.setColour (lettering); g.setFont (Fonts::of (fonts.title, d > 70 ? 17.0f : 13.5f));
        const juce::String text = over || isMouseButtonDown() ? valueText (id, (float) getValue()) : juce::String (c.label);
        g.drawText (text, juce::Rectangle<float> (0, m.y + r + (marks.isEmpty() ? 5.0f : 9.0f), (float) getWidth(), 18), juce::Justification::centred, false);
    }
    const int id;
private:
    P centre() const { return { (float) getWidth() * 0.5f, (float) getHeight() * 0.5f - 6 }; }
    const float d; const Fonts& fonts; const juce::Colour lettering; const Control& c; juce::StringArray marks; bool over = false;
};

class Lamp final : public juce::ToggleButton
{
public:
    Lamp (Place p, const Fonts& f, juce::Colour letters) : id (p.id), fonts (f), lettering (letters)
    {
        const auto& c = table().c[(size_t) p.id]; setButtonText (c.label); setTitle (c.name); setTooltip (helpText (id)); setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setBounds (juce::Rectangle<float> (96, 26).withCentre ({ p.x, p.y }).toNearestInt());
    }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto font = Fonts::of (fonts.title, 13.5f); const float text = juce::GlyphArrangement::getStringWidth (font, getButtonText()), all = 20 + 6 + text, x = ((float) getWidth() - all) * 0.5f, y = (float) getHeight() * 0.5f;
        const juce::Rectangle<float> bulb (x, y - 9, 18, 18); const bool on = getToggleState();
        if (on) { g.setGradientFill (juce::ColourGradient (colour::light.withAlpha (0.65f), bulb.getCentre(), colour::light.withAlpha (0.0f), bulb.getCentre().translated (15, 0), true)); g.fillEllipse (bulb.expanded (6)); }
        g.setColour (on ? colour::light : colour::ink.interpolatedWith (colour::paper, 0.22f)); g.fillEllipse (bulb);
        g.setColour (lettering.getBrightness() > 0.5f ? lettering : colour::ink); g.drawEllipse (bulb, hasKeyboardFocus (false) ? 3.2f : 2.2f);
        g.setColour (lettering.withAlpha (over ? 1.0f : 0.9f)); g.setFont (font); g.drawText (getButtonText(), juce::Rectangle<float> (x + 25, 0, text + 4, (float) getHeight()), juce::Justification::centredLeft, false);
    }
    const int id;
private:
    const Fonts& fonts; const juce::Colour lettering;
};

// the row of models
class Tabs final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Tabs (const Fonts& f) : fonts (f) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTitle ("Model"); setWantsKeyboardFocus (true); }
    std::function<void (int)> onPick;
    void show (int m) { if (m != model) { model = m; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        using namespace colour;
        for (int m = 0; m < kModels; ++m)
        {
            const auto r = tab (m); const bool on = m == model, hot = m == over;
            g.setColour (on ? ink : hot ? paper : paper.withAlpha (0.55f)); g.fillRoundedRectangle (r, 4); g.setColour (ink); g.drawRoundedRectangle (r, 4, on || hasKeyboardFocus (false) ? 2.0f : 1.2f);
            const auto line = on ? paper : ink; drawEmblem (g, m, juce::Rectangle<float> (24, 24).withCentre ({ r.getCentreX(), r.getY() + 16 }), line, on ? ink : paper, on ? light : fog, false);
            const juce::String name (models()[(size_t) m].name); const auto a = name.upToFirstOccurrenceOf (" ", false, false), b = name.fromFirstOccurrenceOf (" ", false, false);
            g.setColour (line); g.setFont (Fonts::of (fonts.title, 12.0f));
            if (b.isEmpty()) g.drawText (a, r.withTrimmedTop (30), juce::Justification::centred, false);
            else { g.drawText (a, r.withTrimmedTop (28).withHeight (14), juce::Justification::centred, false); g.drawText (b, r.withTrimmedTop (41).withHeight (14), juce::Justification::centred, false); }
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int m = at (e.position); if (m != over) { over = m; setTooltip (m >= 0 ? juce::String (models()[(size_t) m].type) + ". " + models()[(size_t) m].about : juce::String()); repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { if (const int m = at (e.position); m >= 0 && onPick) onPick (m); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        const int step = k == juce::KeyPress::rightKey ? 1 : k == juce::KeyPress::leftKey ? -1 : 0;
        if (step == 0 || ! onPick) return false;
        onPick ((model + step + kModels) % kModels); return true;
    }
private:
    juce::Rectangle<float> tab (int m) const { const float w = (float) getWidth() / (float) kModels; return juce::Rectangle<float> (w * (float) m, 0, w, (float) getHeight()).reduced (2, 1); }
    int at (P p) const { for (int m = 0; m < kModels; ++m) if (tab (m).contains (p)) return m; return -1; }
    const Fonts& fonts; int model = 0, over = -1;
};

// the arched window: rings of light grow with the level in the circuit, and turn red as it clips
class Window final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Window() { setTooltip ("How hard the circuit is working: the rings fill as it nears its limit and turn red when it clips"); }
    void show (int m) { model = m; level = 0; repaint(); }
    void feed (float peak)       // peak against the clip level
    {
        const float db = (float) gainToDb (peak), to = juce::jlimit (0.0f, 1.0f, (db + 42) / 42), was = level;
        level = to > level ? to : std::max (to, level - 0.035f); hold = db > -1.0f ? 12 : std::max (0, hold - 1);
        if (std::abs (was - level) > 0.002f || hold != drawnHold) { drawnHold = hold; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        using namespace colour;
        const auto r = getLocalBounds().toFloat().reduced (3); const auto p = arched (r, r.getWidth() * 0.32f);
        g.setColour (ink); g.fillPath (p);
        {
            juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (p);
            const P c (r.getCentreX(), r.getY() + r.getHeight() * 0.54f); const float most = r.getHeight() * 0.62f; const int n = 26;
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) (i + 1) / (float) n, q = most * (0.22f + 0.78f * t), glow = juce::jlimit (0.0f, 1.0f, (level - t * 0.92f) * 9 + 0.5f);
                g.setColour (paper.withAlpha (0.16f).interpolatedWith (hold > 0 && t > 0.7f ? hot.brighter (0.4f) : light, glow)); g.drawEllipse (c.x - q, c.y - q, q * 2, q * 2, 1.0f + 0.7f * glow);
            }
            const float size = std::min (r.getWidth(), r.getHeight()) * 0.72f;
            // emblems made of lines rather than solid shapes are drawn light on the dark window
            drawEmblem (g, model, juce::Rectangle<float> (size, size).withCentre (c), model == mBroadcast || model == mFoxglove ? paper : ink, model == mFoxglove ? paper.darker (0.15f) : paper, paper.interpolatedWith (hold > 0 ? hot.brighter (0.5f) : light, 0.25f + 0.75f * level), true);
        }
        g.setColour (ink); g.strokePath (p, juce::PathStrokeType (3)); g.setColour (paper.withAlpha (0.5f)); g.strokePath (arched (r.reduced (4), r.getWidth() * 0.30f), juce::PathStrokeType (1));
    }
private:
    int model = 0, hold = 0, drawnHold = 0; float level = 0;
};

class Meter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Meter (juce::String n, const Fonts& f) : name (std::move (n)), fonts (f) { setTooltip (name + " level, dBFS peak. Click to clear the reading"); }
    void feed (float peak)
    {
        const float db = (float) gainToDb (peak); shown = std::max (db, shown - 1.4f); highest = std::max (highest, db); repaint();
    }
    void mouseDown (const juce::MouseEvent&) override { highest = -100; repaint(); }
    void paint (juce::Graphics& g) override
    {
        using namespace colour;
        auto r = getLocalBounds().toFloat(); const auto label = r.removeFromBottom (15), top = r.removeFromTop (14); const auto bar = r.withSizeKeepingCentre (16, r.getHeight() - 4);
        g.setColour (ink); g.fillRoundedRectangle (bar.expanded (2), 3);
        const float t = juce::jlimit (0.0f, 1.0f, (shown + 60) / 66), zero = 60.0f / 66;
        g.setColour (light); g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * std::min (t, zero))); if (t > zero) { g.setColour (hot); g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * t).withBottom (bar.getBottom() - bar.getHeight() * zero)); }
        g.setColour (ink); for (int d = -48; d <= 0; d += 12) { const float y = bar.getBottom() - bar.getHeight() * ((float) d + 60) / 66; g.drawLine (bar.getRight() + 4, y, bar.getRight() + (d == 0 ? 11.0f : 8.0f), y, d == 0 ? 1.8f : 1.0f); }
        for (float y = bar.getY() + 2; y < bar.getBottom(); y += 3) g.fillRect (bar.getX(), y, bar.getWidth(), 0.8f);      // engraved
        g.setFont (Fonts::of (fonts.title, 12.5f)); g.drawText (name, label, juce::Justification::centred, false);
        g.setColour (highest > 0 ? hot : ink); g.setFont (Fonts::of (fonts.label, 12)); g.drawText (highest < -99 ? juce::String ("-") : juce::String (highest, 1), top, juce::Justification::centred, false);
    }
private:
    const juce::String name; const Fonts& fonts; float shown = -100, highest = -100;
};

// ---------------------------------------------------------------- where everything is
inline juce::Rectangle<int> windowOf (int m)
{
    if (m == mThorn3 || m == mThorn4) return { 56, 214, 118, 206 };
    if (m == mFoxglove || m == mLathe || m == mBroadcast) return { 436, 214, 128, 216 };
    return { 430, 208, 140, 226 };
}
inline std::vector<Place> placesOf (int m)
{
    auto o = [m] (int i) { return param (m, i); };
    switch (m)
    {
        case mSingle:     return { { o (cGain), 260, 312, 116 }, { o (cSingleCut), 740, 312, 84 } };
        case mMeasure:    return { { o (cGain), 260, 312, 124 } };
        case mLathe:      return { { o (cGain), 250, 312, 116 }, { o (cLatheLow), 672, 312, 80 }, { o (cLatheHigh), 838, 312, 80 } };
        case mBroadcast:  return { { o (cGain), 250, 312, 116 }, { o (cCastFilter), 700, 312, 84 }, { o (cCastSoft), 856, 288, 0 }, { o (cCastBand), 856, 334, 0 } };
        case mSummit:     return { { o (cGain), 260, 312, 124 }, { o (cSummitCut), 700, 312, 76 }, { o (cSummitZ), 850, 312, 0 } };
        case mFoxglove:   return { { o (cGain), 190, 312, 108 }, { o (cFoxFine), 344, 312, 70 }, { o (cFoxFader), 672, 312, 96 }, { o (cFoxZ), 838, 312, 0 } };
        case mClearwater: return { { o (cGain), 260, 312, 124 } };
        case mThorn3:
            return { { o (cGain), 268, 300, 92 }, { o (cThornZ), 232, 420, 0 }, { o (cThornEq), 312, 420, 0 }, { o (cThornLowCut), 422, 268, 56 }, { o (cThornHighCut), 422, 388, 56 },
                     { o (c3Low), 562, 268, 60 }, { o (c3LowF), 562, 388, 56 }, { o (c3Mid), 706, 268, 60 }, { o (c3MidF), 706, 388, 56 }, { o (c3High), 850, 268, 60 } };
        case mThorn4:
            return { { o (cGain), 262, 300, 92 }, { o (cThornZ), 226, 420, 0 }, { o (cThornEq), 306, 420, 0 }, { o (cThornLowCut), 402, 258, 50 }, { o (cThornHighCut), 402, 368, 50 },
                     { o (c4Low), 522, 258, 54 }, { o (c4LowF), 522, 368, 50 }, { o (c4LowBell), 522, 438, 0 }, { o (c4Lm), 642, 258, 54 }, { o (c4LmF), 642, 368, 50 }, { o (c4LmQ), 642, 438, 0 },
                     { o (c4Hm), 762, 258, 54 }, { o (c4HmF), 762, 368, 50 }, { o (c4HmQ), 762, 438, 0 }, { o (c4High), 882, 258, 54 }, { o (c4HighF), 882, 368, 50 }, { o (c4HighBell), 882, 438, 0 } };
        case mModern:     return { { o (cGain), 260, 312, 124 }, { o (cRidgePad), 740, 312, 0 } };
        case mClassic:    return { { o (cGain), 260, 312, 124 }, { o (cRidgePad), 740, 288, 0 }, { o (cRidgeTap), 740, 336, 0 } };
        default:          return {};
    }
}
inline std::vector<Place> sharedPlaces()
{
    return { { pInput, 140, 536, 50 }, { pRight, 240, 536, 50 }, { pColour, 340, 536, 50 }, { pAuto, 482, 540, 0 }, { pPolarity, 594, 540, 0 }, { pHiss, 694, 540, 0 }, { pOutput, 856, 536, 50 } };
}

// ---------------------------------------------------------------- the whole face
class Face final : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1000, H = 610;
    Face (Processor& p, Controls& c) : engine (p), controls (c), look (fonts), tabs (fonts), inMeter ("In", fonts), outMeter ("Out", fonts)
    {
        setLookAndFeel (&look); setSize (W, H); back.owner = this;
        addAndMakeVisible (back); back.setBounds (getLocalBounds()); back.setInterceptsMouseClicks (false, false); back.setBufferedToImage (true);
        addAndMakeVisible (tabs); tabs.setBounds (16, 48, W - 32, 58); tabs.onPick = [this] (int m) { controls.tap (pModel, (float) m); refresh(); };
        addAndMakeVisible (window); addAndMakeVisible (inMeter); addAndMakeVisible (outMeter); inMeter.setBounds (28, 498, 56, 100); outMeter.setBounds (W - 84, 498, 56, 100);
        build (sharedPlaces(), colour::ink, sharedKnobs, sharedLamps);
        refresh(); startTimerHz (30);
    }
    ~Face() override { setLookAndFeel (nullptr); }

    // the controls as they are now (automation, presets)
    void refresh()
    {
        const int m = (int) std::lround (controls.get (pModel));
        if (m != model)
        {
            model = m; modelKnobs.clear(); modelLamps.clear(); tabs.show (m); window.show (m); window.setBounds (windowOf (m));
            build (placesOf (m), juce::Colour (themeOf (m).lettering), modelKnobs, modelLamps); back.repaint();
        }
        for (auto* list : { &sharedKnobs, &modelKnobs }) for (auto& k : *list) if (! k->isMouseButtonDown()) k->setValue (controls.get (k->id), juce::dontSendNotification);
        for (auto* list : { &sharedLamps, &modelLamps }) for (auto& l : *list) l->setToggleState (controls.get (l->id) > 0.5f, juce::dontSendNotification);
    }
    void meters() { inMeter.feed (engine.inPeak.exchange (0)); outMeter.feed (engine.outPeak.exchange (0)); window.feed (engine.heatPeak.exchange (0)); }
    int shownModel() const { return model; }
    const std::vector<std::unique_ptr<Knob>>& knobs() const { return modelKnobs; }
    static juce::Rectangle<int> presetArea() { return { 520, 12, 464, 26 }; }       // the plugin puts its preset bar here
    Look& lookAndFeel() { return look; }

private:
    struct Back final : juce::Component { Face* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintBack (g); } };

    void timerCallback() override { refresh(); meters(); }
    void build (const std::vector<Place>& places, juce::Colour letters, std::vector<std::unique_ptr<Knob>>& knobList, std::vector<std::unique_ptr<Lamp>>& lamps)
    {
        for (auto& p : places)
        {
            const int id = p.id;
            if (table().c[(size_t) id].kind == Kind::toggle)
            {
                auto l = std::make_unique<Lamp> (p, fonts, letters); auto* raw = l.get();
                l->onClick = [this, raw, id] { controls.tap (id, raw->getToggleState() ? 1.0f : 0.0f); };
                addAndMakeVisible (*l); lamps.push_back (std::move (l));
            }
            else
            {
                auto k = std::make_unique<Knob> (p, fonts, letters); auto* raw = k.get();
                k->onDragStart = [this, id] { dragging = true; controls.begin (id); };
                k->onDragEnd = [this, id] { dragging = false; controls.end (id); };
                k->onValueChange = [this, raw, id] { if (dragging) controls.set (id, (float) raw->getValue()); else controls.tap (id, (float) raw->getValue()); };
                addAndMakeVisible (*k); knobList.push_back (std::move (k));
            }
        }
    }

    void paintBack (juce::Graphics& g)
    {
        using namespace colour;
        juce::Random rnd (11);
        g.fillAll (fog);
        for (int i = 0; i < 900; ++i) { const float x = rnd.nextFloat() * W, y = rnd.nextFloat() * H; g.setColour ((i & 1 ? ink : paper).withAlpha (0.05f)); g.fillRect (x, y, 20 + 90 * rnd.nextFloat(), 1.0f); }
        g.setColour (ink); g.setFont (Fonts::of (fonts.title, 32)); g.drawText ("PreAmble", 18, 6, 180, 38, juce::Justification::centredLeft, false);
        g.setFont (Fonts::of (fonts.caps, 13)); g.drawText ("Eleven Microphone Preamps", 148, 14, 240, 24, juce::Justification::centredLeft, false);

        // the panel: a wooden frame with an arched top, a painted plate inside
        const juce::Rectangle<float> frame (16, 116, W - 32, 366); const auto outer = arched (frame, 26), inner = arched (frame.reduced (17).withTrimmedBottom (-2), 24), rule = arched (frame.reduced (23).withTrimmedBottom (-2), 23);
        const auto th = themeOf (std::max (0, model)); const juce::Colour plate (th.panel), letters (th.lettering);
        g.setColour (wood); g.fillPath (outer);
        {
            juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (outer); g.setColour (ink);
            for (int i = 0; i < 1500; ++i)
            {
                const float x = frame.getX() + rnd.nextFloat() * frame.getWidth(), y = frame.getY() + rnd.nextFloat() * frame.getHeight(), len = 14 + 46 * rnd.nextFloat(), w = 0.5f + 1.2f * rnd.nextFloat();
                const bool side = x < frame.getX() + 17 || x > frame.getRight() - 17;
                if (! side && x + len > frame.getRight() - 17) continue;      // the rails end at the posts
                cutLine (g, { x, y }, side ? P (x + rnd.nextFloat() * 2 - 1, y + len) : P (x + len, y + rnd.nextFloat() * 3 - 1.5f), w);
            }
        }
        g.setColour (ink); g.strokePath (outer, juce::PathStrokeType (3)); g.setColour (plate); g.fillPath (inner);
        {
            juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (inner);
            for (int i = 0; i < 1300; ++i) { g.setColour ((i & 1 ? juce::Colours::black : juce::Colours::white).withAlpha (0.045f)); g.fillRect (frame.getX() + rnd.nextFloat() * frame.getWidth(), frame.getY() + rnd.nextFloat() * frame.getHeight(), 10 + 60 * rnd.nextFloat(), 1.0f); }
        }
        g.setColour (ink); g.strokePath (inner, juce::PathStrokeType (3)); g.setColour (letters.withAlpha (0.85f)); g.strokePath (rule, juce::PathStrokeType (1.3f));
        for (P c : { P (54, 174), P (W - 54, 174), P (54, 448), P (W - 54, 448) })
        {
            g.setColour (paper); g.fillEllipse (c.x - 6, c.y - 6, 12, 12); g.setColour (ink); g.drawEllipse (c.x - 6, c.y - 6, 12, 12, 1.6f); const float a = c.x * 0.013f + c.y * 0.031f; g.drawLine ({ turned (c, a, 5), turned (c, a, -5) }, 1.8f);
        }
        if (model < 0) return;
        const auto& info = models()[(size_t) model];
        g.setColour (letters); g.setFont (Fonts::of (fonts.title, 38)); g.drawText (info.name, 200, 138, 600, 40, juce::Justification::centred, false);
        g.setFont (Fonts::of (fonts.caps, 15)); g.drawText (info.type, 200, 176, 600, 20, juce::Justification::centred, false);
        if (model == mThorn3 || model == mThorn4)       // the EQ's columns
        {
            g.setColour (letters.withAlpha (0.4f)); const auto xs = model == mThorn3 ? std::vector<float> { 346, 492, 634, 778 } : std::vector<float> { 340, 462, 582, 702, 822 };
            for (float x : xs) cutLine (g, { x, 214 }, { x, 450 }, 1.8f);
        }
        if (placesOf (model).size() == 1)               // nothing but gain: say what the rest of the panel is for
        {
            g.setColour (letters); g.setFont (Fonts::of (fonts.caps, 15)); g.drawFittedText (info.about, { 630, 262, 260, 100 }, juce::Justification::centred, 5, 1.0f);
        }
    }

    Processor& engine; Controls& controls; Fonts fonts; Look look; Back back; Tabs tabs; Window window; Meter inMeter, outMeter;
    std::vector<std::unique_ptr<Knob>> sharedKnobs, modelKnobs; std::vector<std::unique_ptr<Lamp>> sharedLamps, modelLamps;
    int model = -1; bool dragging = false;
};
}
