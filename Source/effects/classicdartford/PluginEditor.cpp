#include "PluginEditor.h"
#include "Emblem.h"
using namespace classicdartfordlook;

namespace
{
const juce::Colour hillFar { 0xff8fb0a0 }, hillNear { 0xff7d9b52 }, field { 0xffb7ad55 }, brick { 0xffb4532f }, brickDark { 0xff74301f }, engine { 0xff2d5a3d };
void outline (juce::Graphics& g, const juce::Path& p, juce::Colour fill, float line = 1.8f) { g.setColour (fill); g.fillPath (p); g.setColour (ink); g.strokePath (p, juce::PathStrokeType (line, juce::PathStrokeType::curved)); }
juce::Path land (std::initializer_list<juce::Point<float>> pts, float floor)
{
    juce::Path p; const auto* q = pts.begin(); p.startNewSubPath (q->x, floor); p.lineTo (*q);
    for (++q; q != pts.end(); ++q) { const auto was = *(q - 1); const float mid = (was.x + q->x) * 0.5f; p.cubicTo (mid, was.y, mid, q->y, q->x, q->y); }
    p.lineTo ((pts.end() - 1)->x, floor); p.closeSubPath(); return p;
}
void oast (juce::Graphics& g, float x, float base, float w, float h)         // a round hop kiln with its white cowl
{
    juce::Path body; body.addRectangle (x - w / 2, base - h, w, h); outline (g, body, brick); hatch (g, body, brickDark, 4.0f, 0.3f, 1.0f, 0.7f);
    juce::Path roof; const float top = base - h * 2.05f; roof.startNewSubPath (x - w * 0.56f, base - h); roof.lineTo (x - w * 0.09f, top); roof.lineTo (x + w * 0.09f, top); roof.lineTo (x + w * 0.56f, base - h); roof.closeSubPath(); outline (g, roof, juce::Colour (0xffc9764a)); hatch (g, roof, brickDark, 4.0f, 0.35f, 1.0f, 0.6f);
    juce::Path cowl; cowl.startNewSubPath (x - w * 0.12f, top); cowl.lineTo (x - w * 0.05f, top - w * 0.36f); cowl.quadraticTo (x + w * 0.05f, top - w * 0.42f, x + w * 0.09f, top - w * 0.30f); cowl.lineTo (x + w * 0.12f, top); cowl.closeSubPath(); outline (g, cowl, juce::Colours::white, 1.6f);
    g.setColour (ink); g.drawLine (x + w * 0.05f, top - w * 0.36f, x + w * 0.34f, top - w * 0.42f, 1.6f);
    g.fillRect (x - w * 0.09f, base - h * 0.62f, w * 0.18f, h * 0.24f);
}
constexpr float railY = 372.0f, funnelX = 74.0f, funnelY = 318.0f;           // where the track runs and the steam comes out
}

//==============================================================================
Poster::Poster (DartfordProcessor& p) : proc (p) { setTooltip ("The harder you push the amp, the more steam the train makes. A full plume means a tube has run out of room and is clipping"); startTimerHz (30); }

void Poster::timerCallback()
{
    const float s = proc.heat.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, s * 0.8f), was = heat;
    heat += (goal - heat) * (goal > heat ? 0.6f : 0.10f); if (heat < 0.003f) heat = 0.0f;
    if (heat > 0.0f) { drift += 0.03f + 0.09f * heat; if (drift > 6000.0f) drift = 0.0f; }
    if (heat > 0.0f || was > 0.0f) { const float u = (float) getWidth() / W; repaint (juce::Rectangle<float> (0, 90 * u, (float) getWidth(), 250 * u).toNearestInt()); }
}

