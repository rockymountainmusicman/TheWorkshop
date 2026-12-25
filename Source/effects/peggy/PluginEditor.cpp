#include "PluginEditor.h"
#include "Emblem.h"
using namespace peggylook;

namespace
{
struct Stop { const char* name; const char* note; const char* tip; };
const Stop stops[] { { "WOODSIDE '61", "Small combo, one Tone knob", "Woodside '61: a small guitar combo on old octal tubes. Soft, warm and slow to break up" },
    { "LINDEN '68", "The big guitar combo", "Linden '68: the big guitar combo. Clean and wide, then a firm crunch" },
    { "FLIP TOP '62", "The bass amp in a box", "Flip Top '62: the bass amp whose works fold into its own cabinet. Round, clean and deep" } };
}

//==============================================================================
Footlights::Footlights (PeggyProcessor& p) : proc (p) { setTooltip ("The harder you push the amp, the more footlights come up. All of them lit means a tube has run out of room and is clipping"); startTimerHz (30); }

void Footlights::timerCallback()
{
    const float s = proc.heat.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, s * 0.8f), was = heat; heat += (goal - heat) * (goal > heat ? 0.6f : 0.12f); if (heat < 0.003f) heat = 0.0f;
    if (std::abs (heat - was) > 0.002f) repaint();
}

void Footlights::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H)); const int n = 17; const float base = 60;
    for (int i = 0; i < n; ++i)
    {
        const float x = 500.0f + (float) (i - n / 2) * 57.0f, far = (float) std::abs (i - n / 2) / (float) (n / 2 + 1), on = juce::jlimit (0.0f, 1.0f, (heat - far * 0.9f) * 6.0f);
        if (on > 0.0f)
        {
            juce::Path beam; beam.addTriangle (x - 7, base - 10, x + 7, base - 10, x + 34, 0); beam.addTriangle (x - 7, base - 10, x + 34, 0, x - 34, 0); beam.setUsingNonZeroWinding (true);
            g.setGradientFill ({ juce::Colour (0xffffe9a8).withAlpha (0.20f * on), x, base - 10, juce::Colour (0x00ffe9a8), x, 2, false }); g.fillPath (beam);
            g.setGradientFill ({ juce::Colour (0xfffff3c8).withAlpha (0.9f * on), x, base - 11, juce::Colour (0x00fff3c8), x + 19, base - 11, true }); g.fillEllipse (x - 19, base - 30, 38, 38);
        }
        juce::Path shell; shell.startNewSubPath (x - 14, base); shell.cubicTo (x - 15, base - 21, x + 15, base - 21, x + 14, base); shell.closeSubPath();
        g.setColour (gold.interpolatedWith (juce::Colour (0xffffe08a), on * 0.7f)); g.fillPath (shell); g.setColour (ink); g.strokePath (shell, juce::PathStrokeType (2.0f)); for (int k = -2; k < 3; ++k) g.drawLine (x + (float) k * 2.0f, base, x + (float) k * 4.6f, base - 14.0f + (float) std::abs (k) * 1.6f, 1.2f);
    }
}

//==============================================================================
PeggyActs::PeggyActs (juce::AudioProcessorValueTreeState& v, float& scale)
    : link (*v.getParameter ("model"), [this] (float x) { for (int i = 0; i < acts.size(); ++i) acts[i]->setToggleState (i == juce::roundToInt (x), juce::dontSendNotification); }, v.undoManager)
{
    for (int i = 0; i < peggy::Models; ++i) { auto* c = acts.add (new Act (i, scale)); c->setTitle (stops[i].name); c->setTooltip (stops[i].tip); addAndMakeVisible (c); c->onClick = [this, i] { link.setValueAsCompleteGesture ((float) i); }; }
    link.sendInitialUpdate();
}
void PeggyActs::resized() { const int n = acts.size(), gap = getWidth() / 50; for (int i = 0; i < n; ++i) { const int a = (getWidth() + gap) * i / n, b = (getWidth() + gap) * (i + 1) / n - gap; acts[i]->setBounds (a, 0, b - a, getHeight()); } }

