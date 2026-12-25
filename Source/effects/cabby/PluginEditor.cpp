#include "PluginEditor.h"
#include "Fonts.h"
#include "Emblem.h"

namespace cabby
{
namespace
{
    using P = juce::Point<float>;
    const juce::Colour ink (0xff1c1e19), army (0xff59633f), armyDark (0xff3d452c), taxi (0xffecb535), cream (0xfff3ead2), paper (0xffe4dabd), red (0xffb23a2a);
    const juce::Colour cabColour[numSlots] { juce::Colour (0xff1f7480), juce::Colour (0xffc4472f), juce::Colour (0xffc98a10), juce::Colour (0xff74508a), juce::Colour (0xff5f8a2f) };
    constexpr float sweep = 2.35f;

    P turned (P c, float angle, float r) { return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r }; }

    void cutLine (juce::Graphics& g, P a, P b, float w)      // a hand-cut line, pointed at the ends
    {
        const auto d = b - a; const float len = std::max (0.01f, d.getDistanceFromOrigin());
        const P n (-d.y / len * w * 0.5f, d.x / len * w * 0.5f), mid = a + d * 0.5f;
        juce::Path p; p.startNewSubPath (a); p.quadraticTo (mid + n * 2.0f, b); p.quadraticTo (mid - n * 2.0f, a); p.closeSubPath(); g.fillPath (p);
    }

    void checkers (juce::Graphics& g, juce::Rectangle<float> r, float s)
    {
        juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (r.toNearestInt());
        g.setColour (cream); g.fillRect (r); g.setColour (ink);
        for (int row = 0; (float) row * s < r.getHeight(); ++row) for (float x = r.getX() + (row % 2 ? s : 0); x < r.getRight(); x += 2 * s) g.fillRect (x, r.getY() + (float) row * s, s, s);
    }

