#include "PluginEditor.h"
#include "Emblem.h"
using namespace classicfullertonlook;

namespace
{
struct Amp { const char* name; const char* note; juce::uint32 colour; };
const Amp amps[] { { "Radio Shop '46", "Hardwood box, sweet and raw", 0xff5d3a1f }, { "Front Porch '55", "Tiny tweed, Volume only", 0xff5f7a2e }, { "Juke Joint '55", "Tweed, thick and rowdy", 0xffa9281c }, { "Fullerton '57", "Small tweed, one Tone knob", 0xffd9671a },
    { "Dance Hall '58", "Big tweed, round and wide", 0xff7a5a1e }, { "Roadhouse '58", "Tweed, four tens, lively", 0xff8c3f5a },
    { "Boardwalk '64", "Black panel, 22 watts", 0xff1f6a7a }, { "Ballroom '65", "Black panel, big and clean", 0xff1d3f73 } };

void fruit (juce::Graphics& g, float x, float y, float r)
{
    juce::Path p; p.addEllipse (x - r, y - r, r * 2, r * 2); g.setColour (orange); g.fillPath (p); hatch (g, p, red, r * 0.13f, 0.3f, 1.0f, 0.5f);
    g.setColour (flesh.brighter (0.5f)); g.fillEllipse (x - r * 0.55f, y - r * 0.62f, r * 0.42f, r * 0.3f); g.setColour (ink); g.strokePath (p, juce::PathStrokeType (juce::jmax (1.6f, r * 0.055f)));
}
void leafAt (juce::Graphics& g, float x, float y, float len, float angle)
{
    juce::Path p; p.startNewSubPath (0, 0); p.quadraticTo (len * 0.45f, -len * 0.34f, len, 0); p.quadraticTo (len * 0.45f, len * 0.3f, 0, 0);
    p.applyTransform (juce::AffineTransform::rotation (angle).translated (x, y)); g.setColour (leaf); g.fillPath (p); hatch (g, p, ink, 4.0f, 0.2f, 1.0f, 0.4f);
    g.setColour (ink); g.strokePath (p, juce::PathStrokeType (2.0f)); g.drawLine (x, y, x + std::cos (angle) * len * 0.85f, y + std::sin (angle) * len * 0.85f, 1.4f);
}
juce::Path ridge (std::initializer_list<juce::Point<float>> pts, float floor)
{
    juce::Path p; const auto* a = pts.begin(); p.startNewSubPath (a->x, floor); for (auto& q : pts) p.lineTo (q); p.lineTo ((pts.end() - 1)->x, floor); p.closeSubPath(); return p;
}
}

//==============================================================================
Label::Label (FullertonProcessor& p) : proc (p), fetzer (p.apvts.getRawParameterValue ("heart")->load() > 0.5f)
{
    setTooltip ("The sun burns hotter the harder you push the amp. Red hot means a tube has run out of room and is clipping"); startTimerHz (30);
}

void Label::timerCallback()
{
    const float s = proc.heat.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, s * 0.8f), was = heat;
    heat += (goal - heat) * (goal > heat ? 0.6f : 0.12f); if (heat < 0.003f) heat = 0.0f;
    const float u = (float) getWidth() / W; if (std::abs (heat - was) > 0.002f) repaint (juce::Rectangle<float> (0, 0, 470 * u, 215 * u).toNearestInt());
    const bool f = proc.apvts.getRawParameterValue ("heart")->load() > 0.5f; if (f != fetzer) { fetzer = f; repaint(); }
}

void Label::drawBack (juce::Graphics& g) const
{
    static const juce::uint32 bands[] { 0xff123a5e, 0xff17486f, 0xff225e85, 0xff3a7f9b, 0xff71a5a0, 0xffb9c190, 0xffecc873, 0xfff4b65a };
    for (int i = 0; i < 8; ++i)
    {
        const float y = (float) i * 25.0f; g.setColour (juce::Colour (bands[i])); g.fillRect (0.0f, y, (float) W, i == 7 ? 130.0f : 26.0f);
        if (i) { g.setColour (juce::Colour (bands[i - 1])); for (int k = 0; k < 4; ++k) g.fillRect (0.0f, y + (float) k * 6.0f, (float) W, 4.0f - (float) k); }     // printed bands melt into each other
    }
}