void Poster::drawBack (juce::Graphics& g) const
{
    static const juce::uint32 bands[] { 0xff5f9aa6, 0xff7fb0b2, 0xffa3c5bb, 0xffc8d6bd, 0xffe6dfb8, 0xfff3dca2 };
    g.fillAll (cream); const float ys[] { 0, 74, 134, 184, 226, 262, 420 }; for (int i = 0; i < 6; ++i) { g.setColour (juce::Colour (bands[i])); g.fillRect (0.0f, ys[i], (float) W, ys[i + 1] - ys[i] + 1); }
    for (auto q : { juce::Point<float> (250, 66), { 70, 118 } })                // flat clouds
    { juce::Path c; c.addRoundedRectangle (q.x - 70, q.y, 140, 14, 7); c.addRoundedRectangle (q.x - 42, q.y - 12, 92, 18, 9); c.addRoundedRectangle (q.x - 12, q.y - 23, 44, 20, 10); c.setUsingNonZeroWinding (true); g.setColour (cream); g.fillPath (c); }
    outline (g, land ({ { -5, 290 }, { 90, 262 }, { 190, 284 }, { 290, 256 }, { 365, 276 } }, 420), hillFar, 0.01f);
    g.setColour (juce::Colour (0xffd9e6da)); g.fillRect (0.0f, 298.0f, (float) W, 12.0f);         // the river
    g.setColour (juce::Colour (0xff8d3f22)); for (float x : { 64.0f, 226.0f }) { juce::Path s; s.startNewSubPath (x, 302); s.lineTo (x, 274); s.quadraticTo (x + 20, 286, x + 17, 302); s.closeSubPath(); g.fillPath (s); juce::Path hull; hull.startNewSubPath (x - 9, 303); hull.lineTo (x + 21, 303); hull.lineTo (x + 17, 308); hull.lineTo (x - 6, 308); hull.closeSubPath(); g.setColour (ink); g.fillPath (hull); g.setColour (juce::Colour (0xff8d3f22)); }
    outline (g, land ({ { -5, 326 }, { 80, 312 }, { 200, 328 }, { 300, 308 }, { 365, 318 } }, 440), hillNear, 0.01f);
}

void Poster::drawSteam (juce::Graphics& g) const
{
    const int puffs = 13, gone = (int) drift; const float part = drift - (float) gone; const float reach = 60.0f + 240.0f * heat;
    for (int pass = 0; pass < 2; ++pass)                                       // all the outlines first, so the puffs join into one plume
        for (int i = puffs; --i >= 0;)
        {
            const float t = ((float) i + part) / (float) puffs, own = (float) ((gone - i + 6283) % 6283), grow = (6.0f + 13.0f * std::sqrt (t) * (1.0f + 1.5f * heat)) * (0.45f + 0.55f * juce::jmin (1.0f, heat * 3.0f)), fade = juce::jmin (1.0f, 0.45f + (1.0f - t) * 2.5f) * juce::jmin (1.0f, (1.0f - t) * 12.0f);
            const float r = grow * fade * (1.0f + 0.24f * std::sin (own * 1.7f)), x = funnelX + reach * t, y = funnelY - 10.0f - (22.0f + 88.0f * heat) * std::sqrt (t) + 5.0f * std::sin (own * 2.4f) * t;
            if (heat < 0.02f && i > 3) continue;
            if (pass == 0) { g.setColour (ink); g.fillEllipse (x - r - 1.6f, y - r - 1.6f, r * 2 + 3.2f, r * 2 + 3.2f); }
            else { g.setColour (juce::Colour (0xffc9d2cc)); g.fillEllipse (x - r, y - r, r * 2, r * 2); g.setColour (juce::Colours::white); g.fillEllipse (x - r, y - r, r * 1.8f, r * 1.65f); }
        }
}