    // a taxi of the forties from the side, in a 120 x 56 box, with a loudspeaker for a door
    void drawTaxi (juce::Graphics& g, float x, float y, float s)
    {
        juce::Graphics::ScopedSaveState save (g); g.addTransform (juce::AffineTransform::scale (s).translated (x, y));
        const juce::PathStrokeType line (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path body; body.startNewSubPath (4, 42); body.quadraticTo (2, 28, 14, 25); body.quadraticTo (24, 22, 28, 20); body.quadraticTo (38, 5, 52, 5); body.lineTo (70, 5);
        body.quadraticTo (82, 6, 88, 21); body.quadraticTo (112, 22, 115, 32); body.lineTo (117, 42); body.closeSubPath();
        g.setColour (taxi); g.fillPath (body); g.setColour (ink); g.strokePath (body, line);
        g.fillRoundedRectangle (52, -2, 20, 7, 2); g.setColour (cream); g.fillRect (55, 0, 14, 3);
        for (auto w : { juce::Rectangle<float> (39, 10, 17, 11), juce::Rectangle<float> (62, 10, 16, 11) }) { g.setColour (cream); g.fillRoundedRectangle (w, 3); g.setColour (ink); g.drawRoundedRectangle (w, 3, 2); }
        for (int i = 0; i < 13; ++i) { g.setColour (i % 2 ? cream : ink); g.fillRect (9.0f + 8 * (float) i, 27.0f, 8.0f, 3.5f); g.setColour (i % 2 ? ink : cream); g.fillRect (9.0f + 8 * (float) i, 30.5f, 8.0f, 3.5f); }
        for (float cx : { 28.0f, 94.0f }) { g.setColour (ink); g.fillEllipse (cx - 11, 32, 22, 22); g.setColour (cream); g.fillEllipse (cx - 6.5f, 36.5f, 13, 13); g.setColour (ink); g.drawEllipse (cx - 3, 40, 6, 6, 1.6f); }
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
    setColour (C::backgroundColourId, cream); setColour (C::textColourId, ink); setColour (C::outlineColourId, ink); setColour (C::arrowColourId, ink);
    setColour (B::buttonColourId, cream); setColour (B::textColourOffId, ink); setColour (B::textColourOnId, ink);
    setColour (M::backgroundColourId, cream); setColour (M::textColourId, ink); setColour (M::headerTextColourId, ink.withAlpha (0.65f));
    setColour (M::highlightedBackgroundColourId, armyDark); setColour (M::highlightedTextColourId, cream);
    setColour (T::backgroundColourId, ink); setColour (T::textColourId, cream); setColour (T::outlineColourId, ink);
    setColour (A::backgroundColourId, cream); setColour (A::textColourId, ink); setColour (A::outlineColourId, ink);
    setColour (E::backgroundColourId, juce::Colours::white); setColour (E::textColourId, ink); setColour (E::outlineColourId, ink);
    setColour (juce::CaretComponent::caretColourId, ink);
}

// ---------------------------------------------------------------- controls
Knob::Knob (const juce::String& name, const juce::String& help, float diameter, juce::Colour words, const Fonts& f) : d (diameter), letters (words), fonts (f)
{
    setSliderStyle (RotaryHorizontalVerticalDrag); setTextBoxStyle (NoTextBox, false, 0, 0); setMouseDragSensitivity (220);
    setName (name); setTitle (name); setTooltip (help); setWantsKeyboardFocus (true);
}
void Knob::placeAt (float cx, float cy)
{
    const float w = std::max (d + 28.0f, 84.0f), h = d + 50.0f;
    setBounds (juce::Rectangle<float> (cx - w * 0.5f, cy - d * 0.5f - 9.0f, w, h).toNearestInt());
}
bool Knob::hitTest (int x, int y) { return centre().getDistanceFrom ({ (float) x, (float) y }) <= d * 0.5f + 6.0f; }

void Knob::paint (juce::Graphics& g)
{
    const auto c = centre(); const float r = d * 0.5f, angle = ((float) valueToProportionOfLength (getValue()) * 2 - 1) * sweep;
    g.setColour (letters);
    for (int i = 0; i <= 10; ++i) { const float a = ((float) i / 5 - 1) * sweep; g.drawLine ({ turned (c, a, r + 3.5f), turned (c, a, r + (i % 5 == 0 ? 8.5f : 6.0f)) }, i % 5 == 0 ? 2.0f : 1.1f); }
    g.setColour (ink);   g.fillEllipse (c.x - r + r * 0.05f, c.y - r + r * 0.1f, 2 * r, 2 * r); g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    const float rim = r * 0.80f; g.setColour (cream); g.fillEllipse (c.x - rim, c.y - rim, rim * 2, rim * 2);
    g.setColour (ink);                                                           // three spokes, like a steering wheel
    for (int i = 0; i < 3; ++i) { juce::Path s; const float a = angle + juce::MathConstants<float>::twoPi * (float) i / 3; s.startNewSubPath (c); s.lineTo (turned (c, a, rim)); g.strokePath (s, juce::PathStrokeType (r * 0.20f)); }
    const float hub = r * 0.38f; g.fillEllipse (c.x - hub, c.y - hub, hub * 2, hub * 2);
    g.setColour (paper); const float q = hub * 0.68f; g.drawEllipse (c.x - q, c.y - q, q * 2, q * 2, 1.0f);
    juce::Path p; p.startNewSubPath (turned (c, angle, r * 0.40f)); p.lineTo (turned (c, angle, r * 0.93f));
    g.setColour (ink);  g.strokePath (p, juce::PathStrokeType (r * 0.32f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (taxi); g.strokePath (p, juce::PathStrokeType (r * 0.17f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    auto words = getLocalBounds().toFloat().withTop (c.y + r + 5);
    g.setColour (letters); g.setFont (Fonts::of (fonts.title, 14.5f)); g.drawText (getName(), words.removeFromTop (17), juce::Justification::centred, false);
    g.setColour (letters.withAlpha (over || hasKeyboardFocus (false) ? 1.0f : 0.85f)); g.setFont (Fonts::of (fonts.label, 15.0f));
    g.drawText (getTextFromValue (getValue()), words.removeFromTop (15), juce::Justification::centred, false);
}

Push::Push (const juce::String& words, const juce::String& help, Kind k, const Fonts& f, juce::Colour lit) : juce::Button (words), kind (k), fonts (f), litColour (lit)
{
    setTooltip (help); setTitle (words); setMouseCursor (juce::MouseCursor::PointingHandCursor);
}
void Push::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat(); const bool lit = getToggleState();
    if (kind == lamp)
    {
        const P c (11, r.getCentreY()); g.setColour (lit ? litColour : ink.brighter (0.2f)); g.fillEllipse (c.x - 8, c.y - 8, 16, 16); g.setColour (ink); g.drawEllipse (c.x - 8, c.y - 8, 16, 16, 2);
        g.setColour (cream.withAlpha (over ? 1.0f : 0.92f)); g.setFont (Fonts::of (fonts.title, 15)); g.drawText (getName(), r.withTrimmedLeft (26), juce::Justification::centredLeft, false); return;
    }
    r = r.reduced (1); g.setColour (lit ? litColour : over ? cream : paper); g.fillRoundedRectangle (r, 4); g.setColour (ink); g.drawRoundedRectangle (r, 4, 1.6f);
    g.setColour (lit && litColour.getPerceivedBrightness() < 0.55f ? cream : ink); g.setFont (Fonts::of (kind == tab ? fonts.title : fonts.label, kind == tab ? 14.0f : 15.0f));
    g.drawText (getName(), r, juce::Justification::centred, false);
}

// ---------------------------------------------------------------- the board
Board::Board (CabbyProcessor& p, const Fonts& f) : processor (p), fonts (f) { setOpaque (true); }

juce::String Board::message() const
{
    if (result == nullptr) return {};
    const auto& r = *result; int loaded = 0, playing = 0, out = 0;
    for (size_t i = 0; i < numSlots; ++i) { loaded += r.fit[i].loaded; playing += r.sounding[i]; out += r.fit[i].misfit && ! r.sounding[i]; }
    if (processor.apvts.getRawParameterValue ("active")->load() < 0.5f) return "Off duty. The sound goes straight through";
    if (loaded == 0) return "No cabs at the stand. The sound goes straight through";
    if (playing == 0) return "Every cab is muted";
    static const char* const count[] { "", "One cab", "Two cabs", "Three cabs", "Four cabs", "All five cabs" };
    juce::String s = count[playing]; s << (playing == 1 ? " on the road" : processor.apvts.getRawParameterValue ("align")->load() > 0.5f ? ", lined up" : ", not lined up");
    if (playing > 1 && r.buildUpDb > 0.4) s << ". Together they pile up " << juce::String (r.buildUpDb, 1) << " dB, and Cabby holds that back";
    if (out > 0) s << ". " << (out == 1 ? "One does" : juce::String (out) + " do") << " not fit and sits out";
    return s;
}

void Board::paint (juce::Graphics& g)
{
    g.fillAll (cream);
    juce::Random grain (12); g.setColour (ink.withAlpha (0.03f));
    for (int i = 0; i < 90; ++i) { const float x = grain.nextFloat() * (float) getWidth(), y = grain.nextFloat() * (float) getHeight(); cutLine (g, { x, y }, { x + 30 + grain.nextFloat() * 90, y }, 1.4f); }
    if (result == nullptr) return;
    if (timing) paintTiming (g, getLocalBounds().toFloat()); else paintTone (g, getLocalBounds().toFloat());
}

void Board::paintTone (juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto& s = *result; const float w = r.getWidth(), h = r.getHeight(); constexpr double lo = 40, hi = 16000, top = 15, bottom = -33;
    auto xOf = [&] (double hz) { return (float) (std::log2 (hz / lo) / std::log2 (hi / lo)) * w; };
    auto yOf = [&] (double db) { return (float) ((top - db) / (top - bottom)) * h; };
    g.setFont (Fonts::of (fonts.label, 13));
    for (auto [hz, text] : { std::pair<double, const char*> { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } })
    { g.setColour (ink.withAlpha (0.13f)); g.fillRect (xOf (hz), 0.0f, 1.0f, h); g.setColour (ink.withAlpha (0.65f)); g.drawText (text, juce::Rectangle<float> (xOf (hz) + 4, h - 17, 40, 15), juce::Justification::centredLeft, false); }
    for (double db : { 0.0, -12.0, -24.0 })
    { g.setColour (ink.withAlpha (db == 0.0 ? 0.28f : 0.13f)); g.fillRect (0.0f, yOf (db), w, 1.0f); g.setColour (ink.withAlpha (0.65f)); g.drawText (juce::String ((int) db) + (db == 0.0 ? " dB" : ""), juce::Rectangle<float> (w - 46, yOf (db) - 16, 42, 15), juce::Justification::centredRight, false); }

    auto curve = [&] (const Grid& v) { juce::Path p; bool first = true; for (int i = 0; i < gridSize; ++i) { const double hz = gridHz (i); if (hz < lo * 0.97 || hz > hi * 1.03) continue; const float x = xOf (hz), y = juce::jlimit (-20.0f, h + 20, yOf (v[(size_t) i])); if (first) p.startNewSubPath (x, y); else p.lineTo (x, y); first = false; } return p; };
    bool any = false; for (bool b : s.sounding) any = any || b;
    if (any)
    {   // what the smart fixes take away, shaded between before and after
        auto area = curve (s.before); juce::Path after = curve (s.blend); juce::Path back; juce::Array<P> pts;
        for (juce::PathFlatteningIterator it (after, {}, 1.0f); it.next();) pts.add ({ it.x2, it.y2 });
        for (int i = pts.size(); --i >= 0;) area.lineTo (pts[i]);
        area.closeSubPath(); area.setUsingNonZeroWinding (false); g.setColour (taxi.withAlpha (0.55f)); g.fillPath (area);
    }
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < numSlots; ++i)
        {
            const auto q = (size_t) i; if (! s.fit[q].loaded || (i == focus) != (pass == 1)) continue;
            const bool on = s.sounding[q]; auto p = curve (s.cab[q]); g.setColour (cabColour[i].withAlpha (i == focus ? 1.0f : on ? 0.85f : 0.4f));
            if (on) g.strokePath (p, juce::PathStrokeType (i == focus ? 3.2f : 1.7f));
            else { juce::Path d; const float dash[] { 5, 4 }; juce::PathStrokeType (1.4f).createDashedStroke (d, p, dash, 2); g.fillPath (d); }
        }
    if (any) { g.setColour (ink); g.strokePath (curve (s.blend), juce::PathStrokeType (3.6f, juce::PathStrokeType::curved)); }

    float x = 10; g.setFont (Fonts::of (fonts.label, 14));                       // the key
    auto key = [&] (juce::Colour c, const juce::String& t, bool block) { g.setColour (c); if (block) g.fillRect (x, 9.0f, 18.0f, 10.0f); else g.fillRect (x, 12.0f, 18.0f, 3.6f); g.setColour (ink); const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 6; g.drawText (t, juce::Rectangle<float> (x + 23, 5, tw, 18), juce::Justification::centredLeft, false); x += tw + 36; };
    key (ink, "All together", false); key (taxi, "What Smart Fixes change", true);
    static const char* const zones[] { "Lows", "Mids", "Highs" };
    for (int z = 0; z < 3; ++z)
    {   // who leads where
        const float a = xOf (rangeLo[z]), b = xOf (rangeHi[z]); const int l = s.leader[z]; if (l < 0) continue;
        g.setColour (cabColour[l]); g.fillRoundedRectangle (a + 3, h - 25, b - a - 6, 5, 2);
        juce::String t = juce::String (zones[z]) + ": cab " + juce::String (l + 1) + " leads"; g.setFont (Fonts::of (fonts.label, 14));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 12; const juce::Rectangle<float> tag ((a + b - tw) * 0.5f, h - 46, tw, 18);
        g.setColour (cabColour[l]); g.fillRoundedRectangle (tag, 3); g.setColour (cream); g.drawText (t, tag, juce::Justification::centred, false);
    }
}

void Board::paintTiming (juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto& s = *result; const float w = r.getWidth(), h = r.getHeight(), left = 74, ms = (w - left - 40) / 3.0f;       // 3 ms across
    g.setFont (Fonts::of (fonts.label, 13));
    for (int t = 0; t <= 6; ++t) { const float x = left + 0.5f * (float) t * ms; g.setColour (ink.withAlpha (0.13f)); g.fillRect (x, 0.0f, 1.0f, h); g.setColour (ink.withAlpha (0.65f)); g.drawText (juce::String (0.5 * t, 1) + (t == 0 ? " ms" : ""), juce::Rectangle<float> (x + 4, h - 17, 50, 15), juce::Justification::centredLeft, false); }
    const float row = (h - 18) / (float) numSlots;
    for (int i = 0; i < numSlots; ++i)
    {
        const auto q = (size_t) i; const float y = 2 + row * ((float) i + 0.5f); const auto c = cabColour[i].withAlpha (s.sounding[q] ? 1.0f : 0.4f);
        g.setColour (ink.withAlpha (0.16f)); g.fillRect (left, y, w, 1.0f);
        g.setColour (s.fit[q].loaded ? c : ink.withAlpha (0.35f)); g.setFont (Fonts::of (fonts.title, 15)); g.drawText ("Cab " + juce::String (i + 1), juce::Rectangle<float> (12, y - 10, 60, 20), juce::Justification::centredLeft, false);
        const auto& v = s.wave[q]; if (v.empty()) continue;
        float peak = 1e-9f; for (float a : v) peak = juce::jmax (peak, std::abs (a));
        juce::Path p; for (size_t n = 0; n < v.size(); ++n) { const float x = left + (float) ((double) n / s.rate * 1000) * ms, yy = y - v[n] / peak * row * 0.46f; if (n == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy); }
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (i == focus ? 3.0f : 2.0f));
    }
}
}

// ---------------------------------------------------------------- one cab
using namespace cabby;

CabbyEditor::Card::Card (CabbyEditor& o, int s)
    : owner (o), slot (s),
      gain ("Gain", "How loud this cabinet is among the others", 46, cream, o.fonts),
      balance ("Balance", "Where this cabinet stands, from left to right", 46, cream, o.fonts),
      mute ("M", "Mute: take this cabinet out. The others are balanced again without it", Push::small, o.fonts, red),
      solo ("S", "Solo: hear only this one", Push::small, o.fonts, taxi),
      flip ("+/-", "Polarity: turn this cabinet's sound upside down. Lining up already does this where it is needed", Push::small, o.fonts, taxi)
{
    auto& st = owner.processor.apvts;
    gainTo = std::make_unique<SA> (st, CabbyProcessor::slotId ("gain", slot), gain); balanceTo = std::make_unique<SA> (st, CabbyProcessor::slotId ("balance", slot), balance);
    gain.setDoubleClickReturnValue (true, 0); balance.setDoubleClickReturnValue (true, 0);
    gain.textFromValueFunction = [] (double v) { return (v > 0.04 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + " dB"; };
    balance.textFromValueFunction = [] (double v) { const int n = juce::roundToInt (v); return n == 0 ? juce::String ("Centre") : (n < 0 ? "Left " : "Right ") + juce::String (std::abs (n)); };
    gain.updateText(); balance.updateText();
    mute.onClick = [this] { owner.toggle (CabbyProcessor::slotId ("mute", slot)); }; solo.onClick = [this] { owner.toggle (CabbyProcessor::slotId ("solo", slot)); };
    flip.onClick = [this] { owner.toggle (CabbyProcessor::slotId ("flip", slot)); }; keep.onClick = [this] { owner.toggle (CabbyProcessor::slotId ("keep", slot)); };
    prev.setTooltip ("The one before, from your folder"); next.setTooltip ("The next one, from your folder");
    prev.onClick = [this] { juce::String e; owner.processor.step (slot, -1, e); owner.say (e); }; next.onClick = [this] { juce::String e; owner.processor.step (slot, 1, e); owner.say (e); };
    swap.setTooltip ("Pick a better fit. The best ones from your folder are on top. No file is deleted");
    keep.setTooltip ("Put it in the blend anyway");
    swap.onClick = [this] { owner.showPicks (slot); };
    for (auto* c : std::initializer_list<juce::Component*> { &gain, &balance, &mute, &solo, &flip, &prev, &next, &swap, &keep }) addAndMakeVisible (c);
}

void CabbyEditor::Card::resized()
{
    gain.placeAt (52, 98); balance.placeAt ((float) getWidth() - 52, 98);
    const int y = 163; mute.setBounds (10, y, 30, 24); solo.setBounds (43, y, 30, 24); flip.setBounds (76, y, 34, 24); prev.setBounds (getWidth() - 66, y, 27, 24); next.setBounds (getWidth() - 37, y, 27, 24);
    swap.setBounds (10, 206, 82, 23); keep.setBounds (getWidth() - 92, 206, 82, 23);
}

void CabbyEditor::Card::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f).withTrimmedBottom (3);
    g.setColour (ink); g.fillRoundedRectangle (r.translated (2, 3), 9);
    g.setColour (misfit ? red.darker (0.25f) : sounding ? armyDark : armyDark.interpolatedWith (ink, 0.35f)); g.fillRoundedRectangle (r, 9);
    g.setColour (loaded && ! misfit ? taxi : paper.darker (0.15f)); juce::Path roof; roof.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), 51, 9, 9, true, true, false, false); g.fillPath (roof);
    checkers (g, { r.getX() + 1, 53, r.getWidth() - 2, 8 }, 4);
    g.setColour (ink); g.drawRoundedRectangle (r, 9, 2.6f);
    g.setColour (ink); g.fillEllipse (8, 11, 34, 34); g.setColour (cabColour[slot]); g.fillEllipse (10.5f, 13.5f, 29, 29);
    g.setColour (cream); g.setFont (Fonts::of (owner.fonts.title, 20)); g.drawText (juce::String (slot + 1), juce::Rectangle<float> (8, 10, 34, 34), juce::Justification::centred, false);
    const auto area = nameArea();
    g.setColour (ink); g.setFont (Fonts::of (owner.fonts.label, 16)); g.drawFittedText (loaded ? name : juce::String ("Empty. Click to load"), area.withTrimmedRight (15), juce::Justification::centredLeft, 2, 0.8f);
    juce::Path arrow; const float ax = (float) area.getRight() - 11, ay = 29; arrow.addTriangle (ax, ay - 3, ax + 10, ay - 3, ax + 5, ay + 4); g.fillPath (arrow);
    g.setColour (cream); g.setFont (Fonts::of (owner.fonts.label, 14.5f));
    g.drawFittedText (line, juce::Rectangle<int> (10, misfit ? 188 : 192, getWidth() - 20, misfit ? 17 : 36), juce::Justification::centredLeft, misfit ? 1 : 2, 0.85f);
}
void CabbyEditor::Card::mouseMove (const juce::MouseEvent& e) { setMouseCursor (nameArea().contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
void CabbyEditor::Card::mouseUp (const juce::MouseEvent& e) { if (nameArea().contains (e.getPosition())) owner.showList (slot); }

// ---------------------------------------------------------------- the window
CabbyEditor::CabbyEditor (CabbyProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      tone ("Tone", "Every cabinet's sound over the others, and all together in black", Push::tab, fonts, taxi),
      timing ("Timing", "The first three thousandths of a second of each cabinet, one under the other", Push::tab, fonts, taxi),
      on ("On", "Off lets the sound through untouched", Push::lamp, fonts, taxi),
      align ("Line Up", "Moves the cabinets so their sound arrives together. Off leaves each file's own timing", Push::lamp, fonts, taxi),
      fixes ("Smart Fixes", "Switches Even Out, Leader and Smart EQ off and on together, at the same loudness, for a fair comparison", Push::lamp, fonts, taxi),
      board (p, fonts)
{
    setLookAndFeel (&look); emblem = juce::Drawable::parseSVGPath (emblemPath);
    addAndMakeVisible (content);
    back.owner = this; back.setInterceptsMouseClicks (false, false); back.setBufferedToImage (true); content.addAndMakeVisible (back);
    juce::StringArray factory; for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "Cabby", factory, [this] (int i) { processor.applyPreset (i); refresh(); }); content.addAndMakeVisible (*presets);

    folderButton.setTooltip ("Pick a folder of cabinet IRs (WAV, AIFF or FLAC, any sample rate, folders inside it too). The first five load at once");
    folderButton.onClick = [this] { chooseFolder(); };
    fiveOn.setTooltip ("Load the next five from the folder"); fiveBack.setTooltip ("Load the five before these");
    auto page = [this] (int by)
    {
        int at = 0; for (int i = 0; i < numSlots; ++i) if (const int n = processor.libraryIndexOf (i); n >= 0) { at = by > 0 ? juce::jmax (at, n + 1) : i == 0 || at == 0 ? n : juce::jmin (at, n); }
        const int count = (int) processor.getLibrary().size(); if (by < 0) at = juce::jmax (0, at - numSlots); if (at >= count) at = 0;
        juce::String e; processor.loadFive (at, e); say (e);
    };
    fiveOn.onClick = [page] { page (1); }; fiveBack.onClick = [page] { page (-1); };
    for (auto* l : { &folderLabel, &boardLine }) { l->setColour (juce::Label::textColourId, cream); l->setInterceptsMouseClicks (false, false); l->setMinimumHorizontalScale (0.7f); content.addAndMakeVisible (l); }
    folderLabel.setFont (Fonts::of (fonts.label, 16)); boardLine.setFont (Fonts::of (fonts.title, 16));
    tone.onClick = [this] { showTiming (false); }; timing.onClick = [this] { showTiming (true); };
    on.onClick = [this] { toggle ("active"); }; align.onClick = [this] { toggle ("align"); }; fixes.onClick = [this] { toggle ("fixes"); };
    for (auto* c : std::initializer_list<juce::Component*> { &folderButton, &fiveBack, &fiveOn, &tone, &timing, &on, &align, &fixes, &board }) content.addAndMakeVisible (c);
    for (int i = 0; i < numSlots; ++i) content.addAndMakeVisible (cards.add (new Card (*this, i)));

    struct Spec { const char* id; const char* name; const char* help; int kind; };      // 0 percent, 1 Hz, 2 dB
    for (auto& s : { Spec { "even", "Even Out", "Brings down the tones that pile up because several cabinets agree on them", 0 },
                     Spec { "lead", "Leader", "In the lows, the mids and the highs the sweetest cabinet leads, and the others make room for it", 0 },
                     Spec { "smart", "Smart EQ", "Tames what sticks out of the whole group, such as boom and harshness, and steers it to the flavor", 0 },
                     Spec { "around", "Around", "Seats the cabinets around you: 1 in front, 2 and 3 at the sides, 4 and 5 far out and a little later", 0 },
                     Spec { "lowcut", "Low Cut", "Takes away rumble under this note. All the way down is off", 1 },
                     Spec { "highcut", "High Cut", "Takes away fizz above this. All the way up is off", 1 },
                     Spec { "output", "Output", "How loud Cabby is. The blend itself always stays as loud as one cabinet", 2 } })
    {
        auto* k = knobs.add (new Knob (s.name, s.help, 52, cream, fonts)); auto* prm = processor.apvts.getParameter (s.id); content.addAndMakeVisible (k);
        attachments.push_back (std::make_unique<SA> (processor.apvts, s.id, *k)); k->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        const int kind = s.kind; const bool low = juce::String (s.id) == "lowcut";
        k->textFromValueFunction = [kind, low] (double v) -> juce::String
        {
            if (kind == 0) return juce::String (juce::roundToInt (v)) + "%";
            if (kind == 2) return (v > 0.04 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + " dB";
            if (low ? v < 20.5 : v > 19900) return "Off";
            return v < 1000 ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v / 1000, 1) + " kHz";
        };
        k->updateText();
    }
    static const char* const leadId[] { "leadlow", "leadmid", "leadhigh" }; static const char* const zone[] { "Lows", "Mids", "Highs" };
    for (int z = 0; z < 3; ++z)
    {
        auto& b = leaders[z]; b.addItem (juce::String (zone[z]) + ": Auto", 1); for (int i = 0; i < numSlots; ++i) b.addItem (juce::String (zone[z]) + ": Cab " + juce::String (i + 1), i + 2);
        b.setTooltip (juce::String ("Who leads the ") + juce::String (zone[z]).toLowerCase() + ". Auto picks the smoothest and strongest, or pick one by ear"); content.addAndMakeVisible (b);
        boxAttachments.push_back (std::make_unique<CA> (processor.apvts, leadId[z], b));
    }
    for (auto* n : { "Natural", "Warm", "Bite", "Open" }) flavor.addItem (juce::String ("Flavor: ") + n, flavor.getNumItems() + 1);
    flavor.setTooltip ("Where Smart EQ steers the group. Natural only tames. Warm rounds it off, Bite brings out the pick, Open adds air"); content.addAndMakeVisible (flavor);
    boxAttachments.push_back (std::make_unique<CA> (processor.apvts, "flavor", flavor));

    showTiming (false); refresh();
    setResizable (true, true); setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH); setSize (baseW, baseH);
    startTimerHz (20);
}

CabbyEditor::~CabbyEditor() { stopTimer(); setLookAndFeel (nullptr); }

void CabbyEditor::showTiming (bool t) { board.setTiming (t); tone.setToggleState (! t, juce::dontSendNotification); timing.setToggleState (t, juce::dontSendNotification);
    board.setTooltip (t ? "With Line Up on, the first big swings stand under each other. Dashed or pale cabinets are not in the blend" : "Thin lines: each cabinet as it sits in the blend. Thick: all together. Yellow: what Smart Fixes change. Dashed: not in the blend"); }
void CabbyEditor::set (const juce::String& id, float value)
{
    auto* p = processor.apvts.getParameter (id); const float v = p->convertTo0to1 (value);
    if (! juce::approximatelyEqual (v, p->getValue())) { p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); }
}
void CabbyEditor::toggle (const juce::String& id) { set (id, get (id) > 0.5f ? 0.0f : 1.0f); refresh(); }