void PeggyActs::Act::paintButton (juce::Graphics& g, bool over, bool down)          // a placard on the bill, with stepped corners
{
    const bool on = getToggleState(); const auto r = getLocalBounds().toFloat().reduced (2 * scale); auto card = [&] (juce::Rectangle<float> q, float n) { juce::Path p; p.startNewSubPath (q.getX() + n, q.getY()); p.lineTo (q.getRight() - n, q.getY()); p.lineTo (q.getRight() - n, q.getY() + n); p.lineTo (q.getRight(), q.getY() + n); p.lineTo (q.getRight(), q.getBottom() - n); p.lineTo (q.getRight() - n, q.getBottom() - n); p.lineTo (q.getRight() - n, q.getBottom()); p.lineTo (q.getX() + n, q.getBottom()); p.lineTo (q.getX() + n, q.getBottom() - n); p.lineTo (q.getX(), q.getBottom() - n); p.lineTo (q.getX(), q.getY() + n); p.lineTo (q.getX() + n, q.getY() + n); p.closeSubPath(); return p; };
    const auto shape = card (r, 7 * scale); g.setColour (on ? red : ivory.darker (down ? 0.25f : over ? 0.10f : 0.0f)); g.fillPath (shape); g.setColour (hasKeyboardFocus (true) ? gold : ink); g.strokePath (shape, juce::PathStrokeType (2.2f * scale));
    g.setColour (on ? gold : red); g.strokePath (card (r.reduced (4.5f * scale), 6 * scale), juce::PathStrokeType (1.2f * scale)); const auto text = on ? skin : ink; static const char* act[] { "ACT I", "ACT II", "ACT III" };
    g.setColour (on ? juce::Colour (0xfff0cf8a) : red); g.setFont (sansBold (11.5f * scale).withExtraKerningFactor (0.16f)); g.drawText (act[index], r.withTrimmedTop (7 * scale).withHeight (12 * scale), juce::Justification::centred, false);
    g.setColour (text); g.setFont (marquee (21 * scale).withExtraKerningFactor (0.04f)); g.drawText (stops[index].name, r.withTrimmedTop (18 * scale).withHeight (24 * scale), juce::Justification::centred, false); g.setFont (sans (14 * scale)); g.drawText (stops[index].note, r.withTrimmedTop (42 * scale).withHeight (16 * scale), juce::Justification::centred, false);
}

//==============================================================================
PeggySegments::PeggySegments (juce::AudioProcessorValueTreeState& v, const juce::String& id, const juce::StringArray& tipText)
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
void PeggySegments::resized() { const int n = buttons.size(); for (int i = 0; i < n; ++i) { const int a = getWidth() * i / n, b = getWidth() * (i + 1) / n; buttons[i]->setBounds (a, 0, b - a + (i < n - 1 ? 1 : 0), getHeight()); } }

//==============================================================================
PeggyEditor::PeggyEditor (PeggyProcessor& p)
    : AudioProcessorEditor (p), lights (p), proc (p), acts (p.apvts, lnf.scale),
      kicks (p.apvts, "kick", { "No kick", "Louder, after the amp: a clean lift for solos", "Harder, into the amp: pushes it into distortion" })
{
    setLookAndFeel (&lnf); addAndMakeVisible (lights); addAndMakeVisible (acts); addAndMakeVisible (kicks);
    presets = std::make_unique<ufx::PresetBar> (proc, "Peggy", PeggyProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    struct Row { Dial* d; const char* id; const char* name; const char* tip; float x, r; double start; };
    for (const auto& q : std::initializer_list<Row> {
             { &input, "input", "Input", "How hot the guitar or bass comes in. 0 dB suits an instrument plugged straight into an interface", 112, 46, 0.0 },
             { &volume, "volume", "Volume", "The amp's own Volume", 281, 64, 5.0 }, { &treble, "treble", "Treble", "Treble", 432, 64, 5.0 }, { &bass, "bass", "Bass", "Bass", 583, 64, 5.0 },
             { &kick, "kickdb", "Kick", "How much Boost or Push", 754, 48, 10.0 }, { &output, "output", "Output", "Output level", 882, 46, 0.0 } })
    {
        auto& d = *q.d; d.x = q.x; d.r = q.r; d.s.setTitle (q.name); d.s.setTooltip (q.tip); d.s.setDoubleClickReturnValue (true, q.start);
        d.name.setText (q.name, juce::dontSendNotification); d.name.setJustificationType (juce::Justification::centred); d.name.setInterceptsMouseClicks (false, false);
        d.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true); if (q.r < 50) d.s.getProperties().set ("marks", 12);
        addAndMakeVisible (d.s); addAndMakeVisible (d.name); d.link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, q.id, d.s);
    }
    for (auto* b : { &high, &low, &cut }) { b->setClickingTogglesState (true); addAndMakeVisible (b); }
    highA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "high", high); lowA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "low", low); cutA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "cut", cut);
    emblem = juce::Drawable::parseSVGPath (emblemPath); stage = juce::ImageCache::getFromMemory (PeggyData::stage_jpg, PeggyData::stage_jpgSize);
    timerCallback(); startTimerHz (15);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));
    setResizable (true, true); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