void Poster::drawFront (juce::Graphics& g) const
{
    // the viaduct
    juce::Path wall; wall.addRectangle (-4.0f, railY, W + 8.0f, 56.0f); for (int i = 0; i < 7; ++i) { const float x = -12.0f + (float) i * 58.0f; juce::Path a; a.startNewSubPath (x, railY + 60); a.lineTo (x, railY + 36); a.quadraticTo (x, railY + 14, x + 21, railY + 14); a.quadraticTo (x + 42, railY + 14, x + 42, railY + 36); a.lineTo (x + 42, railY + 60); a.closeSubPath(); wall.addPath (a); }
    wall.setUsingNonZeroWinding (false); outline (g, wall, brick, 1.6f); hatch (g, wall, brickDark, 4.0f, 0.0f, 1.0f, 0.4f); g.setColour (cream.darker (0.15f)); g.fillRect (0.0f, railY - 3, (float) W, 6.0f); g.setColour (ink); g.fillRect (0.0f, railY - 5, (float) W, 2.4f); g.fillRect (0.0f, railY + 3, (float) W, 1.6f);

    // two carriages, then tender and engine, running left
    for (int i = 0; i < 2; ++i)
    {
        const float x = 208.0f + (float) i * 92.0f; juce::Path roof; roof.addRoundedRectangle (x - 2, railY - 46, 90, 11, 5); outline (g, roof, cream.darker (0.2f), 1.6f); juce::Path car; car.addRectangle (x, railY - 38, 86, 26); outline (g, car, maroon, 1.6f);
        for (int k = 0; k < 5; ++k) { g.setColour (shine); g.fillRect (x + 6 + (float) k * 16, railY - 33, 10.0f, 9.0f); } g.setColour (brass); g.fillRect (x + 2, railY - 20, 82.0f, 1.8f);
        for (float w : { 13.0f, 27.0f, 60.0f, 74.0f }) { g.setColour (ink); g.fillEllipse (x + w - 5.5f, railY - 15, 11, 11); g.setColour (cream.darker (0.3f)); g.fillEllipse (x + w - 2, railY - 11.5f, 4, 4); }
    }
    juce::Path tender; tender.addRectangle (164, railY - 37, 40, 24); juce::Path coal; coal.startNewSubPath (167, railY - 37); coal.lineTo (174, railY - 44); coal.lineTo (190, railY - 42); coal.lineTo (201, railY - 37); coal.closeSubPath(); g.setColour (ink); g.fillPath (coal); outline (g, tender, engine);
    juce::Path boiler; boiler.addRoundedRectangle (58, railY - 40, 80, 23, 4); outline (g, boiler, engine); hatch (g, boiler, ink, 4.0f, 0.0f, 1.0f, 0.35f); juce::Path smoke; smoke.addRoundedRectangle (56, railY - 41, 24, 25, 3); outline (g, smoke, ink);
    for (float x : { 94.0f, 112.0f }) { g.setColour (brass); g.fillRect (x, railY - 40, 2.4f, 22.0f); }
    juce::Path funnel; funnel.startNewSubPath (funnelX - 6, railY - 40); funnel.lineTo (funnelX - 5, funnelY + 4); funnel.lineTo (funnelX - 8, funnelY); funnel.lineTo (funnelX + 8, funnelY); funnel.lineTo (funnelX + 5, funnelY + 4); funnel.lineTo (funnelX + 6, railY - 40); funnel.closeSubPath(); outline (g, funnel, ink);
    juce::Path dome; dome.startNewSubPath (98, railY - 40); dome.quadraticTo (98, railY - 53, 105, railY - 53); dome.quadraticTo (112, railY - 53, 112, railY - 40); dome.closeSubPath(); outline (g, dome, brass, 1.6f);
    juce::Path cab; cab.startNewSubPath (134, railY - 14); cab.lineTo (134, railY - 50); cab.lineTo (166, railY - 50); cab.lineTo (166, railY - 14); cab.closeSubPath(); outline (g, cab, engine); g.setColour (shine); g.fillRect (141.0f, railY - 44, 15.0f, 13.0f); g.setColour (ink); g.drawRect (141.0f, railY - 44, 15.0f, 13.0f, 1.4f); g.fillRoundedRectangle (130, railY - 54, 40, 5, 2);
    juce::Path frame; frame.addRectangle (50, railY - 18, 118, 6); outline (g, frame, red, 1.4f); juce::Path buffer; buffer.addRectangle (45, railY - 20, 6, 11); outline (g, buffer, red, 1.4f);
    for (float x : { 92.0f, 118.0f, 144.0f }) { g.setColour (ink); g.fillEllipse (x - 12, railY - 27, 24, 24); g.setColour (red); g.drawEllipse (x - 9, railY - 24, 18, 18, 2.0f); for (int k = 0; k < 4; ++k) g.drawLine ({ juce::Point<float> (x, railY - 15).getPointOnCircumference (9, (float) k * 0.785f), juce::Point<float> (x, railY - 15).getPointOnCircumference (9, (float) k * 0.785f + 3.1416f) }, 1.2f); }
    for (float x : { 60.0f, 74.0f, 173.0f, 195.0f }) { g.setColour (ink); g.fillEllipse (x - 6, railY - 15, 12, 12); g.setColour (red); g.fillEllipse (x - 2.4f, railY - 11.4f, 4.8f, 4.8f); }
    g.setColour (cream); g.drawLine (90, railY - 13, 146, railY - 13, 2.6f);

    // fields, hop rows and the kilns
    outline (g, land ({ { -5, 426 }, { 110, 410 }, { 230, 424 }, { 365, 404 } }, 560), field, 1.8f);
    juce::Path barn; barn.addRectangle (330, 428, 60, 44); outline (g, barn, brick); hatch (g, barn, brickDark, 4.0f, 0.0f, 1.0f, 0.5f); juce::Path tiles; tiles.startNewSubPath (322, 429); tiles.lineTo (336, 400); tiles.lineTo (390, 400); tiles.lineTo (390, 429); tiles.closeSubPath(); outline (g, tiles, juce::Colour (0xffc9764a)); hatch (g, tiles, brickDark, 4.0f, 0.1f, 1.0f, 0.6f); g.setColour (cream); g.fillRect (342.0f, 442.0f, 11.0f, 13.0f); g.setColour (ink); g.drawRect (342.0f, 442.0f, 11.0f, 13.0f, 1.4f);
    oast (g, 312, 470, 44, 40); oast (g, 262, 478, 50, 44);
    outline (g, land ({ { -5, 470 }, { 120, 462 }, { 250, 484 }, { 365, 474 } }, 560), green, 1.8f);
    const juce::Point<float> eye (132, 452);                                    // hop bines climbing their poles, in rows that meet on the hill
    g.setColour (juce::Colour (0xff3a5f33)); for (int i = -9; i <= 9; ++i) { juce::Path f; const float x = eye.x + (float) i * 74.0f; f.addTriangle (eye.x + (float) i * 15.0f, 480, x - 12, 545, x + 12, 545); g.fillPath (f); }
    for (int row = 0; row < 5; ++row)
    {
        const float d = std::pow (1.5f, (float) row), y = 464.0f + 15.0f * d, tall = 15.0f * d, gap = 15.0f * d, w = 2.7f * d;
        for (int i = -16; i <= 16; ++i)
        {
            const float x = eye.x + ((float) i + 0.5f) * gap; if (x < -gap || x > W + gap || (row < 3 && x > 206.0f)) continue;
            g.setColour (ink); g.fillRect (x - 0.3f * d, y - tall * 1.16f, 0.6f * d, tall * 1.16f);
            juce::Path bine; for (int k = 0; k < 7; ++k) { const float q = w * (1.0f - 0.085f * (float) k), side = (k % 2 ? 0.28f : -0.28f) * w; bine.addEllipse (x + side - q, y - tall * (0.06f + 0.145f * (float) k) - q * 0.95f, q * 2, q * 1.7f); }
            bine.setUsingNonZeroWinding (true); g.setColour (ink); g.strokePath (bine, juce::PathStrokeType (juce::jmax (1.2f, 0.62f * d))); g.setColour (juce::Colour (row % 2 ? 0xff3f7040 : 0xff568a45)); g.fillPath (bine); hatch (g, bine, ink, juce::jmax (2.0f, 1.2f * d), 0.4f, 1.0f, 0.45f);
            if (row > 1) for (int k = 0; k < 6; ++k) { const float cx = x + w * (k % 2 ? 0.5f : -0.55f), cy = y - tall * (0.10f + 0.14f * (float) k), q = 0.72f * d; juce::Path cone; cone.startNewSubPath (cx - q, cy); cone.quadraticTo (cx, cy - q, cx + q, cy); cone.quadraticTo (cx + q * 0.8f, cy + q * 1.5f, cx, cy + q * 2.2f); cone.quadraticTo (cx - q * 0.8f, cy + q * 1.5f, cx - q, cy); outline (g, cone, juce::Colour (0xffd3dc7c), 1.0f); }
        }
    }

    // the lettering at the foot of the poster
    g.setColour (cream); g.fillRect (0.0f, 540.0f, (float) W, 100.0f); g.setColour (ink); g.fillRect (0.0f, 540.0f, (float) W, 2.5f);
    auto line = [&g] (const juce::String& t, juce::Colour c, float y, float wide, float tall) { juce::GlyphArrangement a; a.addLineOfText (classicdartfordlook::poster (60), t, 0, 0); juce::Path p; a.createPath (p); g.setColour (c); g.fillPath (p, p.getTransformToScaleToFit ({ (W - wide) / 2, y, wide, tall }, false)); };
    line ("DARTFORD", red, 574, 312, 38); g.setColour (ink); g.setFont (classicdartfordlook::poster (19).withExtraKerningFactor (0.42f)); g.drawText ("CLASSIC", juce::Rectangle<float> (4, 549, W, 20), juce::Justification::centred, false);
    g.setFont (classicdartfordlook::sansBold (12.5f).withExtraKerningFactor (0.16f)); g.drawText ("IN THE GARDEN OF ENGLAND", juce::Rectangle<float> (1, 616, W, 15), juce::Justification::centred, false);
}