void CabbyEditor::timerCallback()
{
    refresh(); int focus = -1; for (auto* c : cards) if (c->isMouseOver (true)) focus = c->slot; board.setFocus (focus);
}

void CabbyEditor::refresh()
{
    if (auto r = processor.getResult(); r != shown) { shown = r; board.show (r); }
    auto light = [] (Push& b, bool v) { b.setToggleState (v, juce::dontSendNotification); };
    light (on, get ("active") > 0.5f); light (align, get ("align") > 0.5f); light (fixes, get ("fixes") > 0.5f);
    const bool noted = note.isNotEmpty() && juce::Time::getMillisecondCounter() < noteUntil;
    boardLine.setText (noted ? note : board.message(), juce::dontSendNotification); boardLine.setColour (juce::Label::textColourId, noted ? taxi : cream);
    const int n = (int) processor.getLibrary().size();
    folderLabel.setText (n > 0 ? processor.getFolder().getFileName() + ": " + juce::String (n) + (n == 1 ? " cabinet" : " cabinets") : juce::String ("Load a folder from any IR maker, or drop files on the cabs"), juce::dontSendNotification);
    fiveOn.setEnabled (n > numSlots); fiveBack.setEnabled (n > numSlots);
    if (shown == nullptr) return;
    for (auto* c : cards)
    {
        const auto& f = shown->fit[(size_t) c->slot]; auto id = [&] (const char* what) { return CabbyProcessor::slotId (what, c->slot); };
        light (c->mute, get (id ("mute")) > 0.5f); light (c->solo, get (id ("solo")) > 0.5f); light (c->flip, get (id ("flip")) > 0.5f);
        const bool kept = get (id ("keep")) > 0.5f, bad = f.misfit && ! kept, lined = get ("align") > 0.5f; int others = 0; for (const auto& x : shown->fit) others += x.loaded; --others;
        juce::String s;
        if (f.loaded)
        {
            if (bad) s = "Doesn't fit the others: " + juce::String (juce::roundToInt (f.score * 100)) + "% alike";
            else if (others < 1) s = processor.getCabInfo (c->slot);
            else
            {
                s << "Fits " << juce::roundToInt (f.score * 100) << "%" << (kept && f.misfit ? ", kept anyway" : "") << ".  ";
                if (std::abs (f.delayMs) < 0.005) s << (lined ? "Sets the time" : "First to arrive");
                else s << (lined ? "Moved up " : "Late by ") << juce::String (f.delayMs, 2) << " ms";
                if (f.turned && lined) s << ", turned right side up";
            }
        }
        const auto name = processor.getCabName (c->slot);
        if (s != c->line || name != c->name || bad != c->misfit || f.loaded != c->loaded || shown->sounding[(size_t) c->slot] != c->sounding)
        {
            c->line = s; c->name = name; c->misfit = bad; c->loaded = f.loaded; c->sounding = shown->sounding[(size_t) c->slot]; c->setTooltip (name + (f.loaded ? "\n" + processor.getCabInfo (c->slot) : juce::String())); c->repaint();
        }
        c->swap.setVisible (bad); c->keep.setVisible (bad);
    }
}