void Label::drawFront (juce::Graphics& g) const
{
    const auto far = ridge ({ { 0, 158 }, { 60, 132 }, { 118, 150 }, { 190, 118 }, { 252, 150 }, { 330, 136 }, { 410, 108 }, { 470, 140 }, { 560, 116 }, { 640, 146 }, { 740, 112 }, { 820, 142 }, { 910, 120 }, { 1000, 150 } }, 215);
    g.setColour (juce::Colour (0xff7a86a8)); g.fillPath (far); hatch (g, far, juce::Colour (0xff3d4a73), 5.0f, 0.0f, 1.0f, 0.55f); g.setColour (ink); g.strokePath (far, juce::PathStrokeType (2.2f));
    const auto near = ridge ({ { 0, 190 }, { 90, 164 }, { 200, 186 }, { 300, 168 }, { 420, 190 }, { 540, 170 }, { 680, 188 }, { 800, 166 }, { 900, 184 }, { 1000, 170 } }, 222);
    g.setColour (juce::Colour (0xff5a7a4a)); g.fillPath (near); hatch (g, near, juce::Colour (0xff20402c), 4.0f, 0.0f, 1.0f, 0.6f); g.setColour (ink); g.strokePath (near, juce::PathStrokeType (2.2f));

    const float ground = 206; g.setColour (juce::Colour (0xffb9853f)); g.fillRect (0.0f, ground, (float) W, H - ground);
    const juce::Point<float> eye (430, 176); g.setColour (juce::Colour (0xff7a4f22));
    for (int i = -14; i <= 14; ++i) { juce::Path f; const float x = eye.x + (float) i * 118.0f; f.addTriangle (eye.x + (float) i * 7.0f, ground, x - 9, (float) H + 10, x + 9, (float) H + 10); g.fillPath (f); }
    juce::Random dice (57);
    for (int row = 0; row < 6; ++row)                                       // the grove, far rows first
    {
        const float d = std::pow (1.62f, (float) row), y = ground + 4.0f * d, r = 5.6f * d;
        if (y - r > H) break;
        for (int i = -40; i <= 40; ++i)
        {
            const float x = eye.x + ((float) i + 0.5f) * 15.5f * d; if (x < -r || x > W + r) continue;
            g.setColour (ink.withAlpha (0.45f)); g.fillEllipse (x - r * 0.9f, y + r * 0.45f, r * 2.1f, r * 0.7f);
            juce::Path t; for (int k = 0; k < 9; ++k) { const float a = juce::MathConstants<float>::twoPi * (float) k / 9.0f; t.addEllipse (x + std::cos (a) * r * 0.5f - r * 0.52f, y + std::sin (a) * r * 0.42f - r * 0.5f, r * 1.04f, r * 1.0f); }
            t.setUsingNonZeroWinding (true); g.setColour (ink); g.strokePath (t, juce::PathStrokeType (juce::jmax (1.4f, r * 0.12f))); g.setColour (leaf); g.fillPath (t); hatch (g, t, ink, juce::jmax (2.0f, r * 0.17f), 0.25f, 1.0f, 0.5f);
            for (int k = 0; k < (row < 2 ? 3 : 8); ++k) { const float a = dice.nextFloat() * 6.28f, q = std::sqrt (dice.nextFloat()) * r * 0.75f, s = juce::jmax (1.0f, r * 0.13f); const float fx = x + std::cos (a) * q, fy = y + std::sin (a) * q * 0.85f; g.setColour (ink); g.fillEllipse (fx - s * 1.25f, fy - s * 1.25f, s * 2.5f, s * 2.5f); g.setColour (orange.brighter (0.15f)); g.fillEllipse (fx - s, fy - s, s * 2, s * 2); }
        }
    }

    juce::GlyphArrangement word; word.addLineOfText (script (138), "Classic Fullerton", 0, 0); juce::Path w; word.createPath (w);
    const auto b = w.getBounds(); w.applyTransform (juce::AffineTransform::translation (-b.getX(), -b.getY()).scaled (590.0f / b.getWidth()).rotated (-0.055f).translated (345, 92));
    juce::Path tail; tail.startNewSubPath (470, 212); tail.cubicTo (600, 176, 780, 172, 925, 152); tail.cubicTo (800, 186, 640, 190, 470, 212); tail.closeSubPath(); w.addPath (tail);
    auto shade = w; shade.applyTransform (juce::AffineTransform::translation (5, 7));
    g.setColour (ink); g.strokePath (shade, juce::PathStrokeType (11, juce::PathStrokeType::curved)); g.strokePath (w, juce::PathStrokeType (12, juce::PathStrokeType::curved));
    g.setColour (red); g.strokePath (shade, juce::PathStrokeType (4, juce::PathStrokeType::curved)); g.fillPath (shade); g.setColour (red); g.strokePath (w, juce::PathStrokeType (6, juce::PathStrokeType::curved));
    g.setColour (cream); g.fillPath (w);
    leafAt (g, 838, 262, 74, -2.75f); leafAt (g, 930, 232, 66, -0.55f); leafAt (g, 850, 240, 56, -1.9f);
    fruit (g, 962, 268, 42); fruit (g, 838, 276, 40);
}