void Poster::paint (juce::Graphics& g)
{
    const float dpi = juce::jlimit (1.0f, 3.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor()); const int iw = juce::roundToInt ((float) getWidth() * dpi), ih = juce::roundToInt ((float) getHeight() * dpi);
    if (back.getWidth() != iw)
    {
        back = juce::Image (juce::Image::RGB, iw, ih, true); front = juce::Image (juce::Image::ARGB, iw, ih, true); const auto t = juce::AffineTransform::scale ((float) iw / W, (float) ih / H);
        { juce::Graphics q (back); q.addTransform (t); drawBack (q); } { juce::Graphics q (front); q.addTransform (t); drawFront (q); }
    }
    const auto all = getLocalBounds().toFloat(); g.drawImage (back, all);
    { juce::Graphics::ScopedSaveState save (g); g.addTransform (juce::AffineTransform::scale (all.getWidth() / W, all.getHeight() / H)); drawSteam (g); }
    g.drawImage (front, all);
}

//==============================================================================
ClassicdartfordSegments::ClassicdartfordSegments (juce::AudioProcessorValueTreeState& v, const juce::String& id, const juce::StringArray& tipText)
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
void ClassicdartfordSegments::resized() { const int n = buttons.size(); for (int i = 0; i < n; ++i) { const int a = getWidth() * i / n, b = getWidth() * (i + 1) / n; buttons[i]->setBounds (a, 0, b - a + (i < n - 1 ? 1 : 0), getHeight()); } }