// ---------------------------------------------------------------- loading
void CabbyEditor::openFolder (const juce::File& dir)
{
    juce::String e; if (processor.setFolder (dir) == 0) e = "No WAV, AIFF or FLAC files in " + dir.getFileName(); else processor.loadFive (0, e);
    say (e);
}
void CabbyEditor::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Pick a folder of cabinet IRs", processor.getFolder().isDirectory() ? processor.getFolder() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& c) { if (c.getResult().isDirectory()) openFolder (c.getResult()); });
}
void CabbyEditor::chooseFile (int slot)
{
    chooser = std::make_unique<juce::FileChooser> ("Pick a cabinet IR", processor.getFolder().isDirectory() ? processor.getFolder() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, slot] (const juce::FileChooser& c) { if (! c.getResult().existsAsFile()) return; juce::String e; processor.loadFile (slot, c.getResult(), e); say (e); });
}
void CabbyEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (files.size() == 1 && juce::File (files[0]).isDirectory()) { openFolder (files[0]); return; }
    const auto at = content.getLocalPoint (this, juce::Point<int> (x, y)); int slot = 0; for (auto* c : cards) if (c->getBounds().contains (at)) slot = c->slot;
    juce::String e; for (auto& f : files) if (slot < numSlots && processor.loadFile (slot, f, e)) ++slot;
    say (e);
}

