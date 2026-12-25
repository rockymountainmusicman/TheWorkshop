#include "PluginEditor.h"
#include "Emblem.h"
using namespace classicinglewoodlook;

namespace
{
struct Stop { const char* name; const char* note; const char* tip; juce::uint32 colour; };
const Stop stops[] { { "INGLEWOOD '57", "Small combo, one Tone knob", "Inglewood '57: the small combo. One vibrato stage: a gentle, vocal sway", 0xffc04f35 },
    { "TORRANCE '59", "The big combo, deep water", "Torrance '59: the big combo. Two vibrato stages in a row, for the deepest pitch swing of the three", 0xff1f4460 },
    { "LUBBOCK '58", "Two speakers in stereo", "Lubbock '58: the stereo combo. Each speaker has its own vibrato, and they swing opposite ways", 0xff2c7c84 } };

void palm (juce::Graphics& g, float x, float base, float height, float lean, bool right)
{
    const float way = right ? -1.0f : 1.0f; const juce::Point<float> foot (x, base), top (x + way * 14.0f + lean * 15.0f, base - height + std::abs (lean) * 2.0f), mid (x - way * 9.0f + lean * 2.0f, base - height * 0.5f);
    juce::Path trunk; trunk.startNewSubPath (foot.x - 8, foot.y); trunk.quadraticTo (mid.x - 5, mid.y, top.x - 3.5f, top.y); trunk.lineTo (top.x + 3.5f, top.y); trunk.quadraticTo (mid.x + 6, mid.y, foot.x + 9, foot.y); trunk.closeSubPath();
    g.setColour (juce::Colour (0xffa8703f)); g.fillPath (trunk); g.setColour (ink); g.strokePath (trunk, juce::PathStrokeType (2.0f));
    for (int i = 1; i < 11; ++i) { const float t = (float) i / 11.0f, u = 1 - t; const juce::Point<float> q (u * u * foot.x + 2 * u * t * mid.x + t * t * top.x, u * u * foot.y + 2 * u * t * mid.y + t * t * top.y); const float w = 7.5f - 4.0f * t; g.drawLine (q.x - w, q.y - 1.5f, q.x + w * 0.4f, q.y + 1.5f, 1.3f); }
    for (int i = 0; i < 9; ++i)                                                // fronds: the outer ones trail behind the swing
    {
        const float a = -2.95f + 0.59f * (float) i, far = 46.0f + 10.0f * (float) (i % 3), droop = 15.0f + 11.0f * std::abs (std::cos (a)); const juce::Point<float> tip (top.x + std::cos (a) * far - lean * 7.0f, top.y + std::sin (a) * far * 0.62f + droop + lean * 6.0f * std::cos (a)), bend (top.x + std::cos (a) * far * 0.55f, top.y + std::sin (a) * far * 0.85f - 8.0f);
        const auto dir = tip - top; const float len = juce::jmax (1.0f, dir.getDistanceFromOrigin()); const juce::Point<float> n (-dir.y / len * 7.0f, dir.x / len * 7.0f); juce::Path f; f.startNewSubPath (top); f.quadraticTo (bend + n, tip); f.quadraticTo (bend - n, top); f.closeSubPath();
        g.setColour (i % 2 ? juce::Colour (0xff3f7f55) : juce::Colour (0xff2b6349)); g.fillPath (f); g.setColour (ink); g.strokePath (f, juce::PathStrokeType (1.7f)); juce::Path vein; vein.startNewSubPath (top); vein.quadraticTo (bend, tip); g.setColour (juce::Colour (0xff9fc48a)); g.strokePath (vein, juce::PathStrokeType (1.0f));
    }
    for (float d : { -5.0f, 4.0f }) { g.setColour (gold); g.fillEllipse (top.x + d - 4, top.y + 1, 8, 8); g.setColour (ink); g.drawEllipse (top.x + d - 4, top.y + 1, 8, 8, 1.5f); }
}
}

//==============================================================================
Shore::Shore (InglewoodProcessor& p) : proc (p) { setTooltip ("The palms sway with the vibrato, one for each side. The pier lights come on as you push the amp: all of them lit means a tube has run out of room and is clipping"); startTimerHz (30); }

