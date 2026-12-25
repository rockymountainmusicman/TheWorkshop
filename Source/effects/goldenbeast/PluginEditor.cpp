#include "PluginEditor.h"
#include "Emblem.h"
using namespace goldenbeastlook;

namespace
{
struct Billing { const char* name; const char* note; const char* tip; };
const Billing billing[] { { "HANWELL '64", "THE ORIGINAL", "Hanwell '64: the first British stage amp, a big American tweed built with local parts. Woody and wide" },
    { "BLETCHLEY '68", "LOUD & RINGING", "Bletchley '68: two channels voiced far apart, more treble, more bark. Plug into both for the famous joined sound" },
    { "MILTON KEYNES '82", "WITH MASTER VOLUME", "Milton Keynes '82: the two input tubes run in a row, with Gain between them and a Master after. Tight and driven" } };
void line (juce::Graphics& g, const juce::Font& f, const juce::String& t, juce::Colour c, juce::Rectangle<float> box)     // wood type, stretched to the full measure
{
    juce::GlyphArrangement a; a.addLineOfText (f, t, 0, 0); juce::Path p; a.createPath (p); g.setColour (c); g.fillPath (p, p.getTransformToScaleToFit (box, false));
}
void rule (juce::Graphics& g, float x0, float x1, float y) { g.setColour (ink); g.fillRect (x0, y, x1 - x0, 4.0f); g.fillRect (x0, y + 6.5f, x1 - x0, 1.4f); }
}

//==============================================================================
Drum::Drum (GoldenBeastProcessor& p) : proc (p), model (juce::roundToInt (p.apvts.getRawParameterValue ("model")->load())) { setTooltip ("The harder you push the amp, the further the red rays burst. Full length means a tube has run out of room and is clipping"); startTimerHz (30); }

void Drum::timerCallback()
{
    const float s = proc.heat.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, s * 0.8f), was = heat; heat += (goal - heat) * (goal > heat ? 0.6f : 0.12f); if (heat < 0.003f) heat = 0.0f;
    const int m = juce::roundToInt (proc.apvts.getRawParameterValue ("model")->load()); if (std::abs (heat - was) > 0.002f || m != model) { model = m; repaint(); }
}

void Drum::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H)); const juce::Point<float> c (130, 92); const float r = 62; using juce::MathConstants;
    for (int i = 0; i < 32; ++i)                                               // printed rays, and the red ones over them
    {
        const float a = MathConstants<float>::twoPi * (float) i / 32.0f, full = i % 2 ? 100.0f : 128.0f; auto ray = [&] (float len, juce::Colour k) { juce::Path p; p.addTriangle (c.getPointOnCircumference (r, a - 0.06f), c.getPointOnCircumference (r, a + 0.06f), c.getPointOnCircumference (len, a)); g.setColour (k); g.fillPath (p); };
        ray (full, ink.withAlpha (0.16f)); if (heat > 0.0f) ray (r + (full - r) * heat, red);
    }
    for (int i = -1; i < 2; i += 2)                                            // crossed sticks
    {
        juce::Path s; s.startNewSubPath (-4.5f, 90); s.lineTo (-2.6f, -78); s.lineTo (2.6f, -78); s.lineTo (4.5f, 90); s.closeSubPath(); s.addEllipse (-6, -96, 12, 21); s.applyTransform (juce::AffineTransform::rotation ((float) i * 0.86f).translated (c));
        g.setColour (ink); g.strokePath (s, juce::PathStrokeType (4.5f)); g.setColour (juce::Colour (0xffd9a55a)); g.fillPath (s);
    }
    for (int i = 0; i < 10; ++i) { juce::Path l; l.addRoundedRectangle (-6, -r - 7, 12, 17, 3); l.applyTransform (juce::AffineTransform::rotation (MathConstants<float>::twoPi * ((float) i + 0.5f) / 10.0f).translated (c)); g.setColour (chrome); g.fillPath (l); g.setColour (ink); g.strokePath (l, juce::PathStrokeType (1.8f)); }
    auto disc = [&g, c] (float q, juce::Colour k) { g.setColour (k); g.fillEllipse (c.x - q, c.y - q, q * 2, q * 2); };
    disc (r, ink); disc (r - 2.5f, red); disc (r - 10, ink); disc (r - 12, skin); juce::Path head; head.addEllipse (c.x - r + 13, c.y - r + 13, (r - 13) * 2, (r - 13) * 2); hatch (g, head, ink, 4.0f, 0.72f, 1.0f, 0.5f);
    static const char* years[] { "'64", "'68", "'82" }; line (g, slab (60), years[juce::jlimit (0, 2, model)], ink, { c.x - 33, c.y - 17, 64, 37 }); g.setFont (tall (15).withExtraKerningFactor (0.1f)); g.drawText ("ALL VALVE", juce::Rectangle<float> (c.x - 40, c.y - 38, 80, 16), juce::Justification::centred, false); g.drawText ("ALL NIGHT", juce::Rectangle<float> (c.x - 40, c.y + 23, 80, 16), juce::Justification::centred, false);
}