void CabbyEditor::showList (int slot)
{
    juce::PopupMenu m; const auto& lib = processor.getLibrary(); const int at = processor.libraryIndexOf (slot);
    m.addItem ("Load a file...", [this, slot] { chooseFile (slot); });
    if (! lib.empty())
    {
        m.addSectionHeader (processor.getFolder().getFileName()); bool groups = false; for (auto& e : lib) groups = groups || e.group != lib[0].group;
        juce::PopupMenu sub; bool ticked = false;
        for (size_t i = 0; i < lib.size(); ++i)
        {
            const bool here = (int) i == at; ticked = ticked || here;
            (groups ? sub : m).addItem (lib[i].name, true, here, [this, slot, i] { juce::String e; processor.loadItem (slot, (int) i, e); say (e); });
            if (groups && (i + 1 == lib.size() || lib[i + 1].group != lib[i].group)) { m.addSubMenu (lib[i].group.isEmpty() ? juce::String ("Others") : lib[i].group, sub, true, nullptr, ticked); sub.clear(); ticked = false; }
        }
    }
    m.addSectionHeader ("Built in"); const auto now = processor.getCabName (slot);
    for (int h = 0; h < 3; ++h)
    {
        juce::PopupMenu sub; for (int k = 0; k < 5; ++k) { const juce::String n = houseName (h * 5 + k); sub.addItem (n.fromFirstOccurrenceOf (" - ", false, false), true, n == now, [this, slot, i = h * 5 + k] { processor.loadHouse (slot, i); say ({}); }); }
        m.addSubMenu (houses()[(size_t) h].name, sub);
    }
    m.addSeparator(); m.addItem ("Take it out", cards[slot]->loaded, false, [this, slot] { processor.clearCab (slot); say ({}); });
    m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (cards[slot]).withMaximumNumColumns (4));
}