void Shore::timerCallback()
{
    const float s = proc.heat.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, s * 0.8f), was = heat; heat += (goal - heat) * (goal > heat ? 0.6f : 0.12f); if (heat < 0.003f) heat = 0.0f; bool moved = std::abs (heat - was) > 0.002f;
    for (int i = 0; i < 2; ++i) { const float to = juce::jlimit (-1.3f, 1.3f, 1.6f * proc.sway[i].load()), at = lean[i]; lean[i] += (to - at) * 0.5f; moved = moved || std::abs (lean[i] - at) > 0.004f; }
    if (moved) repaint();
}

void Shore::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H)); palm (g, 56, 258, 150, lean[0], false); palm (g, 944, 258, 150, lean[1], true);
    const int n = 25; const float y = 260;
    for (int i = 0; i < n; ++i)
    {
        const float x = 500.0f + (float) (i - n / 2) * 40.0f, far = (float) std::abs (i - n / 2) / (float) (n / 2 + 1), on = juce::jlimit (0.0f, 1.0f, (heat - far * 0.9f) * 8.0f);
        if (on > 0.0f) { g.setGradientFill ({ juce::Colour (0xffffe9a0).withAlpha (0.85f * on), x, y, juce::Colour (0x00ffe9a0), x + 17, y, true }); g.fillEllipse (x - 17, y - 17, 34, 34); }
        g.setColour (juce::Colour (0xffb9a57c).interpolatedWith (juce::Colour (0xffffe07a), on)); g.fillEllipse (x - 4.5f, y - 4.5f, 9, 9); g.setColour (ink); g.drawEllipse (x - 4.5f, y - 4.5f, 9, 9, 1.6f);
    }
}

//==============================================================================
Stamps::Stamps (juce::AudioProcessorValueTreeState& v, float& scale)
    : link (*v.getParameter ("model"), [this] (float x) { for (int i = 0; i < stamps.size(); ++i) stamps[i]->setToggleState (i == juce::roundToInt (x), juce::dontSendNotification); }, v.undoManager)
{
    for (int i = 0; i < inglewood::Models; ++i) { auto* c = stamps.add (new Stamp (i, scale)); c->setTitle (stops[i].name); c->setTooltip (stops[i].tip); addAndMakeVisible (c); c->onClick = [this, i] { link.setValueAsCompleteGesture ((float) i); }; }
    link.sendInitialUpdate();
}
void Stamps::resized() { const int n = stamps.size(), gap = getWidth() / 50; for (int i = 0; i < n; ++i) { const int a = (getWidth() + gap) * i / n, b = (getWidth() + gap) * (i + 1) / n - gap; stamps[i]->setBounds (a, 0, b - a, getHeight()); } }

void Stamps::Stamp::paintButton (juce::Graphics& g, bool over, bool down)      // a postage stamp, with its perforated edge
{
    const bool on = getToggleState(); const auto r = getLocalBounds().toFloat().reduced (3 * scale); const juce::Colour c (stops[index].colour); const float bite = 2.6f * scale;
    const int nx = juce::roundToInt (r.getWidth() / (8.6f * scale)), ny = juce::roundToInt (r.getHeight() / (8.6f * scale));
    g.setColour (hasKeyboardFocus (true) ? red : ink.withAlpha (0.35f)); g.fillRect (r.translated (1.5f * scale, 2.0f * scale)); g.setColour (skin); g.fillRect (r); g.setColour (juce::Colour (0xffe9d7a9));
    for (int i = 0; i <= nx; ++i) for (float y : { r.getY(), r.getBottom() }) g.fillEllipse (r.getX() + r.getWidth() * (float) i / (float) nx - bite, y - bite, bite * 2, bite * 2);
    for (int i = 0; i <= ny; ++i) for (float x : { r.getX(), r.getRight() }) g.fillEllipse (x - bite, r.getY() + r.getHeight() * (float) i / (float) ny - bite, bite * 2, bite * 2);
    const auto in = r.reduced (6.5f * scale); g.setColour (on ? c : c.interpolatedWith (skin, down ? 0.65f : over ? 0.76f : 0.84f)); g.fillRect (in); g.setColour (c); g.drawRect (in, 1.6f * scale); if (on) { g.setColour (skin); g.drawRect (in.reduced (3 * scale), 1.0f * scale); }
    {
        juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (in.toNearestInt()); g.setColour ((on ? skin : c).withAlpha (on ? 0.24f : 0.20f));
        for (int k = 0; k < 3; ++k) { juce::Path w; const float y = in.getBottom() - (float) (4 + k * 7) * scale; w.startNewSubPath (in.getX(), y); for (float x = in.getX(); x < in.getRight(); x += 26 * scale) w.quadraticTo (x + 13 * scale, y - 9 * scale, x + 26 * scale, y); g.strokePath (w, juce::PathStrokeType (1.6f * scale)); }
    }
    g.setColour (on ? skin : ink); g.setFont (tall (29 * scale).withExtraKerningFactor (0.05f)); g.drawText (stops[index].name, in.withTrimmedTop (6 * scale).withHeight (29 * scale), juce::Justification::centred, false); g.setFont (sans (14.5f * scale)); g.drawText (stops[index].note, in.withTrimmedTop (36 * scale).withHeight (17 * scale), juce::Justification::centred, false);
}