//==============================================================================
Acts::Acts (juce::AudioProcessorValueTreeState& v, float& scale)
    : link (*v.getParameter ("model"), [this] (float x) { for (int i = 0; i < acts.size(); ++i) acts[i]->setToggleState (i == juce::roundToInt (x), juce::dontSendNotification); }, v.undoManager)
{
    for (int i = 0; i < goldenbeast::Models; ++i) { auto* c = acts.add (new Act (i, scale)); c->setTitle (billing[i].name); c->setTooltip (billing[i].tip); addAndMakeVisible (c); c->onClick = [this, i] { link.setValueAsCompleteGesture ((float) i); }; }
    link.sendInitialUpdate();
}
void Acts::resized() { const int n = acts.size(), gap = getWidth() / 80; for (int i = 0; i < n; ++i) { const int a = (getWidth() + gap) * i / n, b = (getWidth() + gap) * (i + 1) / n - gap; acts[i]->setBounds (a, 0, b - a, getHeight()); } }

void Acts::Act::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState(); const auto r = getLocalBounds().toFloat().reduced (1.5f * scale); g.setColour (on ? red : paper.darker (down ? 0.15f : over ? 0.06f : 0.0f)); g.fillRect (r); g.setColour (ink); g.drawRect (r, (on ? 3.5f : 2.0f) * scale);
    if (on) { g.setColour (skin); g.drawRect (r.reduced (6 * scale), 1.2f * scale); } if (hasKeyboardFocus (true)) { g.setColour (blue); g.drawRect (r.reduced (3.5f * scale), 2 * scale); }
    line (g, tall (60), billing[index].name, on ? skin : ink, r.reduced (18 * scale, 0).withTrimmedTop (12 * scale).withHeight (28 * scale)); g.setColour (on ? skin : ink); g.setFont (sansBold (13 * scale).withExtraKerningFactor (0.12f)); g.drawText (billing[index].note, r.withTrimmedTop (43 * scale).withHeight (17 * scale), juce::Justification::centred, false);
}

//==============================================================================
GoldenbeastSegments::GoldenbeastSegments (juce::AudioProcessorValueTreeState& v, const juce::String& id, const juce::StringArray& tipText)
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
void GoldenbeastSegments::resized() { const int n = buttons.size(); for (int i = 0; i < n; ++i) { const int a = getWidth() * i / n, b = getWidth() * (i + 1) / n; buttons[i]->setBounds (a, 0, b - a + (i < n - 1 ? 1 : 0), getHeight()); } }