void Label::drawHeart (juce::Graphics& g, bool f) const                     // a tube or a transistor among the oranges
{
    const float x = 900, base = 296;
    if (f)
    {
        for (int i = -1; i < 2; ++i) { g.setColour (ink); g.fillRect (x + (float) i * 15 - 4, base - 40, 8.0f, 50.0f); g.setColour (cream.darker (0.15f)); g.fillRect (x + (float) i * 15 - 2, base - 40, 4.0f, 50.0f); }
        juce::Path can; can.startNewSubPath (x - 34, base - 34); can.lineTo (x - 34, base - 92); can.quadraticTo (x - 34, base - 106, x - 18, base - 106); can.lineTo (x + 18, base - 106); can.quadraticTo (x + 34, base - 106, x + 34, base - 92); can.lineTo (x + 34, base - 34); can.closeSubPath();
        g.setColour (juce::Colour (0xff3a3638)); g.fillPath (can); hatch (g, can, juce::Colours::black, 5.0f, 0.3f, 1.0f, 0.6f); g.setColour (ink); g.strokePath (can, juce::PathStrokeType (3.0f));
        g.setColour (cream); g.setFont (sansBold (19)); g.drawText ("J201", juce::Rectangle<float> (x - 34, base - 82, 68, 22), juce::Justification::centred, false);
        return;
    }
    juce::Path glass; glass.startNewSubPath (x - 27, base); glass.lineTo (x - 27, base - 92); glass.quadraticTo (x - 27, base - 116, x - 5, base - 118); glass.lineTo (x - 4, base - 128); glass.lineTo (x + 4, base - 128); glass.lineTo (x + 5, base - 118); glass.quadraticTo (x + 27, base - 116, x + 27, base - 92); glass.lineTo (x + 27, base); glass.closeSubPath();
    g.setColour (juce::Colour (0xffcfe0d6)); g.fillPath (glass); hatch (g, glass, blue, 5.0f, 0.5f, 1.0f, 0.4f);
    g.setColour (juce::Colour (0xff55585c)); g.fillRect (x - 15, base - 88, 30.0f, 62.0f); g.setColour (ink); g.drawRect (x - 15, base - 88, 30.0f, 62.0f, 2.0f); g.fillRect (x - 20, base - 94, 40.0f, 5.0f); g.fillRect (x - 20, base - 26, 40.0f, 5.0f);
    g.setColour (flesh.interpolatedWith (juce::Colour (0xfffff3c0), heat)); g.fillRoundedRectangle (x - 3, base - 82, 6.0f, 50.0f, 3.0f); g.setColour (ink); g.drawRoundedRectangle (x - 4, base - 83, 8.0f, 52.0f, 3.0f, 1.2f);
    g.setColour (juce::Colours::white.withAlpha (0.8f)); g.fillRoundedRectangle (x - 22, base - 96, 4.0f, 60.0f, 2.0f); g.setColour (ink); g.strokePath (glass, juce::PathStrokeType (3.0f));
}