//==============================================================================
DartfordEditor::DartfordEditor (DartfordProcessor& p)
    : AudioProcessorEditor (p), poster (p), proc (p),
      jack (p.apvts, "jack", { "Input jack 1: full signal", "Input jack 2: half the signal, for hot pickups" }),
      plug (p.apvts, "plug", { "Plug into the Top Boost channel: chime, bite, and its own Treble and Bass", "Plug into the Normal channel: one tube, plain and round", "One guitar into both channels at once, as with a jumper cable" }),
      kicks (p.apvts, "kick", { "No kick", "Louder, after the amp: a clean lift for solos", "Harder, into the amp: pushes it into distortion" })
{
    setLookAndFeel (&lnf); addAndMakeVisible (poster); for (auto* s : { &jack, &plug, &kicks }) addAndMakeVisible (s);
    presets = std::make_unique<ufx::PresetBar> (proc, "Classic Dartford", DartfordProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    struct Row { Dial* d; const char* id; const char* name; const char* tip; float x, y, r; double start; };
    for (const auto& q : std::initializer_list<Row> {
             { &normal, "normal", "Volume", "Volume of the Normal channel", 458, 186, 62, 5.0 },
             { &boost, "boost", "Volume", "Volume of the Top Boost channel. Past halfway it starts to break up", 626, 186, 62, 5.0 },
             { &treble, "treble", "Treble", "Treble of the Top Boost channel", 768, 186, 62, 5.0 },
             { &bass, "bass", "Bass", "Bass of the Top Boost channel. On this circuit Treble and Bass lean on each other, and turning both up scoops the middle", 910, 186, 62, 5.0 },
             { &input, "input", "Input", "How hot the guitar comes in. 0 dB suits a guitar plugged straight into an interface", 458, 402, 50, 0.0 },
             { &cut, "cut", "Cut", "Turn it up to take highs away, for both channels. It works after everything else, as on the real amp", 626, 402, 62, 3.0 },
             { &kick, "kickdb", "Kick", "How much Boost or Push", 768, 402, 56, 10.0 }, { &output, "output", "Output", "Output level", 910, 402, 50, 0.0 } })
    {
        auto& d = *q.d; d.x = q.x; d.y = q.y; d.r = q.r; d.s.setTitle (q.d == &normal ? "Normal Volume" : q.d == &boost ? "Top Boost Volume" : q.name); d.s.setTooltip (q.tip); d.s.setDoubleClickReturnValue (true, q.start);
        d.name.setText (q.name, juce::dontSendNotification); d.name.setJustificationType (juce::Justification::centred); d.name.setInterceptsMouseClicks (false, false);
        d.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        if (q.d == &input || q.d == &output || q.d == &kick) d.s.getProperties().set ("marks", 12);
        addAndMakeVisible (d.s); addAndMakeVisible (d.name); d.link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, q.id, d.s);
    }
    emblem = juce::Drawable::parseSVGPath (emblemPath);
    timerCallback(); startTimerHz (15);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));
    setResizable (true, true); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