//==============================================================================
GoldenBeastEditor::GoldenBeastEditor (GoldenBeastProcessor& p)
    : AudioProcessorEditor (p), drum (p), proc (p), acts (p.apvts, lnf.scale),
      jack (p.apvts, "jack", { "Input jack 1: full signal", "Input jack 2: half the signal, for hot pickups. On Milton Keynes '82 it skips the first tube" }),
      plug (p.apvts, "plug", { "Plug into the Bright channel", "Plug into the Normal channel: darker and fatter", "One guitar into both channels at once, as with a jumper cable" }),
      kicks (p.apvts, "kick", { "No kick", "Louder, after the amp: a clean lift for solos", "Harder, into the amp: pushes it into distortion" })
{
    setLookAndFeel (&lnf); addAndMakeVisible (drum); addAndMakeVisible (acts); for (auto* s : { &jack, &plug, &kicks }) addAndMakeVisible (s);
    presets = std::make_unique<ufx::PresetBar> (proc, "Golden Beast", GoldenBeastProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    struct Row { Dial* d; const char* id; const char* name; const char* tip; float x, r; double start; };
    for (const auto& q : std::initializer_list<Row> {
             { &input, "input", "Input", "How hot the guitar comes in. 0 dB suits a guitar plugged straight into an interface", 82, 46, 0.0 },
             { &bright, "bright", "Bright Vol.", "Volume of the Bright channel. There is no Master on this amp: turn it up and it distorts", 204, 58, 5.0 }, { &normal, "normal", "Normal Vol.", "Volume of the Normal channel", 328, 58, 5.0 },
             { &gain, "gain", "Gain", "Drive: how hard the first tube hits the second", 204, 58, 5.0 }, { &master, "master", "Master", "How hard the preamp hits the phase inverter. High settings add its distortion too", 328, 58, 5.0 },
             { &treble, "treble", "Treble", "Treble", 452, 58, 5.0 }, { &middle, "middle", "Middle", "Middle", 576, 58, 5.0 }, { &bass, "bass", "Bass", "Bass", 700, 58, 5.0 },
             { &kick, "kickdb", "Kick", "How much Boost or Push", 816, 48, 10.0 }, { &output, "output", "Output", "Output level", 922, 46, 0.0 } })
    {
        auto& d = *q.d; d.x = q.x; d.r = q.r; d.s.setTitle (q.d == &bright ? "Bright Volume" : q.d == &normal ? "Normal Volume" : q.name); d.s.setTooltip (q.tip); d.s.setDoubleClickReturnValue (true, q.start);
        d.name.setText (q.name, juce::dontSendNotification); d.name.setJustificationType (juce::Justification::centred); d.name.setInterceptsMouseClicks (false, false);
        d.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true); if (q.r < 50) d.s.getProperties().set ("marks", 12);
        addAndMakeVisible (d.s); addAndMakeVisible (d.name); d.link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, q.id, d.s);
    }
    emblem = juce::Drawable::parseSVGPath (emblemPath);
    timerCallback(); startTimerHz (15);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));
    setResizable (true, true); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

GoldenBeastEditor::~GoldenBeastEditor() { setLookAndFeel (nullptr); }

void GoldenBeastEditor::timerCallback()                                            // the '82 has Gain and Master where the others have two Volumes
{
    auto get = [this] (const char* id) { return juce::roundToInt (proc.apvts.getRawParameterValue (id)->load()); }; const bool late = get ("model") == goldenbeast::Master82; const int p = get ("plug");
    auto show = [] (Dial& d, bool v) { d.s.setVisible (v); d.name.setVisible (v); }; show (bright, ! late); show (normal, ! late); show (gain, late); show (master, late);
    auto on = [] (Dial& d, bool v) { if (d.s.isEnabled() != v) { d.s.setEnabled (v); d.name.setAlpha (v ? 1.0f : 0.45f); } };
    on (bright, p != goldenbeast::PlugNormal); on (normal, p != goldenbeast::PlugBright); on (kick, get ("kick") > 0);
    if (plug.isEnabled() == late) { plug.setEnabled (! late); plug.setAlpha (late ? 0.45f : 1.0f); }
}

void GoldenBeastEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; bill = {}; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    drum.setBounds (px (706), px (68), px (Drum::W), px (Drum::H)); acts.setBounds (px (36), px (268), px (928), px (66)); presets->setBounds (px (548), px (30), px (416), px (30));
    for (auto* d : { &input, &bright, &normal, &gain, &master, &treble, &middle, &bass, &kick, &output })
    {
        d->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (84), px (20)); const float top = row - d->r;
        d->s.setBounds (px (d->x - d->r), px (top), px (d->r * 2), px (d->r * 2 + 20)); d->name.setBounds (px (d->x - 62), px (row - 82), px (124), px (22));
    }
    const int y = px (577), h = px (32); jack.setBounds (px (36), y, px (84), h); plug.setBounds (px (150), y, px (270), h); kicks.setBounds (px (450), y, px (240), h);
}

void GoldenBeastEditor::paint (juce::Graphics& g)
{
    if (bill.isNull())                                                        // the printed bill, drawn once for each window size
    {
        bill = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true); juce::Graphics q (bill); q.addTransform (juce::AffineTransform::scale (scale)); q.fillAll (tile);
        for (int y = 0; y < 34; ++y) for (int x = -1; x < 26; ++x) { const juce::Rectangle<float> t ((float) x * 40 + (y % 2 ? 20.0f : 0.0f), (float) y * 20, 40, 20); q.setColour (tile.brighter (0.05f + 0.10f * (float) ((x * 7 + y * 13 + 60) % 5) / 4.0f)); q.fillRect (t.reduced (1.0f)); }
        q.setColour (juce::Colours::black.withAlpha (0.4f)); q.fillRect (17, 18, 972, 632); q.setColour (paper); q.fillRect (14, 13, 972, 634); q.setColour (ink); q.drawRect (juce::Rectangle<float> (21, 20, 958, 620), 4.0f); q.drawRect (juce::Rectangle<float> (28, 27, 944, 606), 1.4f);
        juce::Random dice (1930); for (int i = 0; i < 900; ++i) { q.setColour ((i % 3 ? juce::Colour (0xffb79b62) : paper.brighter (0.4f)).withAlpha (0.25f)); const float w = 0.6f + dice.nextFloat() * 1.6f; q.fillEllipse (14 + dice.nextFloat() * 970, 13 + dice.nextFloat() * 632, w, w); }
        line (q, tall (60), "TWICE NIGHTLY  *  MONDAY TO SATURDAY  *  UXBRIDGE ROAD, W.7", ink, { 40, 38, 484, 15 });
        rule (q, 38, 700, 68); line (q, tall (60), "THE GOLDEN", ink, { 40, 86, 226, 46 }); line (q, tall (60), "BRITISH STAGE PREAMPS", blue, { 288, 86, 410, 21 }); line (q, tall (60), "GUITARS, BASSES & VARIETY", ink, { 288, 114, 410, 18 });
        line (q, slab (60), "BEAST", ink, { 44, 147, 659, 98 }); line (q, slab (60), "BEAST", juce::Colour (0xffd79a21), { 39, 142, 659, 98 }); rule (q, 38, 700, 252);
        rule (q, 38, 962, 342); rule (q, 38, 962, 536);
        q.setColour (ink); q.setFont (sansBold (15)); q.drawText ("Jack", juce::Rectangle<float> (36, 554, 84, 20), juce::Justification::centred, false); q.drawText ("Plug", juce::Rectangle<float> (150, 554, 270, 20), juce::Justification::centred, false); q.drawText ("Kick", juce::Rectangle<float> (450, 554, 240, 20), juce::Justification::centred, false);
        q.fillPath (emblem, emblem.getTransformToScaleToFit ({ 860, 566, 32, 54 }, true)); q.setFont (slab (13)); q.drawText ("Umberfield", juce::Rectangle<float> (896, 577, 80, 16), juce::Justification::centredLeft, false); q.setFont (sans (13)); q.drawText ("Audio", juce::Rectangle<float> (896, 593, 60, 14), juce::Justification::centredLeft, false);
    }
    g.drawImageAt (bill, 0, 0);
}