void Label::paint (juce::Graphics& g)
{
    const float u = (float) getWidth() / W, dpi = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    const int iw = juce::roundToInt ((float) getWidth() * dpi), ih = juce::roundToInt ((float) getHeight() * dpi);
    if (back.getWidth() != iw)
    {
        back = juce::Image (juce::Image::RGB, iw, ih, true); front = juce::Image (juce::Image::ARGB, iw, ih, true); const auto t = juce::AffineTransform::scale ((float) iw / W);
        { juce::Graphics q (back); q.addTransform (t); drawBack (q); } { juce::Graphics q (front); q.addTransform (t); drawFront (q); }
    }
    const auto all = getLocalBounds().toFloat(); g.drawImage (back, all);
    {
        juce::Graphics::ScopedSaveState save (g); g.addTransform (juce::AffineTransform::scale (u)); const juce::Point<float> c (232, 134); const float r = 58.0f + 5.0f * heat;
        const auto hot = sun.interpolatedWith (juce::Colour (0xffe2401c), heat);
        g.setColour (hot.withAlpha (0.30f + 0.5f * heat));
        for (int i = 0; i < 24; ++i) { const float a = juce::MathConstants<float>::twoPi * (float) i / 24.0f, len = r * (1.35f + (i % 2 ? 0.25f : 0.5f) + heat * (i % 2 ? 0.7f : 1.3f)); juce::Path ray; ray.addTriangle (c.getPointOnCircumference (r * 1.1f, a - 0.055f), c.getPointOnCircumference (r * 1.1f, a + 0.055f), c.getPointOnCircumference (len, a)); g.fillPath (ray); }
        juce::Path disc; disc.addEllipse (c.x - r, c.y - r, r * 2, r * 2); g.setColour (hot.brighter (0.15f)); g.fillPath (disc); hatch (g, disc, red.withAlpha (0.35f + 0.5f * heat), 5.0f, 0.25f, 1.0f, 0.5f); g.setColour (ink); g.strokePath (disc, juce::PathStrokeType (2.4f));
    }
    g.drawImage (front, all);
    juce::Graphics::ScopedSaveState save (g); g.addTransform (juce::AffineTransform::scale (u)); drawHeart (g, fetzer);
}

//==============================================================================
Segments::Segments (juce::AudioProcessorValueTreeState& v, const juce::String& id, const juce::StringArray& tipText, float&)
    : link (*v.getParameter (id), [this] (float x) { for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == juce::roundToInt (x), juce::dontSendNotification); }, v.undoManager)
{
    const auto names = v.getParameter (id)->getAllValueStrings();
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (names[i])); b->setTooltip (tipText[i]); addAndMakeVisible (b); b->onClick = [this, i] { link.setValueAsCompleteGesture ((float) i); };
        b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < names.size() - 1 ? juce::Button::ConnectedOnRight : 0));
    }
    link.sendInitialUpdate();
}
void Segments::resized() { const int n = buttons.size(); for (int i = 0; i < n; ++i) { const int a = getWidth() * i / n, b = getWidth() * (i + 1) / n; buttons[i]->setBounds (a, 0, b - a + (i < n - 1 ? 1 : 0), getHeight()); } }

Crates::Crates (juce::AudioProcessorValueTreeState& v, float& scale)
    : link (*v.getParameter ("model"), [this] (float x) { for (int i = 0; i < crates.size(); ++i) crates[i]->setToggleState (i == juce::roundToInt (x), juce::dontSendNotification); }, v.undoManager)
{
    for (int i = 0; i < fullerton::Models; ++i) { auto* c = crates.add (new Crate (i, scale)); c->setTitle (amps[i].name); c->setTooltip (juce::String (amps[i].name) + ": " + amps[i].note); addAndMakeVisible (c); c->onClick = [this, i] { link.setValueAsCompleteGesture ((float) i); }; }
    link.sendInitialUpdate();
}
void Crates::resized() { const int n = crates.size() / 2, gap = getWidth() / 130, h = (getHeight() - gap) / 2; for (int i = 0; i < n * 2; ++i) { const int k = i % n, a = (getWidth() + gap) * k / n, b = (getWidth() + gap) * (k + 1) / n - gap; crates[i]->setBounds (a, i < n ? 0 : h + gap, b - a, h); } }

void Crates::Crate::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState(); const auto r = getLocalBounds().toFloat().reduced (1.5f * scale); const juce::Colour c (amps[index].colour);
    g.setColour (on ? c : cream.darker (down ? 0.18f : over ? 0.07f : 0.0f)); g.fillRoundedRectangle (r, 5 * scale);
    if (! on) { g.setColour (c); g.fillRoundedRectangle (r.withHeight (8 * scale), 4 * scale); }
    g.setColour (ink); g.drawRoundedRectangle (r, 5 * scale, (on ? 3.0f : 1.8f) * scale); if (on) { g.setColour (cream); g.drawRoundedRectangle (r.reduced (4 * scale), 3 * scale, 1.2f * scale); }
    if (hasKeyboardFocus (true)) { g.setColour (on ? sun : red); g.drawRoundedRectangle (r.reduced (3 * scale), 3 * scale, 1.5f * scale); }
    g.setColour (on ? cream : ink); g.setFont (poster (21 * scale)); g.drawText (amps[index].name, r.withTrimmedTop (7 * scale).withHeight (26 * scale), juce::Justification::centred, false);
    g.setFont (sans (13.5f * scale)); g.drawText (amps[index].note, r.withTrimmedTop (30 * scale).withHeight (18 * scale), juce::Justification::centred, false);
}