DartfordEditor::~DartfordEditor() { setLookAndFeel (nullptr); }

void DartfordEditor::timerCallback()                                          // knobs of a channel nobody is plugged into go dim
{
    const int p = juce::roundToInt (proc.apvts.getRawParameterValue ("plug")->load()); const bool k = proc.apvts.getRawParameterValue ("kick")->load() > 0.5f;
    auto on = [] (Dial& d, bool v) { if (d.s.isEnabled() != v) { d.s.setEnabled (v); d.name.setAlpha (v ? 1.0f : 0.5f); } };
    on (normal, p != dartford::PlugTopBoost); for (auto* d : { &boost, &treble, &bass }) on (*d, p != dartford::PlugNormal); on (kick, k);
}

void DartfordEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; plate = {}; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    poster.setBounds (px (14), px (14), px (344), px (612)); presets->setBounds (px (560), px (28), px (412), px (30));
    for (auto* d : { &normal, &boost, &treble, &bass, &input, &cut, &kick, &output })
    {
        d->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (84), px (20)); const float top = d->y - d->r;
        d->s.setBounds (px (d->x - d->r), px (top), px (d->r * 2), px (d->r * 2 + 20)); d->name.setBounds (px (d->x - 60), px (top - 21), px (120), px (22));
    }
    const int y = px (562), h = px (32); jack.setBounds (px (396), y, px (68), h); plug.setBounds (px (478), y, px (210), h); kicks.setBounds (px (702), y, px (164), h);
}

