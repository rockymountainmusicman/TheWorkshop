#include "PluginEditor.h"
#include "Fonts.h"
#include "Emblem.h"

namespace brick
{
namespace
{
    using P = juce::Point<float>;
    const juce::Colour ink (0xff1e2126), paper (0xffe9e6dc), fog (0xffc7c9c4), light (0xffeebe52), clay (0xffa65a45), clayDark (0xff7d3f30), cream (0xfff1e8cd);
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

    // the tools on the cards, in a 100 x 100 box: a trowel, a hammer and a stack of bricks
    void drawTool (juce::Graphics& g, juce::Rectangle<float> box, int tool, bool lit)
    {
        juce::Graphics::ScopedSaveState save (g);
        const float s = std::min (box.getWidth(), box.getHeight()) / 100.0f;
        g.addTransform (juce::AffineTransform::translation (-50.0f, -50.0f).scaled (s).translated (box.getCentreX(), box.getCentreY()));
        const juce::PathStrokeType line (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        auto shape = [&] (const juce::Path& p, juce::Colour fill) { g.setColour (fill); g.fillPath (p); g.setColour (ink); g.strokePath (p, line); };
        const auto metal = lit ? paper : fog;
        if (tool == wall::clean)
        {
            juce::Path neck, blade, handle;
            blade.startNewSubPath (6, 90); blade.quadraticTo (14, 52, 36, 32); blade.lineTo (66, 62); blade.quadraticTo (44, 82, 6, 90); blade.closeSubPath();
            neck.startNewSubPath (51, 47); neck.quadraticTo (58, 32, 66, 36);
            handle.addRoundedRectangle (62.0f, 26.0f, 38.0f, 15.0f, 7.0f); handle.applyTransform (juce::AffineTransform::rotation (-0.78f, 64.0f, 35.0f));
            g.setColour (ink); g.strokePath (neck, juce::PathStrokeType (9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            shape (blade, metal); shape (handle, light);
            g.setColour (ink); for (int i = 0; i < 4; ++i) cutLine (g, { 24.0f + 7.0f * (float) i, 78.0f - 3.0f * (float) i }, { 38.0f + 6.0f * (float) i, 60.0f - 2.0f * (float) i }, 2.6f);
        }
        else if (tool == wall::punch)
        {
            juce::Path handle, head;
            handle.addRoundedRectangle (43.0f, 30.0f, 14.0f, 66.0f, 5.0f);
            head.startNewSubPath (12, 12); head.lineTo (66, 12); head.quadraticTo (84, 14, 94, 34); head.quadraticTo (78, 30, 66, 38); head.lineTo (12, 38); head.closeSubPath();
            const auto lean = juce::AffineTransform::rotation (0.35f, 50.0f, 50.0f); handle.applyTransform (lean); head.applyTransform (lean);
            shape (handle, light); shape (head, metal);
        }
        else
            for (int row = 0; row < 3; ++row)
                for (int i = 0; i < 2; ++i)
                {
                    juce::Path b; const float x = (row == 1 ? 14.0f : 4.0f) + 42.0f * (float) i;
                    b.addRoundedRectangle (x, 14.0f + 25.0f * (float) row, 40.0f, 23.0f, 3.0f);
                    shape (b, (row + i) % 2 == 0 ? clay.brighter (lit ? 0.35f : 0.1f) : metal);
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
Knob::Knob (const juce::String& name, const juce::String& help, float diameter, juce::Colour words, const Fonts& f) : d (diameter), letters (words), fonts (f)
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
    g.setColour (letters);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = ((float) i / 5.0f - 1.0f) * sweep;
        g.drawLine ({ turned (c, a, r + 5.0f), turned (c, a, r + (i % 5 == 0 ? 12.0f : 9.0f)) }, i % 5 == 0 ? 2.0f : 1.2f);
    }
    drawKnob (g, c, r, ((float) valueToProportionOfLength (getValue()) * 2.0f - 1.0f) * sweep);
    auto words = getLocalBounds().toFloat().withTop (c.y + r + 8.0f);
    g.setColour (letters); g.setFont (Fonts::of (fonts.title, d > 80.0f ? 20.0f : 15.0f));
    g.drawText (getName(), words.removeFromTop (d > 80.0f ? 22.0f : 18.0f), juce::Justification::centred, false);
    g.setColour (letters.withAlpha (over || hasKeyboardFocus (false) ? 1.0f : 0.8f)); g.setFont (Fonts::of (fonts.label, 15.0f));
    g.drawText (getTextFromValue (getValue()), words.removeFromTop (16.0f), juce::Justification::centred, false);
}

Push::Push (const juce::String& words, const juce::String& help, const Fonts& f, int t, const juce::String& l)
    : juce::Button (words), tool (t), line (l), fonts (f)
{
    setTooltip (help); setTitle (words);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Push::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat();
    const bool lit = getToggleState();
    if (tool < 0)
    {
        const P c (12.0f, r.getCentreY());
        g.setColour (lit ? light : ink.brighter (0.25f)); g.fillEllipse (c.x - 8, c.y - 8, 16, 16);
        g.setColour (ink); g.drawEllipse (c.x - 8, c.y - 8, 16, 16, 2.0f);
        g.setColour (ink.withAlpha (over ? 1.0f : 0.9f)); g.setFont (Fonts::of (fonts.title, 15.0f));
        g.drawText (getName(), r.withTrimmedLeft (27), juce::Justification::centredLeft, false);
        return;
    }
    r = r.reduced (1.5f);
    g.setColour (lit ? clay : over ? paper.brighter (0.3f) : paper); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (ink); g.drawRoundedRectangle (r, 5.0f, lit ? 3.0f : 1.8f);
    auto inside = r.reduced (12.0f, 7.0f);
    drawTool (g, inside.removeFromLeft (48.0f), tool, lit);
    inside.removeFromLeft (12.0f);
    g.setColour (lit ? paper : ink); g.setFont (Fonts::of (fonts.title, 23.0f));
    g.drawText (getName(), inside.removeFromTop (26.0f), juce::Justification::bottomLeft, false);
    g.setFont (Fonts::of (fonts.label, 15.5f)); g.drawText (line, inside, juce::Justification::centredLeft, false);
}

// ---------------------------------------------------------------- the wall
WallView::WallView (BricklayerProcessor& p, const Fonts& f) : processor (p), fonts (f)
{
    setOpaque (true);
    setTooltip ("Dark: what comes out. Grey: how high it was before the wall. Bricks light up where a peak went over. Click to reset Highest");
    mortar.setInterceptsMouseClicks (false, false);
    mortar.setBufferedToImage (true);
    addAndMakeVisible (mortar);
}

void WallView::resized()
{
    const auto r = wallArea();
    mortar.setBounds (0, 0, getWidth(), juce::roundToInt (r.getHeight() * above / (above + below)) + 3);
}

void WallView::tick()
{
    const float now = processor.reductionDb.load();
    shownCut += (now - shownCut) * (now > shownCut ? 0.7f : 0.12f);

    // the picture moves only while there is a peak somewhere on it
    constexpr auto size = (juce::uint32) BricklayerProcessor::historySize;
    const auto count = processor.historyCount.load (std::memory_order_acquire);
    const bool moved = count != seen;
    if (count - seen > size) seen = count - size;
    for (; seen != count; ++seen)
        if (processor.historyIn[seen % size].load (std::memory_order_relaxed) > -below) lastPeak = seen + 1;
    bool warn = false;
    const auto words = message (warn) + cutText() + topText() + juce::String (processor.apvts.getRawParameterValue ("ceiling")->load(), 1);
    if ((moved && lastPeak != 0 && count - lastPeak <= (juce::uint32) getWidth()) || words != shownWords)
    {
        shownWords = words;
        repaint();
    }
}

juce::String WallView::cutText() const { return "Taking off " + juce::String (juce::jmax (0.0f, shownCut), 1) + " dB"; }
juce::String WallView::topText() const
{
    const float top = processor.highestOutDb.load();
    return "Highest out " + (top < -99.0f ? juce::String ("--") : juce::String (top, 1) + " dBTP");
}

juce::String WallView::message (bool& warn) const
{
    auto on = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load() > 0.5f; };
    warn = false;
    if (! on ("active")) return "Off. Nothing is being held back";
    if (on ("rest"))     { warn = true; return "You hear only what the wall takes off"; }
    switch (processor.foremanState.load())
    {
        case wall::Foreman::easy:    return "Easy going. Hardly a peak to stop";
        case wall::Foreman::working: return "The wall is working. The music has room";
        case wall::Foreman::hot:     warn = true; return "Running hot! Turn Input down about " + juce::String (juce::roundToInt (processor.comeDownDb.load())) + " dB";
        default:                     return "Ready when you are";
    }
}

void WallView::paint (juce::Graphics& g)
{
    g.fillAll (ink);
    const auto r = wallArea(), words = getLocalBounds().toFloat().withTop (r.getBottom());
    const float perDb = r.getHeight() / (above + below), line = r.getY() + above * perDb;

    g.setColour (cream); g.fillRect (r.withTop (line));
    g.setColour (clay);  g.fillRect (r.withBottom (line));
    g.setColour (ink.withAlpha (0.25f));
    for (float down : { 10.0f, 20.0f }) g.fillRect (r.getX(), line + down * perDb, r.getWidth(), 1.0f);

    // the peaks, newest on the right, one step for each 10 ms: three outlines, each filled in one go
    const auto count = processor.historyCount.load (std::memory_order_acquire);
    const int columns = (int) juce::jmin ((juce::uint32) r.getWidth(), (juce::uint32) BricklayerProcessor::historySize - 8, count);
    juce::Path before, after, hit;
    // draws steps from right to left; neighbours of the same height become one step, and gaps close the outline
    struct Steps
    {
        juce::Path& path; const float base; float height = 0.0f;
        void to (float x, float h)
        {
            if (juce::approximatelyEqual (h, height)) return;
            if (height > 0.0f) path.lineTo (x, base - height); else path.startNewSubPath (x, base);
            path.lineTo (x, base - juce::jmax (0.0f, h));
            if (h <= 0.0f) path.closeSubPath();
            height = h;
        }
    };
    Steps grey { before, r.getBottom() }, dark { after, r.getBottom() }, glow { hit, line };
    const float full = r.getBottom() - line;
    for (int i = 0; i < columns; ++i)
    {
        const auto k = (size_t) ((count - 1 - (juce::uint32) i) % (juce::uint32) BricklayerProcessor::historySize);
        const float in = processor.historyIn[k].load (std::memory_order_relaxed), x = r.getRight() - (float) i;
        const float out = juce::jmin (0.0f, in - processor.historyCut[k].load (std::memory_order_relaxed));
        grey.to (x, juce::jmax (0.0f, full + juce::jmin (0.0f, in) * perDb));
        dark.to (x, juce::jmax (0.0f, full + out * perDb));
        glow.to (x, juce::jlimit (0.0f, above, in) * perDb);
    }
    for (auto* s : { &grey, &dark, &glow }) s->to (r.getRight() - (float) columns, 0.0f);
    g.setColour (fog.darker (0.12f)); g.fillPath (before);
    g.setColour (ink);                g.fillPath (after);
    g.setColour (light);              g.fillPath (hit);

    // the levels, on little paper labels so they can be read over the peaks
    const float ceiling = processor.apvts.getRawParameterValue ("ceiling")->load();
    g.setFont (Fonts::of (fonts.label, 13.5f));
    for (int k = 0; k < 3; ++k)
    {
        const float down = 10.0f * (float) k;
        const juce::Rectangle<float> tag (r.getX() + 4.0f, line + down * perDb + (k == 0 ? 5.0f : -8.0f), 40.0f, 16.0f);
        g.setColour (paper); g.fillRoundedRectangle (tag, 3.0f); g.setColour (ink); g.drawRoundedRectangle (tag, 3.0f, 1.2f);
        g.drawText (juce::String (ceiling - down, 1), tag, juce::Justification::centred, false);
    }

    // the foreman's line, and the two numbers that matter
    bool warn = false; const auto says = message (warn);
    g.setColour (warn ? light : ink); g.fillRect (words);
    g.setColour (paper); g.fillRect (words.withHeight (2.0f));
    const auto lineOne = words.withTrimmedTop (4.0f).withHeight (30.0f), lineTwo = words.withTrimmedTop (33.0f).withTrimmedBottom (5.0f).reduced (14.0f, 0.0f);
    g.setColour (warn ? ink : paper); g.setFont (Fonts::of (fonts.title, 19.0f));
    g.drawText (says, lineOne, juce::Justification::centred, false);
    g.setFont (Fonts::of (fonts.label, 17.0f));
    g.drawText (cutText(), lineTwo, juce::Justification::centredLeft, false);
    g.drawText (topText(), lineTwo, juce::Justification::centredRight, false);
}

// the mortar and the shading go over the light, so the bricks themselves seem to glow
void WallView::Mortar::paint (juce::Graphics& g)
{
    constexpr int courses = 4;
    const float right = (float) getWidth(), line = static_cast<WallView*> (getParentComponent())->wallArea().getHeight() * above / (above + below), h = line / (float) courses, w = 44.0f;
    for (int c = 0; c < courses; ++c)
    {
        const float y = h * (float) c;
        g.setColour (ink); g.fillRect (0.0f, y - 1.0f, right, 2.2f);
        for (float x = c % 2 == 0 ? 0.0f : w * -0.5f; x < right; x += w)
        {
            g.setColour (ink); g.fillRect (x - 1.1f, y, 2.2f, h);
            g.setColour (ink.withAlpha (0.5f));
            for (int q = 0; q < 3; ++q) cutLine (g, { x + w * (0.45f + 0.12f * (float) q), y + h - 3.0f - 3.0f * (float) q }, { x + w - 4.0f, y + h - 3.0f - 3.0f * (float) q }, 1.3f);
        }
    }
    g.setColour (ink); g.fillRect (0.0f, line - 2.0f, right, 4.0f);
}
}

// ---------------------------------------------------------------- the window
using namespace brick;

BricklayerEditor::BricklayerEditor (BricklayerProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      input   ("Input",   "How hard the music is pushed against the wall. Further up is louder, until the foreman complains", 116.0f, paper, fonts),
      ceiling ("Ceiling", "Nothing comes out louder than this. -1.0 is the usual choice for streaming and MP3", 116.0f, paper, fonts),
      release ("Release", "How quickly the level comes back after a peak. Short is louder, long is smoother", 54.0f, ink, fonts),
      view (p, fonts),
      on ("On", "Off passes the sound through untouched, with the same delay, so nothing jumps", fonts),
      truePeak ("True Peak", "Also catches the peaks that appear between the samples when the music is played back or turned into an MP3", fonts),
      link ("Link", "Both channels come down together, so the stereo picture stays put", fonts),
      autoRelease ("Auto Release", "Single peaks recover quickly and long loud passages slowly, so it does not pump", fonts),
      match ("Match Loudness", "Turns the result down by the Input gain, to compare fairly with On and Off. Switch it off before you bounce", fonts),
      rest ("Hear the Rest", "Plays only what the wall takes off. If you can make out the song in it, ease off. It is never written into a bounce", fonts)
{
    setLookAndFeel (&look);
    emblem = juce::Drawable::parseSVGPath (emblemPath);
    auto& s = processor.apvts;

    addAndMakeVisible (content);
    back.owner = this; back.setInterceptsMouseClicks (false, false); back.setBufferedToImage (true);
    content.addAndMakeVisible (back);

    juce::StringArray factory;
    for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "The Bricklayer", factory, [this] (int i) { processor.applyPreset (i); refresh(); });
    content.addAndMakeVisible (*presets);

    struct Bind { Knob& k; const char* id; };
    for (auto& b : { Bind { input, "input" }, Bind { ceiling, "ceiling" }, Bind { release, "release" } })
    {
        content.addAndMakeVisible (b.k);
        attachments.push_back (std::make_unique<SA> (s, b.id, b.k));
        b.k.setDoubleClickReturnValue (true, s.getParameterRange (b.id).convertFrom0to1 (s.getParameter (b.id)->getDefaultValue()));
        const bool db = &b.k != &release, plus = &b.k == &input;
        b.k.textFromValueFunction = [db, plus] (double v) { return db ? (plus && v > 0.04 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + (plus ? " dB" : " dBTP") : juce::String (juce::roundToInt (v)) + " ms"; };
        b.k.updateText();
    }
    content.addAndMakeVisible (view);

    static const char* names[] = { "Clean", "Punch", "Thick" };
    static const char* lines[] = { "Hides its work. For masters", "Lets drums snap", "Dense and held together" };
    for (int i = 0; i < 3; ++i)
    {
        auto* b = characters.add (new Push (names[i], "Switch while it plays to compare. The ceiling holds with all three", fonts, i, lines[i]));
        b->onClick = [this, i] { tap ("character", (float) i); };
        content.addAndMakeVisible (b);
    }
    struct Lamp { Push& b; const char* id; };
    for (auto& l : { Lamp { on, "active" }, Lamp { truePeak, "truepeak" }, Lamp { link, "link" }, Lamp { autoRelease, "autorelease" }, Lamp { match, "match" }, Lamp { rest, "rest" } })
    {
        l.b.onClick = [this, id = l.id] { tap (id, get (id) > 0.5f ? 0.0f : 1.0f); };
        content.addAndMakeVisible (l.b);
    }

    refresh();
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (30);
}

BricklayerEditor::~BricklayerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void BricklayerEditor::tap (const char* id, float value)
{
    auto* p = processor.apvts.getParameter (id);
    const float v = p->convertTo0to1 (value);
    if (! juce::approximatelyEqual (v, p->getValue())) { p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); }
    refresh();
}

void BricklayerEditor::refresh()
{
    auto set = [] (Push& b, bool v) { b.setToggleState (v, juce::dontSendNotification); };
    for (int i = 0; i < 3; ++i) set (*characters[i], i == (int) get ("character"));
    set (on, get ("active") > 0.5f); set (truePeak, get ("truepeak") > 0.5f); set (link, get ("link") > 0.5f);
    set (autoRelease, get ("autorelease") > 0.5f); set (match, get ("match") > 0.5f); set (rest, get ("rest") > 0.5f);
}

void BricklayerEditor::paint (juce::Graphics& g) { g.fillAll (fog); }

void BricklayerEditor::paintBack (juce::Graphics& g)
{
    g.fillAll (fog);
    juce::Random grain (76);
    g.setColour (ink.withAlpha (0.045f));
    for (int i = 0; i < 260; ++i) { const float x = grain.nextFloat() * baseW, y = grain.nextFloat() * baseH; cutLine (g, { x, y }, { x + 20 + grain.nextFloat() * 90, y + grain.nextFloat() }, 1.4f); }

    g.setColour (ink); g.setFont (Fonts::of (fonts.title, 34.0f));
    g.drawText ("The Bricklayer", 22, 8, 330, 38, juce::Justification::centredLeft, false);

    const juce::Rectangle<float> panel (20, 134, baseW - 40, 300);
    g.setColour (ink); g.fillRoundedRectangle (panel.translated (3, 4), 7.0f);
    g.setColour (clayDark); g.fillRoundedRectangle (panel, 7.0f);
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip; clip.addRoundedRectangle (panel, 7.0f); g.reduceClipRegion (clip);
        g.setColour (paper.withAlpha (0.06f));
        for (int i = 0; i < 220; ++i) { const float x = panel.getX() + grain.nextFloat() * panel.getWidth(), y = panel.getY() + grain.nextFloat() * panel.getHeight(); cutLine (g, { x, y }, { x + 20 + grain.nextFloat() * 80, y }, 1.3f); }
        // two courses of brick along the foot of the panel
        for (int c = 0; c < 2; ++c)
            for (float x = panel.getX() - (c == 0 ? 0.0f : 22.0f); x < panel.getRight(); x += 44.0f)
            {
                const juce::Rectangle<float> b (x + 1.5f, panel.getBottom() - 36.0f + 18.0f * (float) c, 41.0f, 15.0f);
                g.setColour (clay); g.fillRect (b); g.setColour (ink); g.drawRect (b.expanded (1.0f), 2.0f);
            }
    }
    g.setColour (ink); g.drawRoundedRectangle (panel, 7.0f, 3.0f);
    g.fillRoundedRectangle (view.getBounds().toFloat().expanded (6.0f), 7.0f);
    for (float x : { panel.getX() + 14, panel.getRight() - 14 })
    {
        const float y = panel.getY() + 14;
        g.setColour (paper); g.fillEllipse (x - 6, y - 6, 12, 12); g.setColour (ink); g.drawEllipse (x - 6, y - 6, 12, 12, 1.6f);
        g.drawLine ({ turned ({ x, y }, x + y, 5), turned ({ x, y }, x + y + 3.1416f, 5) }, 1.8f);
    }

    // the maker's mark
    g.setColour (ink);
    g.fillPath (emblem, emblem.getTransformToScaleToFit ({ baseW - 192, 466, 30, 50 }, true));
    g.setFont (Fonts::of (fonts.title, 19.0f)); g.drawText ("Umberfield", baseW - 156, 470, 130, 22, juce::Justification::centredLeft, false);
    g.setFont (Fonts::of (fonts.caps, 13.0f)); g.drawText ("Audio", baseW - 156, 492, 130, 18, juce::Justification::centredLeft, false);
}

void BricklayerEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    content.setBounds (0, 0, baseW, baseH);
    presets->setBounds (390, 14, baseW - 410, 28);
    for (int i = 0; i < 3; ++i) characters[i]->setBounds (20 + i * 289, 58, 282, 66);

    view.setBounds (212, 148, 476, 272);
    back.setBounds (content.getLocalBounds());
    input.placeAt (113, 246); ceiling.placeAt (787, 246);

    on.setBounds (28, 462, 100, 26);          autoRelease.setBounds (28, 498, 130, 26);
    truePeak.setBounds (170, 462, 110, 26);   match.setBounds (170, 498, 150, 26);
    link.setBounds (334, 462, 100, 26);       rest.setBounds (334, 498, 140, 26);
    release.placeAt (560, 478);
}