//==============================================================================
FullertonEditor::FullertonEditor (FullertonProcessor& p)
    : AudioProcessorEditor (p), label (p), proc (p), crates (p.apvts, lnf.scale),
      jack (p.apvts, "jack", { "Input jack 1: full signal. On Radio Shop '46 this is the microphone input", "Input jack 2: half the signal, for hot pickups. On Radio Shop '46 this is the instrument input" }, lnf.scale),
      heart (p.apvts, "heart", { "The amp's own tubes, on their own high voltage", "A J201 transistor in every tube socket, biased as a Fetzer Valve on 9 volts: the amp as a pedal" }, lnf.scale),
      kicks (p.apvts, "kick", { "No kick", "Louder, after the amp: a clean lift for solos", "Harder, into the amp: pushes it into distortion" }, lnf.scale)
{
    setLookAndFeel (&lnf); addAndMakeVisible (label); addAndMakeVisible (crates); for (auto* s : { &jack, &heart, &kicks }) addAndMakeVisible (s);
    presets = std::make_unique<ufx::PresetBar> (proc, "Classic Fullerton", FullertonProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    auto& v = proc.apvts;
    struct Row { Dial* d; const char* id; const char* name; const char* tip; float x, r; double start; };
    for (const auto& q : std::initializer_list<Row> {
             { &input, "input", "Input", "How hot the guitar comes in. 0 dB suits a guitar plugged straight into an interface", 76, 50, 0.0 },
             { &volume, "volume", "Volume", "The amp's own Volume. Past halfway it starts to break up", 215, 76, 5.0 },
             { &treble, "treble", "Treble", "Treble", 366, 62, 5.0 }, { &middle, "middle", "Middle", "Middle", 496, 62, 5.0 }, { &bass, "bass", "Bass", "Bass", 626, 62, 5.0 },
             { &kick, "kickdb", "Kick", "How much Boost or Push", 760, 62, 10.0 }, { &output, "output", "Output", "Output level", 918, 50, 0.0 } })
    {
        auto& d = *q.d; d.x = q.x; d.r = q.r; d.s.setTitle (q.name); d.s.setTooltip (q.tip); d.s.setDoubleClickReturnValue (true, q.start); d.name.setText (q.name, juce::dontSendNotification); d.name.setJustificationType (juce::Justification::centred); d.name.setInterceptsMouseClicks (false, false);
        d.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        if (q.d == &input || q.d == &output || q.d == &kick) d.s.getProperties().set ("marks", 12);
        addAndMakeVisible (d.s); addAndMakeVisible (d.name); d.link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (v, q.id, d.s);
    }
    bright.setClickingTogglesState (true); addAndMakeVisible (bright); brightA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (v, "bright", bright);
    emblem = juce::Drawable::parseSVGPath (emblemPath);
    timerCallback(); startTimerHz (15);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) v.state.getProperty ("width", baseW));
    setResizable (true, true); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

FullertonEditor::~FullertonEditor() { setLookAndFeel (nullptr); }

void FullertonEditor::timerCallback()
{
    const int m = juce::roundToInt (proc.apvts.getRawParameterValue ("model")->load()), k = juce::roundToInt (proc.apvts.getRawParameterValue ("kick")->load());
    if (kick.s.isEnabled() != (k > 0)) kick.s.setEnabled (k > 0);
    if (m == shownModel) return;
    shownModel = m; using namespace fullerton; const bool oneKnob = m == Wood46 || m == Small57 || m == Wide55, noKnob = m == Champ55, few = oneKnob || noKnob, mid = m == Four58 || m == Twin65;
    treble.name.setText (few ? "Tone" : "Treble", juce::dontSendNotification); treble.s.setTitle (few ? "Tone" : "Treble");
    treble.s.setEnabled (! noKnob); treble.s.setTooltip (noKnob ? "This amp has only a Volume knob" : m == Wood46 ? "One Tone knob, across the power tubes: turn it down to take highs away" : m == Small57 ? "One Tone knob. Up: highs hop over the Volume control. Down: they bleed away" : m == Wide55 ? "One Tone knob. It leans on the Volume, as on the real amp: move one and the other shifts" : "Treble");
    middle.s.setEnabled (mid); middle.s.setTooltip (mid ? "Middle" : "This amp has no Middle knob. Roadhouse '58 and Ballroom '65 do");
    bass.s.setEnabled (! few); bass.s.setTooltip (few ? "This amp has no Bass knob" : "Bass");
    bright.setEnabled (! few); bright.setTooltip (few ? "This amp has no Bright switch" : "Lets highs hop over the Volume control. You hear it most with Volume low");
}

void FullertonEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; crate = {}; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    label.setBounds (0, 0, getWidth(), px (Label::H)); presets->setBounds (px (560), px (14), px (426), px (30)); crates.setBounds (px (12), px (306), px (976), px (118));
    for (auto* d : { &input, &volume, &treble, &middle, &bass, &kick, &output })
    {
        d->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (84), px (20)); const float top = 534 - d->r;
        d->s.setBounds (px (d->x - d->r), px (top), px (d->r * 2), px (d->r * 2 + 20)); d->name.setBounds (px (d->x - 60), px (top - 21), px (120), px (22));
    }
    const int y = px (674), h = px (32);
    jack.setBounds (px (32), y, px (88), h); bright.setBounds (px (165), y, px (100), h); heart.setBounds (px (406), y, px (180), h); kicks.setBounds (px (655), y, px (210), h);
}

void FullertonEditor::paint (juce::Graphics& g)
{
    if (crate.isNull())                                                     // the crate's slats, drawn once for each window size
    {
        crate = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true); juce::Graphics q (crate); q.addTransform (juce::AffineTransform::scale (scale)); juce::Random dice (1957);
        q.fillAll (juce::Colour (0xff3b2614)); const float ys[] = { 296, 429, 639, 734 };
        for (int i = 0; i < 3; ++i)
        {
            const juce::Rectangle<float> slat (0, ys[i] + 2, (float) baseW, ys[i + 1] - ys[i] - 4); q.setColour (wood.interpolatedWith (juce::Colour (0xffc08d50), i % 2 ? 0.45f : 0.0f)); q.fillRect (slat);
            juce::Graphics::ScopedSaveState save (q); q.reduceClipRegion (slat.toNearestInt());
            for (int k = 0; k < 26; ++k)
            {
                const float y = slat.getY() + dice.nextFloat() * slat.getHeight(), x = dice.nextFloat() * 1100.0f - 100.0f, len = 120.0f + dice.nextFloat() * 420.0f, bend = dice.nextFloat() * 8.0f - 4.0f;
                juce::Path p; p.startNewSubPath (x, y); p.quadraticTo (x + len * 0.5f, y + bend, x + len, y); q.setColour (juce::Colour (0xff8a5a2c).withAlpha (0.18f + dice.nextFloat() * 0.25f)); q.strokePath (p, juce::PathStrokeType (0.8f + dice.nextFloat() * 1.3f));
            }
            if (i) for (float x : { 12.0f, 988.0f }) { q.setColour (ink); q.fillEllipse (x - 4.5f, slat.getCentreY() - 4.5f, 9, 9); q.setColour (cream.darker (0.3f)); q.fillEllipse (x - 3, slat.getCentreY() - 3.5f, 5, 5); }
        }
    }
    g.drawImageAt (crate, 0, 0); g.addTransform (juce::AffineTransform::scale (scale)); g.setColour (ink);
    g.fillRect (0.0f, (float) Label::H - 1.0f, (float) baseW, 3.0f); g.setFont (sansBold (15)); g.drawText ("Jack", juce::Rectangle<float> (32, 653, 88, 20), juce::Justification::centred, false); g.drawText ("Heart", juce::Rectangle<float> (406, 653, 180, 20), juce::Justification::centred, false);
    g.drawText ("Kick", juce::Rectangle<float> (655, 653, 210, 20), juce::Justification::centred, false);
    g.fillPath (emblem, emblem.getTransformToScaleToFit ({ 882, 664, 28, 48 }, true)); g.setFont (poster (13)); g.drawText ("Umberfield", juce::Rectangle<float> (914, 673, 74, 16), juce::Justification::centredLeft, false); g.setFont (sans (12.5f)); g.drawText ("Audio", juce::Rectangle<float> (914, 688, 60, 14), juce::Justification::centredLeft, false);
}