void DartfordEditor::paint (juce::Graphics& g)
{
    if (plate.isNull())                                                       // the locomotive plate, drawn once for each window size
    {
        plate = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true); juce::Graphics q (plate); q.addTransform (juce::AffineTransform::scale (scale)); q.fillAll (juce::Colour (0xff24201f));
        q.setColour (cream); q.fillRect (8, 8, 356, 624);                     // the poster's paper border
        const juce::Rectangle<float> all (374, 8, 618, 624); q.setColour (brass); q.fillRoundedRectangle (all, 16); q.setColour (shine); q.drawRoundedRectangle (all.reduced (1.5f), 15, 1.5f); q.setColour (ink); q.fillRoundedRectangle (all.reduced (6), 11); q.setColour (maroon); q.fillRoundedRectangle (all.reduced (8), 10);
        for (float x : { 390.0f, 976.0f }) for (float y : { 24.0f, 616.0f }) { q.setColour (ink); q.fillEllipse (x - 6, y - 6, 12, 12); q.setColour (brass); q.fillEllipse (x - 5, y - 5, 10, 10); q.setColour (shine); q.fillEllipse (x - 3.4f, y - 3.8f, 4, 4); }
        auto box = [&q] (juce::Rectangle<float> r, const juce::String& name) { q.setColour (brass); q.drawRoundedRectangle (r, 7, 2); if (name.isEmpty()) return; const juce::Rectangle<float> t (r.getX() + 14, r.getY() - 12, name.length() > 7 ? 112.0f : 84.0f, 24); q.setColour (ink); q.fillRoundedRectangle (t.expanded (1.5f), 5); q.setColour (brass); q.fillRoundedRectangle (t, 4); q.setColour (ink); q.setFont (classicdartfordlook::poster (15.5f).withExtraKerningFactor (0.08f)); q.drawText (name, t, juce::Justification::centred, false); };
        box ({ 390, 84, 136, 196 }, "NORMAL"); box ({ 542, 84, 434, 196 }, "TOP BOOST"); q.setColour (brass); q.fillRect (396.0f, 518.0f, 574.0f, 2.0f);
        q.setColour (shine); q.setFont (classicdartfordlook::poster (17).withExtraKerningFactor (0.08f)); q.drawText ("BRITISH PREAMP", juce::Rectangle<float> (404, 32, 150, 22), juce::Justification::centredLeft, false);
        q.setColour (cream); q.setFont (sansBold (15)); q.drawText ("Jack", juce::Rectangle<float> (396, 540, 68, 20), juce::Justification::centred, false); q.drawText ("Plug", juce::Rectangle<float> (478, 540, 210, 20), juce::Justification::centred, false); q.drawText ("Kick", juce::Rectangle<float> (702, 540, 164, 20), juce::Justification::centred, false);
        q.fillPath (emblem, emblem.getTransformToScaleToFit ({ 878, 552, 28, 48 }, true)); q.setFont (classicdartfordlook::poster (13)); q.drawText ("Umberfield", juce::Rectangle<float> (910, 561, 70, 16), juce::Justification::centredLeft, false); q.setFont (sans (12.5f)); q.drawText ("Audio", juce::Rectangle<float> (910, 576, 60, 14), juce::Justification::centredLeft, false);
    }
    g.drawImageAt (plate, 0, 0);
}