PeggyEditor::~PeggyEditor() { setLookAndFeel (nullptr); }

void PeggyEditor::timerCallback()                                              // each amp shows only the controls it really has
{
    auto on = [] (Dial& d, bool v) { if (d.s.isEnabled() != v) { d.s.setEnabled (v); d.name.setAlpha (v ? 1.0f : 0.45f); } }; on (kick, proc.apvts.getRawParameterValue ("kick")->load() > 0.5f);
    const int m = juce::roundToInt (proc.apvts.getRawParameterValue ("model")->load()); if (m == shown) return; shown = m; using namespace peggy; const bool one = m == Woodside61;
    treble.name.setText (one ? "Tone" : "Treble", juce::dontSendNotification); treble.s.setTitle (one ? "Tone" : "Treble"); treble.s.setTooltip (one ? "One Tone knob. Up: highs hop over the Volume control. Down: they bleed away" : "Treble");
    on (bass, ! one); bass.s.setTooltip (one ? "This amp has only a Tone knob" : "Bass"); high.setEnabled (! one); low.setEnabled (m == FlipTop62); cut.setEnabled (m == FlipTop62);
    high.setTooltip (one ? "This amp has no Ultra High switch" : "Lets highs hop over the Volume control. You hear it most with Volume low"); low.setTooltip (m == FlipTop62 ? "Takes the middle and highs down, for a deep, round bass" : "Only the Flip Top has this switch");
    cut.setTooltip (m == FlipTop62 ? "Adds power tubes on a solid state supply, a better speaker and a double baffle cabinet, the way the amp's designer liked them. Turn it off when a power stage or cabinet plugin comes after Peggy" : "Only the Flip Top has this switch");
    for (auto* b : { &high, &low, &cut }) b->setAlpha (b->isEnabled() ? 1.0f : 0.5f);
}

void PeggyEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; cover = {}; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    lights.setBounds (0, px (196), getWidth(), px (Footlights::H)); acts.setBounds (px (22), px (482), px (956), px (68)); presets->setBounds (px (522), px (591), px (326), px (32));
    for (auto* d : { &input, &volume, &treble, &bass, &kick, &output })
    {
        d->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (84), px (20)); const float top = row - 6 - d->r;
        d->s.setBounds (px (d->x - d->r), px (top), px (d->r * 2), px (d->r * 2 + 20)); d->name.setBounds (px (d->x - 62), px (top - 19), px (124), px (22));
    }
    const int y = px (591), h = px (32); high.setBounds (px (26), y, px (88), h); low.setBounds (px (119), y, px (88), h); cut.setBounds (px (212), y, px (118), h); kicks.setBounds (px (346), y, px (164), h);
}

void PeggyEditor::paint (juce::Graphics& g)
{
    if (cover.isNull())                                                         // the painted stage, fitted once for each window size
    {
        cover = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true); juce::Graphics q (cover); q.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        q.drawImage (stage.getWidth() > getWidth() * 3 / 2 ? stage.rescaled (getWidth(), getHeight(), juce::Graphics::highResamplingQuality) : stage, getLocalBounds().toFloat());
        q.addTransform (juce::AffineTransform::scale (scale)); q.setColour (paper); q.setFont (sansBold (14).withExtraKerningFactor (0.06f)); auto head = [&q] (const char* t, float x, float w) { q.drawText (t, juce::Rectangle<float> (x, 570, w, 18), juce::Justification::centred, false); };
        head ("Switches", 26, 304); head ("Kick", 346, 164); head ("Presets", 522, 326);
        q.fillPath (emblem, emblem.getTransformToScaleToFit ({ 866, 573, 32, 54 }, true)); q.setFont (marquee (13)); q.drawText ("Umberfield", juce::Rectangle<float> (902, 584, 94, 16), juce::Justification::centredLeft, false); q.setFont (sans (13)); q.drawText ("Audio", juce::Rectangle<float> (902, 601, 60, 14), juce::Justification::centredLeft, false);
    }
    g.drawImageAt (cover, 0, 0);
}