//==============================================================================
ClassicinglewoodSegments::ClassicinglewoodSegments (juce::AudioProcessorValueTreeState& v, const juce::String& id, const juce::StringArray& tipText)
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
void ClassicinglewoodSegments::resized() { const int n = buttons.size(); for (int i = 0; i < n; ++i) { const int a = getWidth() * i / n, b = getWidth() * (i + 1) / n; buttons[i]->setBounds (a, 0, b - a + (i < n - 1 ? 1 : 0), getHeight()); } }

//==============================================================================
InglewoodEditor::InglewoodEditor (InglewoodProcessor& p)
    : AudioProcessorEditor (p), shore (p), proc (p), stamps (p.apvts, lnf.scale),
      kicks (p.apvts, "kick", { "No kick", "Louder, after the amp: a clean lift for solos", "Harder, into the amp: pushes it into distortion" })
{
    setLookAndFeel (&lnf); addAndMakeVisible (shore); addAndMakeVisible (stamps); addAndMakeVisible (kicks);
    presets = std::make_unique<ufx::PresetBar> (proc, "Classic Inglewood", InglewoodProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    struct Row { Dial* d; const char* id; const char* name; const char* tip; float x, r; double start; };
    for (const auto& q : std::initializer_list<Row> {
             { &input, "input", "Input", "How hot the guitar or bass comes in. 0 dB suits an instrument plugged straight into an interface", 72, 41, 0.0 },
             { &volume, "volume", "Volume", "The amp's own Volume", 185, 58, 5.0 }, { &treble, "treble", "Treble", "Treble", 311, 58, 5.0 }, { &bass, "bass", "Bass", "Bass", 437, 58, 5.0 },
             { &speed, "speed", "Speed", "How fast the pitch swings: about 4 to 7 times a second", 566, 58, 5.0 }, { &depth, "depth", "Depth", "How far the pitch swings", 690, 58, 7.0 },
             { &kick, "kickdb", "Kick", "How much Boost or Push", 812, 41, 10.0 }, { &output, "output", "Output", "Output level", 924, 41, 0.0 } })
    {
        auto& d = *q.d; d.x = q.x; d.r = q.r; d.s.setTitle (q.name); d.s.setTooltip (q.tip); d.s.setDoubleClickReturnValue (true, q.start);
        d.name.setText (q.name, juce::dontSendNotification); d.name.setJustificationType (juce::Justification::centred); d.name.setInterceptsMouseClicks (false, false);
        d.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true); if (q.r < 50) d.s.getProperties().set ("marks", 12);
        if (q.d == &speed || q.d == &depth) d.s.getProperties().set ("warm", true);
        addAndMakeVisible (d.s); addAndMakeVisible (d.name); d.link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, q.id, d.s);
    }
    using Link = juce::AudioProcessorValueTreeState::ButtonAttachment; for (auto* b : { &mellow, &vibrato, &stereo }) { b->setClickingTogglesState (true); addAndMakeVisible (b); }
    mellowA = std::make_unique<Link> (proc.apvts, "mellow", mellow); vibratoA = std::make_unique<Link> (proc.apvts, "vibrato", vibrato); stereoA = std::make_unique<Link> (proc.apvts, "stereo", stereo);
    vibrato.setTooltip ("True pitch vibrato on or off. The signal still runs through the vibrato tubes when it is off, as on the real amps");
    emblem = juce::Drawable::parseSVGPath (emblemPath); card = juce::ImageCache::getFromMemory (InglewoodData::postcard_jpg, InglewoodData::postcard_jpgSize);
    timerCallback(); startTimerHz (15);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));
    setResizable (true, true); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