void CabbyEditor::showPicks (int slot)
{
    juce::PopupMenu m; const auto picks = processor.getPicks (slot);
    m.addSectionHeader (picks.empty() ? (processor.isBuilding() ? "Still listening. Try again in a moment" : "Nothing in this folder fits better") : "Best fits");
    for (const auto& p : picks) m.addItem (p.name + "   " + juce::String (juce::roundToInt (p.score * 100)) + "%", [this, slot, p] { juce::String e; processor.loadPick (slot, p, e); say (e); });
    m.addSeparator(); m.addItem ("Choose another...", [this, slot] { showList (slot); });
    m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (cards[slot]->swap));
}

// ---------------------------------------------------------------- the paper it is printed on
void CabbyEditor::paint (juce::Graphics& g) { g.fillAll (army); }

void CabbyEditor::paintBack (juce::Graphics& g)
{
    g.fillAll (army); juce::Random grain (41); g.setColour (ink.withAlpha (0.10f));
    for (int i = 0; i < 420; ++i) { const float x = grain.nextFloat() * baseW, y = grain.nextFloat() * baseH; cutLine (g, { x, y }, { x + 20 + grain.nextFloat() * 90, y + grain.nextFloat() }, 1.4f); }
    g.setColour (taxi); g.fillRect (0, 0, baseW, 56); g.setColour (ink.withAlpha (0.06f));
    for (int i = 0; i < 60; ++i) { const float x = grain.nextFloat() * baseW, y = grain.nextFloat() * 54; cutLine (g, { x, y }, { x + 30 + grain.nextFloat() * 90, y }, 1.4f); }
    checkers (g, { 0, 56, (float) baseW, 12 }, 6); g.setColour (ink); g.fillRect (0, 54, baseW, 2); g.fillRect (0, 68, baseW, 2);
    g.setFont (Fonts::of (fonts.title, 40)); g.drawText ("Cabby", 22, 4, 150, 48, juce::Justification::centredLeft, false);
    drawTaxi (g, 150, 6, 0.80f);
    g.setFont (Fonts::of (fonts.caps, 15)); g.drawText ("Five cabinets, one ride", 262, 16, 230, 26, juce::Justification::centredLeft, false);

    const auto b = board.getBounds().toFloat(); g.setColour (ink); g.fillRoundedRectangle (b.expanded (5).withBottom (b.getBottom() + 31), 6);
    const juce::Rectangle<float> dash (12, 578, baseW - 24, 132); g.setColour (ink); g.fillRoundedRectangle (dash.translated (2, 3), 9); g.setColour (armyDark); g.fillRoundedRectangle (dash, 9);
    g.setColour (ink.withAlpha (0.18f)); for (int i = 0; i < 90; ++i) { const float x = dash.getX() + grain.nextFloat() * (dash.getWidth() - 100), y = dash.getY() + 4 + grain.nextFloat() * 122; cutLine (g, { x, y }, { x + 20 + grain.nextFloat() * 70, y }, 1.4f); }
    g.setColour (ink); g.drawRoundedRectangle (dash, 9, 2.6f);
    g.setColour (cream.withAlpha (0.25f)); for (float x : { 136.0f, 538.0f, 898.0f }) g.fillRect (x, 592.0f, 1.5f, 104.0f);

    g.setColour (cream); g.fillPath (emblem, emblem.getTransformToScaleToFit ({ 940, 594, 50, 50 }, true));
    g.setFont (Fonts::of (fonts.title, 18)); g.drawText ("Umberfield", 905, 650, 120, 20, juce::Justification::centred, false);
    g.setFont (Fonts::of (fonts.caps, 13)); g.drawText ("Audio", 905, 670, 120, 16, juce::Justification::centred, false);
}

void CabbyEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW)); content.setBounds (0, 0, baseW, baseH); back.setBounds (content.getLocalBounds());
    presets->setBounds (560, 14, baseW - 580, 28);
    folderButton.setBounds (20, 78, 116, 27); folderLabel.setBounds (142, 78, 470, 27); fiveBack.setBounds (622, 78, 96, 27); fiveOn.setBounds (722, 78, 96, 27); tone.setBounds (864, 78, 74, 27); timing.setBounds (944, 78, 76, 27);
    board.setBounds (20, 115, baseW - 40, 186); boardLine.setBounds (22, 303, baseW - 44, 26);
    for (int i = 0; i < numSlots; ++i) cards[i]->setBounds (12 + i * 204, 338, 200, 234);
    on.setBounds (24, 594, 104, 26); align.setBounds (24, 630, 108, 26); fixes.setBounds (24, 666, 112, 26);
    const float x[] { 186, 270, 354, 588, 672, 756, 842 }; for (int i = 0; i < 7; ++i) knobs[i]->placeAt (x[i], 632);
    for (int z = 0; z < 3; ++z) leaders[z].setBounds (404, 588 + z * 28, 126, 25);
    flavor.setBounds (404, 672, 126, 25);
}
