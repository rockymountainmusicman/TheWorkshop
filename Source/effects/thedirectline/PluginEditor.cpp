#include "PluginEditor.h"
#include "Fonts.h"
#include "Emblem.h"

namespace dl
{
namespace
{
    using P = juce::Point<float>;
    const juce::Colour ink (0xff211e1a), paper (0xfff0e8d3), buff (0xffd8cba9), army (0xff566045), armyDark (0xff3f4833), walnut (0xff5b3a28), brass (0xffd9a441), light (0xffffc65c), red (0xffb3432b), dial (0xfff3deab);
    constexpr float sweep = 2.35f;       // knobs turn about 135 degrees each way

    P turned (P c, float angle, float r) { return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r }; }

    // a hand-cut line: thick in the middle and pointed at the ends
    void cutLine (juce::Graphics& g, P a, P b, float w)
    {
        const auto d = b - a;
        const float len = std::max (0.01f, d.getDistanceFromOrigin());
        const P n (-d.y / len * w * 0.5f, d.x / len * w * 0.5f), mid = a + d * 0.5f;
        juce::Path p;
        p.startNewSubPath (a); p.quadraticTo (mid + n * 2.0f, b); p.quadraticTo (mid - n * 2.0f, a); p.closeSubPath();
        g.fillPath (p);
    }