InglewoodEditor::~InglewoodEditor() { setLookAndFeel (nullptr); }

void InglewoodEditor::timerCallback()                                          // each amp shows only the controls it really has
{
    auto on = [] (Dial& d, bool v) { if (d.s.isEnabled() != v) { d.s.setEnabled (v); d.name.setAlpha (v ? 1.0f : 0.45f); } }; auto value = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const bool swing = value ("vibrato") > 0.5f; on (kick, value ("kick") > 0.5f); on (speed, swing); on (depth, swing);
    const int m = juce::roundToInt (value ("model")); const bool two = m == inglewood::Lubbock58 && swing; if (stereo.isEnabled() != two) { stereo.setEnabled (two); stereo.setAlpha (two ? 1.0f : 0.5f); }
    if (m == shown) return;
    shown = m; const bool one = m == inglewood::Inglewood57;
    treble.name.setText (one ? "Tone" : "Treble", juce::dontSendNotification); treble.s.setTitle (one ? "Tone" : "Treble"); treble.s.setTooltip (one ? "One Tone knob: turn it down to take highs away" : "Treble"); on (bass, ! one); bass.s.setTooltip (one ? "This amp has only a Tone knob" : "Bass");
    mellow.setEnabled (! one); mellow.setAlpha (one ? 0.5f : 1.0f); mellow.setTooltip (one ? "This amp has no Mellow switch" : "Takes the highs well down for a dark, soft tone");
    stereo.setTooltip (m == inglewood::Lubbock58 ? "The two sides swing opposite ways. Needs a stereo track to hear it. Off: both sides swing together" : "Only Lubbock '58 has two speakers with their own vibrato");
}

void InglewoodEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; cover = {}; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    shore.setBounds (0, 0, getWidth(), px (Shore::H)); stamps.setBounds (px (12), px (468), px (976), px (90)); presets->setBounds (px (522), px (597), px (326), px (32));
    for (auto* d : { &input, &volume, &treble, &bass, &speed, &depth, &kick, &output })
    {
        d->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (84), px (20)); const float top = row - d->r;
        d->s.setBounds (px (d->x - d->r), px (top), px (d->r * 2), px (d->r * 2 + 20)); d->name.setBounds (px (d->x - 62), px (top - 22), px (124), px (22));
    }
    const int y = px (597), h = px (32); mellow.setBounds (px (26), y, px (92), h); vibrato.setBounds (px (124), y, px (92), h); stereo.setBounds (px (222), y, px (92), h); kicks.setBounds (px (338), y, px (164), h);
}

void InglewoodEditor::paint (juce::Graphics& g)
{
    if (cover.isNull())                                                         // the printed card, fitted once for each window size
    {
        cover = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true); juce::Graphics q (cover); q.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        q.drawImage (card.getWidth() > getWidth() * 3 / 2 ? card.rescaled (getWidth(), getHeight(), juce::Graphics::highResamplingQuality) : card, getLocalBounds().toFloat());
        q.addTransform (juce::AffineTransform::scale (scale)); q.setColour (ink); q.setFont (sansBold (14).withExtraKerningFactor (0.06f)); auto head = [&q] (const char* t, float x, float w) { q.drawText (t, juce::Rectangle<float> (x, 576, w, 18), juce::Justification::centred, false); };
        head ("Switches", 26, 288); head ("Kick", 338, 164); head ("Presets", 522, 326);
        q.fillPath (emblem, emblem.getTransformToScaleToFit ({ 866, 579, 32, 54 }, true)); q.setFont (tall (18).withExtraKerningFactor (0.05f)); q.drawText ("Umberfield", juce::Rectangle<float> (903, 588, 94, 18), juce::Justification::centredLeft, false); q.setFont (sans (13)); q.drawText ("Audio", juce::Rectangle<float> (903, 606, 60, 14), juce::Justification::centredLeft, false);
    }
    g.drawImageAt (cover, 0, 0);
}