    // a tube, and a telephone receiver on its hook, in a 100 x 100 box
    void drawLine (juce::Graphics& g, juce::Rectangle<float> box, int line, float glow)
    {
        juce::Graphics::ScopedSaveState save (g);
        const float s = std::min (box.getWidth(), box.getHeight()) / 100.0f;
        g.addTransform (juce::AffineTransform::translation (-50.0f, -50.0f).scaled (s).translated (box.getCentreX(), box.getCentreY()));
        const juce::PathStrokeType stroke (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        if (line == tube)
        {
            if (glow > 0.0f)
                for (float r : { 58.0f, 48.0f, 38.0f }) { g.setColour (light.withAlpha (0.16f * glow)); g.fillEllipse (50 - r, 44 - r, r * 2, r * 2); }
            juce::Path glass; glass.startNewSubPath (28, 78); glass.lineTo (28, 30); glass.quadraticTo (28, 12, 46, 9); glass.lineTo (50, 3); glass.lineTo (54, 9); glass.quadraticTo (72, 12, 72, 30); glass.lineTo (72, 78); glass.closeSubPath();
            g.setColour (paper.interpolatedWith (light, 0.45f * glow)); g.fillPath (glass);
            g.setColour (brass.interpolatedWith (light, glow)); g.fillRect (38, 28, 24, 36);
            g.setColour (ink); g.drawRect (38.0f, 28.0f, 24.0f, 36.0f, 3.5f); g.strokePath (glass, stroke);
            for (float x : { 44.0f, 50.0f, 56.0f }) g.fillRect (x - 1.2f, 33.0f, 2.4f, 26.0f);
            g.fillRect (43.0f, 64.0f, 3.5f, 14.0f); g.fillRect (54.0f, 64.0f, 3.5f, 14.0f);
            g.fillRoundedRectangle (22, 76, 56, 14, 3.0f);
            for (float x : { 30.0f, 42.0f, 54.0f, 66.0f }) g.fillRect (x, 88.0f, 4.5f, 10.0f);
            for (int i = 0; i < 4; ++i) cutLine (g, { 66.0f, 32.0f + 9.0f * (float) i }, { 71.0f, 32.0f + 9.0f * (float) i }, 2.4f);
        }
        else
        {
            juce::Path grip, cups, base;                      // the receiver lies across the top of a desk telephone
            base.startNewSubPath (14, 92); base.quadraticTo (18, 56, 38, 46); base.lineTo (62, 46); base.quadraticTo (82, 56, 86, 92); base.closeSubPath();
            grip.startNewSubPath (10, 30); grip.quadraticTo (50, 2, 90, 30);
            cups.addRoundedRectangle (0, 26, 26, 17, 6); cups.addRoundedRectangle (74, 26, 26, 17, 6);
            g.setColour (ink); g.fillRect (34, 32, 7, 16); g.fillRect (59, 32, 7, 16);
            g.setColour (army.brighter (0.25f)); g.fillPath (base); g.setColour (ink); g.strokePath (base, stroke);
            g.strokePath (grip, juce::PathStrokeType (15.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); g.fillPath (cups);
            g.setColour (paper); g.fillEllipse (31, 53, 38, 34); g.setColour (ink); g.drawEllipse (31, 53, 38, 34, 3.5f);
            for (int i = 0; i < 9; ++i) { const auto p = turned ({ 50, 70 }, 0.7f * (float) i - 2.4f, 12.0f); g.fillEllipse (p.x - 2.2f, p.y - 2.2f, 4.4f, 4.4f); }
            g.fillEllipse (46.5f, 66.5f, 7, 7);
            for (int i = 0; i < 4; ++i) cutLine (g, { 74.0f + 1.5f * (float) i, 66.0f + 6.0f * (float) i }, { 82.0f + 1.0f * (float) i, 66.0f + 6.0f * (float) i }, 2.4f);
        }
    }

    void drawKnob (juce::Graphics& g, P c, float r, float angle)
    {
        juce::Path body;
        const int lobes = 14;
        for (int i = 0; i <= lobes * 8; ++i)
        {
            const float t = juce::MathConstants<float>::twoPi * (float) i / (float) (lobes * 8);
            const auto pt = turned (c, t + angle, r * (0.965f + 0.035f * std::cos (t * (float) lobes)));
            if (i == 0) body.startNewSubPath (pt); else body.lineTo (pt);
        }
        body.closeSubPath();
        g.setColour (ink); g.fillPath (body, juce::AffineTransform::translation (r * 0.05f, r * 0.08f));
        g.setColour (paper); g.fillPath (body);
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (body); g.setColour (ink);
            const float gap = std::max (1.9f, r * 0.075f);
            for (float y = -r; y < r; y += gap)      // hatching: heavier towards the lower right
            {
                const float half = std::sqrt (std::max (0.0f, r * r - y * y)), low = (y / r + 1.0f) * 0.5f;
                cutLine (g, { c.x - half * (0.15f + low * 0.85f) + (1.0f - low) * half * 0.9f, c.y + y },
                            { c.x + half * 1.05f, c.y + y + r * 0.05f }, gap * (0.35f + low * 0.75f));
            }
        }
        g.setColour (ink); g.strokePath (body, juce::PathStrokeType (std::max (1.3f, r * 0.055f)));
        const float cap = r * 0.62f;
        g.setColour (paper); g.fillEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2);
        g.setColour (ink);   g.drawEllipse (c.x - cap, c.y - cap, cap * 2, cap * 2, std::max (1.0f, r * 0.04f));
        for (float q : { 0.80f, 0.60f, 0.40f }) g.drawEllipse (c.x - cap * q, c.y - cap * q, cap * q * 2, cap * q * 2, 0.7f);

        juce::Path line;
        line.startNewSubPath (turned (c, angle, r * 0.22f)); line.lineTo (turned (c, angle, r * 0.93f));
        const float w = std::max (2.2f, r * 0.10f);
        g.setColour (ink);   g.strokePath (line, juce::PathStrokeType (w * 2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (light); g.strokePath (line, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

Fonts::Fonts()
{
    using namespace fontdata;
    title = juce::Typeface::createSystemTypefaceFor (abril, sizeof abril);
    caps  = juce::Typeface::createSystemTypefaceFor (spectral, sizeof spectral);
    label = juce::Typeface::createSystemTypefaceFor (barlow, sizeof barlow);
}

Look::Look (const Fonts& f) : fonts (f)
{
    setDefaultSansSerifTypeface (f.label);
    using C = juce::ComboBox; using B = juce::TextButton; using M = juce::PopupMenu; using T = juce::TooltipWindow; using A = juce::AlertWindow; using E = juce::TextEditor;
    setColour (C::backgroundColourId, paper); setColour (C::textColourId, ink); setColour (C::outlineColourId, ink); setColour (C::arrowColourId, ink);
    setColour (B::buttonColourId, paper); setColour (B::textColourOffId, ink); setColour (B::textColourOnId, ink);
    setColour (M::backgroundColourId, paper); setColour (M::textColourId, ink); setColour (M::headerTextColourId, ink.withAlpha (0.6f));
    setColour (M::highlightedBackgroundColourId, ink); setColour (M::highlightedTextColourId, paper);
    setColour (T::backgroundColourId, ink); setColour (T::textColourId, paper); setColour (T::outlineColourId, ink);
    setColour (A::backgroundColourId, paper); setColour (A::textColourId, ink); setColour (A::outlineColourId, ink);
    setColour (E::backgroundColourId, juce::Colours::white); setColour (E::textColourId, ink); setColour (E::outlineColourId, ink);
    setColour (juce::CaretComponent::caretColourId, ink);
}

// ---------------------------------------------------------------- controls
Knob::Knob (const juce::String& name, const juce::String& help, float diameter, const Fonts& f, float extra) : d (diameter), extraFrom (extra), fonts (f)
{
    setSliderStyle (RotaryHorizontalVerticalDrag);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setMouseDragSensitivity (220);
    setName (name); setTitle (name); setTooltip (help);
    setWantsKeyboardFocus (true);
}

void Knob::placeAt (float cx, float cy)
{
    const float w = d + 44.0f, h = d + 62.0f;
    setBounds (juce::Rectangle<float> (cx - w * 0.5f, cy - d * 0.5f - 14.0f, w, h).toNearestInt());
}

bool Knob::hitTest (int x, int y) { return centre().getDistanceFrom ({ (float) x, (float) y }) <= d * 0.5f + 6.0f; }

void Knob::paint (juce::Graphics& g)
{
    const auto c = centre();
    const float r = d * 0.5f;
    for (int i = 0; i <= 14; ++i)
    {
        g.setColour ((float) i / 14.0f >= extraFrom ? light : paper);
        const float a = ((float) i / 7.0f - 1.0f) * sweep;
        g.drawLine ({ turned (c, a, r + 5.0f), turned (c, a, r + (i % 7 == 0 ? 12.0f : 9.0f)) }, i % 7 == 0 ? 2.0f : 1.2f);
    }
    drawKnob (g, c, r, ((float) valueToProportionOfLength (getValue()) * 2.0f - 1.0f) * sweep);
    auto words = getLocalBounds().toFloat().withTop (c.y + r + 8.0f);
    g.setColour (paper); g.setFont (Fonts::of (fonts.title, d > 80.0f ? 20.0f : 15.0f));
    g.drawText (getName(), words.removeFromTop (d > 80.0f ? 22.0f : 18.0f), juce::Justification::centred, false);
    g.setColour (paper.withAlpha (over || hasKeyboardFocus (false) ? 1.0f : 0.8f)); g.setFont (Fonts::of (fonts.label, 15.0f));
    g.drawText (getTextFromValue (getValue()), words.removeFromTop (16.0f), juce::Justification::centred, false);
}

Push::Push (const juce::String& name, const juce::String& help, const Fonts& f, int l, const juce::String& w)
    : juce::Button (name), line (l), words (w), fonts (f)
{
    setTooltip (help); setTitle (name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::Point<float> Push::jack() const { return { line == tube ? (float) getWidth() - 30.0f : 30.0f, (float) getHeight() - 30.0f }; }

void Push::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat();
    const bool lit = getToggleState();
    if (line < 0)
    {
        const P c (12.0f, r.getCentreY());
        g.setColour (lit ? light : ink.brighter (0.25f)); g.fillEllipse (c.x - 8, c.y - 8, 16, 16);
        g.setColour (ink); g.drawEllipse (c.x - 8, c.y - 8, 16, 16, 2.0f);
        g.setColour (ink.withAlpha (over || hasKeyboardFocus (false) ? 1.0f : 0.88f)); g.setFont (Fonts::of (fonts.title, 15.0f));
        g.drawText (getName(), r.withTrimmedLeft (27), juce::Justification::centredLeft, false);
        return;
    }
    r = r.reduced (1.5f);
    g.setColour (lit ? paper : over ? buff.brighter (0.15f) : buff.darker (0.12f)); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (ink); g.drawRoundedRectangle (r, 5.0f, lit ? 3.0f : 1.8f);
    const bool left = line == tube;                           // the jacks face each other across the middle
    auto art = left ? r.withTrimmedLeft (12).withWidth (64) : r.withTrimmedRight (12).withLeft (r.getRight() - 76);
    drawLine (g, art.reduced (0, 12), line, lit ? glow : 0.0f);
    auto text = left ? r.withTrimmedLeft (88) : r.withTrimmedRight (88).withTrimmedLeft (12);
    if (left) text.removeFromRight (12);
    const auto side = left ? juce::Justification::left : juce::Justification::right;
    g.setColour (ink.withAlpha (lit ? 1.0f : 0.75f)); g.setFont (Fonts::of (fonts.title, 26.0f));
    g.drawText (getName(), text.withTrimmedTop (7).withHeight (30), side | juce::Justification::verticallyCentred, false);
    g.setFont (Fonts::of (fonts.label, 15.5f)); g.drawText (words, text.withTrimmedTop (37).withHeight (18), side | juce::Justification::verticallyCentred, false);

    // the jack, and the lamp over the line that is connected
    const auto j = jack();
    g.setColour (ink);   g.fillEllipse (j.x - 17, j.y - 17, 34, 34);
    g.setColour (brass); g.fillEllipse (j.x - 14.5f, j.y - 14.5f, 29, 29);
    g.setColour (ink);   g.fillEllipse (j.x - 8, j.y - 8, 16, 16);
    const P lamp (left ? j.x - 44 : j.x + 44, j.y);
    if (lit) { g.setColour (light.withAlpha (0.35f)); g.fillEllipse (lamp.x - 15, lamp.y - 15, 30, 30); }
    g.setColour (lit ? light : ink.brighter (0.25f)); g.fillEllipse (lamp.x - 8, lamp.y - 8, 16, 16);
    g.setColour (ink); g.drawEllipse (lamp.x - 8, lamp.y - 8, 16, 16, 2.0f);
}

// ---------------------------------------------------------------- the needle
Meter::Meter (const Fonts& f) : fonts (f) { setOpaque (true); setTooltip ("The level going out. 0 VU is -18 dBFS, a healthy level for the next plugin"); }

void Meter::show (float level)
{
    // a VU scale is even in voltage: +3 at the far right
    const float to = juce::jlimit (0.0f, 1.04f, level / juce::Decibels::decibelsToGain (-15.0f));
    if (std::abs (to - needle) > 0.0005f) { needle = to; repaint(); }
}

void Meter::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.fillAll (dial);
    const P pivot (r.getCentreX(), r.getBottom() + 150.0f);
    const float radius = pivot.y - r.getY() - 42.0f, span = 0.78f;
    auto angle = [span] (float v) { return (v * 2.0f - 1.0f) * span; };
    auto place = [] (float db) { return juce::Decibels::decibelsToGain (db - 3.0f); };

    auto arc = [&] (float from, float to, juce::Colour c, float w) { juce::Path p; p.addCentredArc (pivot.x, pivot.y, radius, radius, 0, angle (from), angle (to), true); g.setColour (c); g.strokePath (p, juce::PathStrokeType (w)); };
    arc (place (-20), place (0), ink, 2.4f); arc (place (0), 1.0f, red, 6.0f);
    g.setFont (Fonts::of (fonts.label, 15.0f));
    for (int db : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
    {
        const float a = angle (place ((float) db));
        g.setColour (db > 0 ? red : ink);
        g.drawLine ({ turned (pivot, a, radius - 1), turned (pivot, a, radius + 10) }, 2.0f);
        const auto t = turned (pivot, a, radius + 19);
        if (db != -2 && db != -1 && db != 1 && db != 2) g.drawText (juce::String (std::abs (db)), juce::Rectangle<float> (t.x - 16, t.y - 9, 32, 18), juce::Justification::centred, false);
    }
    g.setColour (ink); g.setFont (Fonts::of (fonts.title, 24.0f));
    g.drawText ("VU", r.withTrimmedTop (r.getHeight() - 40).withHeight (28), juce::Justification::centred, false);

    const float a = angle (needle);
    g.setColour (ink.withAlpha (0.2f)); g.drawLine ({ turned (pivot, a, 60).translated (4, 3), turned (pivot, a, radius + 6).translated (4, 3) }, 3.0f);
    g.setColour (ink); g.drawLine ({ turned (pivot, a, 60), turned (pivot, a, radius + 6) }, 2.4f);
}

// ---------------------------------------------------------------- the cord
void Cord::move (int line, bool atOnce)
{
    const float to = line == clean ? 1.0f : 0.0f;
    if (std::abs (to - at) < 0.0005f) return;
    at = atOnce || std::abs (to - at) < 0.01f ? to : at + (to - at) * 0.28f;
    repaint();
}

void Cord::paint (juce::Graphics& g)
{
    const float lift = 4.0f * at * (1.0f - at);               // out of the jack, over, and in again
    const auto tip = jacks[0] + (jacks[1] - jacks[0]) * at + P (0.0f, -34.0f * lift);
    const P tail = tip + P (0.0f, 30.0f);
    juce::Path p; p.startNewSubPath (tail);
    p.cubicTo (tail + P (0.0f, 34.0f), P (from.x + (tip.x - from.x) * 0.55f, from.y + 2.0f), from);
    const juce::PathStrokeType fat (11.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), thin (6.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (ink.withAlpha (0.35f)); g.strokePath (p, fat, juce::AffineTransform::translation (3, 5));
    g.setColour (ink); g.strokePath (p, fat);
    g.setColour (red); g.strokePath (p, thin);
    juce::Path weave; const float marks[] = { 3.0f, 5.0f }; juce::PathStrokeType (6.5f).createDashedStroke (weave, p, marks, 2);
    g.setColour (red.darker (0.45f)); g.fillPath (weave);
    // the plug: a brass tip with a black sleeve
    if (lift > 0.05f) { g.setColour (ink); g.fillRoundedRectangle (tip.x - 5, tip.y - 22, 10, 26, 4); g.setColour (brass); g.fillRoundedRectangle (tip.x - 3, tip.y - 20, 6, 22, 3); }
    g.setColour (ink); g.fillRoundedRectangle (tip.x - 10, tip.y - 8, 20, 42, 5);
    g.setColour (paper.withAlpha (0.75f)); g.fillRoundedRectangle (tip.x - 5.5f, tip.y - 3, 3, 30, 1.5f);
    g.setColour (brass); g.fillRect (tip.x - 10, tip.y + 26, 20.0f, 3.0f);
}
}

// ---------------------------------------------------------------- the window
using namespace dl;

DirectLineEditor::DirectLineEditor (DirectLineProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      gain   ("Gain",   "How hard your instrument drives the box. The real tube box stops at 16 dB; the bright marks push it further than that", 116.0f, fonts, 16.0f / 28.0f),
      output ("Output", "The level going out, after everything else", 116.0f, fonts),
      meter (fonts),
      tubeLine  ("Tube",  "A tube and an output transformer. Adds warmth, and thickens low notes the harder you push", fonts, tube, "Warm and round"),
      cleanLine ("Clean", "A transistor box that adds next to nothing. Use it for captures, and wherever the guitar should stay as it is", fonts, clean, "Adds next to nothing"),
      on ("On", "Off passes the sound through untouched", fonts),
      pad ("Pad", "Takes 15 dB off before the box. For loud sources, such as a synth, or a pedal or booster in front", fonts),
      flip ("Flip Polarity", "Turns the wave upside down. Try it when this sounds thin together with a microphone on the amp", fonts),
      match ("Match Loudness", "Takes back what Gain and Pad change, so you hear the color and not just the volume", fonts)
{
    setLookAndFeel (&look);
    emblem = juce::Drawable::parseSVGPath (emblemPath);
    auto& s = processor.apvts;

    addAndMakeVisible (content);
    back.owner = this; back.setInterceptsMouseClicks (false, false); back.setBufferedToImage (true);
    content.addAndMakeVisible (back);

    juce::StringArray factory;
    for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "The Direct Line", factory, [this] (int i) { processor.applyPreset (i); refresh(); });
    content.addAndMakeVisible (*presets);

    struct Bind { Knob& k; const char* id; };
    for (auto& b : { Bind { gain, "gain" }, Bind { output, "output" } })
    {
        content.addAndMakeVisible (b.k);
        attachments.push_back (std::make_unique<SA> (s, b.id, b.k));
        b.k.setDoubleClickReturnValue (true, s.getParameterRange (b.id).convertFrom0to1 (s.getParameter (b.id)->getDefaultValue()));
        b.k.textFromValueFunction = [] (double v) { return (v > 0.04 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + " dB"; };
        b.k.updateText();
    }
    content.addAndMakeVisible (meter);

    tubeLine.onClick  = [this] { tap ("voice", (float) tube); };
    cleanLine.onClick = [this] { tap ("voice", (float) clean); };
    content.addAndMakeVisible (tubeLine); content.addAndMakeVisible (cleanLine);
    struct Lamp { Push& b; const char* id; };
    for (auto& l : { Lamp { on, "active" }, Lamp { pad, "pad" }, Lamp { flip, "flip" }, Lamp { match, "match" } })
    {
        l.b.onClick = [this, id = l.id] { tap (id, get (id) > 0.5f ? 0.0f : 1.0f); };
        content.addAndMakeVisible (l.b);
    }
    operatorSays.setFont (Fonts::of (fonts.title, 19.0f)); operatorSays.setJustificationType (juce::Justification::centred);
    operatorSays.setInterceptsMouseClicks (false, false);
    content.addAndMakeVisible (operatorSays);
    content.addAndMakeVisible (cord);

    refresh();
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    cord.move ((int) get ("voice"), true); tick();
    startTimerHz (30);
}

DirectLineEditor::~DirectLineEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void DirectLineEditor::tap (const char* id, float value)
{
    auto* p = processor.apvts.getParameter (id);
    const float v = p->convertTo0to1 (value);
    if (! juce::approximatelyEqual (v, p->getValue())) { p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); }
    refresh();
}

void DirectLineEditor::refresh()
{
    auto set = [] (Push& b, bool v) { b.setToggleState (v, juce::dontSendNotification); };
    set (tubeLine, (int) get ("voice") == tube); set (cleanLine, (int) get ("voice") == clean);
    set (on, get ("active") > 0.5f); set (pad, get ("pad") > 0.5f); set (flip, get ("flip") > 0.5f); set (match, get ("match") > 0.5f);
}

juce::String DirectLineEditor::message (bool& warn) const
{
    warn = false;
    if (get ("active") < 0.5f) return "Off. Your call goes straight through";
    if (! processor.calling.load()) return "Number, please";
    const float push = processor.push.load();
    const auto down = juce::String (juce::jmax (1, juce::roundToInt (juce::Decibels::gainToDecibels (push) + 2.0f))) + " dB";
    if ((int) get ("voice") == clean)
    {
        warn = push > 0.9f;
        if (! warn) return "Clean connection. Ready to capture";
        const float g = get ("gain");
        return get ("pad") > 0.5f ? "Crossed wires! Turn Gain down " + down : g < 1.0f ? juce::String ("Crossed wires! Press Pad") : "Crossed wires! Turn Gain down " + down + ", or press Pad";
    }
    if (push < 0.08f) return "Connected. The tube is just warming up";
    if (push < 1.0f)  return "The tube is warming the line";
    return "Hot line! Pushed further than the real box goes";
}

void DirectLineEditor::tick()
{
    bool warn = false; const auto says = message (warn);
    if (operatorSays.getText() != says) operatorSays.setText (says, juce::dontSendNotification);
    const auto colour = warn ? light : paper;
    if (operatorSays.findColour (juce::Label::textColourId) != colour) operatorSays.setColour (juce::Label::textColourId, colour);

    const bool works = get ("active") > 0.5f && processor.calling.load();
    meter.show (processor.calling.load() ? processor.vu.load() : 0.0f);
    const float to = works ? juce::jlimit (0.15f, 1.0f, std::sqrt (processor.push.load())) : 0.0f;
    glow += (to - glow) * 0.2f;
    if (std::abs (glow - tubeLine.glow) > 0.02f) { tubeLine.glow = glow; tubeLine.repaint(); }
    cord.move ((int) get ("voice"), false);
}

void DirectLineEditor::paint (juce::Graphics& g) { g.fillAll (buff); }

void DirectLineEditor::paintBack (juce::Graphics& g)
{
    g.fillAll (buff);
    juce::Random grain (85);
    g.setColour (ink.withAlpha (0.05f));
    for (int i = 0; i < 260; ++i) { const float x = grain.nextFloat() * baseW, y = grain.nextFloat() * baseH; cutLine (g, { x, y }, { x + 20 + grain.nextFloat() * 90, y + grain.nextFloat() }, 1.4f); }

    g.setColour (ink); g.setFont (Fonts::of (fonts.title, 34.0f));
    g.drawText ("The Direct Line", 22, 8, 350, 38, juce::Justification::centredLeft, false);

    auto screw = [&g] (float x, float y)
    {
        g.setColour (paper); g.fillEllipse (x - 6, y - 6, 12, 12); g.setColour (ink); g.drawEllipse (x - 6, y - 6, 12, 12, 1.6f);
        g.drawLine ({ turned ({ x, y }, x + y, 5), turned ({ x, y }, x + y + 3.1416f, 5) }, 1.8f);
    };

    // the green cabinet
    const juce::Rectangle<float> panel (20, 58, baseW - 40, 400);
    g.setColour (ink); g.fillRoundedRectangle (panel.translated (3, 4), 9.0f);
    g.setColour (army); g.fillRoundedRectangle (panel, 9.0f);
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip; clip.addRoundedRectangle (panel, 9.0f); g.reduceClipRegion (clip);
        g.setColour (ink.withAlpha (0.13f));
        for (int i = 0; i < 260; ++i) { const float x = panel.getX() + grain.nextFloat() * panel.getWidth(), y = panel.getY() + grain.nextFloat() * panel.getHeight(); cutLine (g, { x, y }, { x + 20 + grain.nextFloat() * 80, y }, 1.4f); }
    }
    g.setColour (ink); g.drawRoundedRectangle (panel, 9.0f, 3.0f);
    g.setColour (paper.withAlpha (0.55f)); g.drawRoundedRectangle (panel.reduced (7.0f), 5.0f, 1.2f);
    for (float x : { panel.getX() + 20, panel.getRight() - 20 }) for (float y : { panel.getY() + 20, panel.getBottom() - 20 }) screw (x, y);

    // rows of unused lines under the knobs
    for (float cx : { 116.0f, (float) baseW - 116.0f })
        for (int row = 0; row < 2; ++row)
            for (int i = -2; i <= 2; ++i)
            {
                const P c (cx + 25.0f * (float) i, 382.0f + 25.0f * (float) row);
                g.setColour (ink); g.fillEllipse (c.x - 8.5f, c.y - 8.5f, 17, 17); g.setColour (brass.darker (0.15f)); g.fillEllipse (c.x - 6.5f, c.y - 6.5f, 13, 13); g.setColour (ink); g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7, 7);
            }

    // the walnut switchboard
    const juce::Rectangle<float> board (212, 70, 476, 376);
    g.setColour (walnut); g.fillRoundedRectangle (board, 6.0f);
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip; clip.addRoundedRectangle (board, 6.0f); g.reduceClipRegion (clip);
        g.setColour (ink.withAlpha (0.38f));
        for (int i = 0; i < 190; ++i) { const float x = board.getX() - 40 + grain.nextFloat() * board.getWidth(), y = board.getY() + grain.nextFloat() * board.getHeight(); cutLine (g, { x, y }, { x + 40 + grain.nextFloat() * 130, y + grain.nextFloat() * 3 - 1.5f }, 1.8f); }
    }
    g.setColour (ink); g.drawRoundedRectangle (board, 6.0f, 3.0f);
    g.fillRoundedRectangle (meter.getBounds().toFloat().expanded (5.0f), 6.0f);

    // where the instrument's cord comes out, and the operator's slate
    const P hole = cord.from;
    g.setColour (ink); g.fillEllipse (hole.x - 17, hole.y - 11, 34, 22); g.setColour (brass); g.fillEllipse (hole.x - 14, hole.y - 8.5f, 28, 17); g.setColour (ink); g.fillEllipse (hole.x - 10, hole.y - 6, 20, 12);
    g.fillRoundedRectangle (operatorSays.getBounds().toFloat(), 5.0f);
    g.setColour (paper.withAlpha (0.8f)); g.drawRoundedRectangle (operatorSays.getBounds().toFloat().reduced (2.5f), 4.0f, 1.2f);

    // the maker's mark
    g.setColour (ink);
    g.fillPath (emblem, emblem.getTransformToScaleToFit ({ baseW - 192, 480, 30, 50 }, true));
    g.setFont (Fonts::of (fonts.title, 19.0f)); g.drawText ("Umberfield", baseW - 156, 484, 130, 22, juce::Justification::centredLeft, false);
    g.setFont (Fonts::of (fonts.caps, 13.0f)); g.drawText ("Audio", baseW - 156, 506, 130, 18, juce::Justification::centredLeft, false);
}

void DirectLineEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    content.setBounds (0, 0, baseW, baseH);
    back.setBounds (content.getLocalBounds()); cord.setBounds (content.getLocalBounds());
    presets->setBounds (390, 14, baseW - 410, 28);

    meter.setBounds (232, 84, 436, 134);
    tubeLine.setBounds (224, 232, 224, 112); cleanLine.setBounds (452, 232, 224, 112);
    cord.jacks[0] = tubeLine.getPosition().toFloat() + tubeLine.jack(); cord.jacks[1] = cleanLine.getPosition().toFloat() + cleanLine.jack();
    cord.from = { 450.0f, 384.0f };
    operatorSays.setBounds (232, 404, 436, 32);
    gain.placeAt (116, 196); output.placeAt (784, 196);

    on.setBounds (30, 494, 70, 26); pad.setBounds (130, 494, 76, 26); flip.setBounds (236, 494, 140, 26); match.setBounds (406, 494, 160, 26);
}
