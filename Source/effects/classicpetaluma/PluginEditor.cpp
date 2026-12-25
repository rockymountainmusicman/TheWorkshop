#include "PluginEditor.h"
#include "Emblem.h"
using namespace classicpetalumalook;

namespace
{
struct Title { const char* name; const char* note; const char* tip; };
const Title titles[] { { "Clean", "open and glassy", "Depot, channel 1: the clean voice" }, { "Crunch", "one more tube stage", "Depot, channel 1: an extra tube stage in front, for rhythm that breaks up" },
    { "Blues", "warm, just breaking", "Depot, channel 2: warmer, and easy to push over the edge" }, { "Burn", "all of the gain", "Depot, channel 2: the hottest voice on this amp" },
    { "Rhythm 1", "clean and wide", "River Town: the clean rhythm voice" }, { "Rhythm 2", "crunchy and tight", "River Town: the harder rhythm voice" }, { "Lead", "two more tube stages, with Drive", "River Town: the singing lead. Its Drive knob sits between the tone controls and two more tube stages" } };
constexpr float hz[] { 80, 240, 750, 2200, 6600 };
}

//==============================================================================
Dome::Dome (PetalumaProcessor& p) : proc (p) { setTooltip ("The record turns while you play. The bulbs light up toward the middle as you push the amp: all of them lit means a tube has run out of room and is clipping"); startTimerHz (30); }

void Dome::timerCallback()
{
    const float s = proc.heat.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, s * 0.8f), was = heat; heat += (goal - heat) * (goal > heat ? 0.6f : 0.12f); if (heat < 0.003f) heat = 0.0f;
    speed += ((heat > 0.004f ? 0.16f : 0.0f) - speed) * 0.05f; if (speed < 0.001f) speed = 0.0f; angle = std::fmod (angle + speed, juce::MathConstants<float>::twoPi);
    if (speed > 0.0f || std::abs (heat - was) > 0.002f) repaint();
}

void Dome::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H)); const juce::Point<float> c (500, 250);
    {
        juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (300, 199, 400, 39);                              // the shine on the grooves stays, the label goes round
        g.setColour (red); g.fillEllipse (c.x - 58, c.y - 48, 116, 116); g.setColour (juce::Colour (0xffe9b04a)); g.drawEllipse (c.x - 53, c.y - 43, 106, 106, 1.5f); g.addTransform (juce::AffineTransform::rotation (angle, c.x, c.y + 10));
        g.setColour (card); for (int i = 0; i < 10; ++i) { const float a = juce::MathConstants<float>::twoPi * (float) i / 10.0f; juce::Path p; p.addStar (juce::Point<float> (c.x, c.y + 10).getPointOnCircumference (42, a), 5, 2.6f, 6.2f, a); g.fillPath (p); }
    }
    const int n = 27;
    for (int i = 0; i < n; ++i)
    {
        const float t = juce::MathConstants<float>::pi * (float) (i + 1) / (float) (n + 1), side = std::abs (std::cos (t)), x = 500.0f - 424.0f * std::copysign (std::pow (side, 0.86f), std::cos (t)), y = 224.0f - 152.0f * std::pow (std::sin (t), 0.93f);
        const float on = juce::jlimit (0.0f, 1.0f, (heat - (1.0f - std::abs ((float) (i - n / 2)) / (float) (n / 2 + 1)) * 0.9f) * 8.0f); if (std::abs (i - n / 2) < 3) continue;       // the script sits in the middle
        if (on > 0.0f) { g.setGradientFill ({ juce::Colour (0xffffe9a0).withAlpha (0.8f * on), x, y, juce::Colour (0x00ffb347), x + 17, y, true }); g.fillEllipse (x - 17, y - 17, 34, 34); }
        g.setColour (juce::Colour (0xff7a4b33).interpolatedWith (juce::Colour (0xfffff0b8), on)); g.fillEllipse (x - 4, y - 4, 8, 8); g.setColour (night); g.drawEllipse (x - 4, y - 4, 8, 8, 1.3f);
    }
}

//==============================================================================
Strips::Strips (juce::AudioProcessorValueTreeState& v, float& scale)
    : link (*v.getParameter ("model"), [this] (float x) { for (int i = 0; i < strips.size(); ++i) strips[i]->setToggleState (i == juce::roundToInt (x), juce::dontSendNotification); }, v.undoManager)
{
    for (int i = 0; i < petaluma::Voices; ++i) { auto* c = strips.add (new Strip (i, scale)); c->setTitle (juce::String (i < 4 ? "Depot " : "River Town ") + titles[i].name); c->setTooltip (titles[i].tip); addAndMakeVisible (c); c->onClick = [this, i] { link.setValueAsCompleteGesture ((float) i); }; }
    link.sendInitialUpdate();
}

void Strips::resized()                                                          // laid out in the panel's own units, 860 wide
{
    const float k = (float) getWidth() / 860.0f; const float at[petaluma::Voices][3] = { { 8, 0, 238 }, { 252, 0, 238 }, { 8, 37, 238 }, { 252, 37, 238 }, { 520, 0, 163 }, { 689, 0, 163 }, { 520, 37, 332 } };
    for (int i = 0; i < strips.size(); ++i) strips[i]->setBounds (juce::Rectangle<float> (at[i][0] * k, at[i][1] * k, at[i][2] * k, 34 * k).toNearestInt());
}

void Strips::Strip::paintButton (juce::Graphics& g, bool over, bool down)       // a typed card in a red printed border, lit from behind when chosen
{
    const bool on = getToggleState(); const auto r = getLocalBounds().toFloat().reduced (1.5f * scale); g.setColour (juce::Colour (0xff060303)); g.fillRoundedRectangle (r, 3 * scale);
    const float dark = on ? 0.0f : down ? 0.25f : over ? 0.38f : 0.55f; g.setGradientFill ({ juce::Colour (on ? 0xfffff3c4 : 0xfff2e6c6).darker (dark), 0, r.getY(), juce::Colour (on ? 0xffffc45a : 0xffd9c9a0).darker (dark), 0, r.getBottom(), false }); g.fillRoundedRectangle (r, 3 * scale);
    const juce::Colour line = on ? red : juce::Colour (0xff7a2c20); g.setColour (line); g.drawRoundedRectangle (r.reduced (2 * scale), 2 * scale, 1.5f * scale); auto in = r.reduced (9 * scale, 0);
    juce::Path star; star.addStar ({ in.getX() + 5 * scale, in.getCentreY() }, 5, 2.4f * scale, 6 * scale, 0); g.fillPath (star); in.removeFromLeft (16 * scale);
    const auto big = typed (19 * scale); g.setColour (night); g.setFont (big); const auto name = juce::String (titles[index].name); const float w = juce::GlyphArrangement::getStringWidth (big, name); g.drawText (name, in.translated (0, 2 * scale), juce::Justification::centredLeft, false);
    if (in.getWidth() - w > 118 * scale) { g.setFont (typed (12.5f * scale)); g.setColour (night.withAlpha (0.8f)); g.drawText (titles[index].note, in.translated (0, 1.5f * scale), juce::Justification::centredRight, false); }
    if (hasKeyboardFocus (true)) { g.setColour (mint); g.drawRoundedRectangle (r, 3 * scale, 1.6f * scale); }
}

//==============================================================================
ClassicpetalumaSegments::ClassicpetalumaSegments (juce::AudioProcessorValueTreeState& v, const juce::String& id, const juce::StringArray& tipText)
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
void ClassicpetalumaSegments::resized() { const int n = buttons.size(); for (int i = 0; i < n; ++i) { const int a = getWidth() * i / n, b = getWidth() * (i + 1) / n; buttons[i]->setBounds (a, 0, b - a + (i < n - 1 ? 1 : 0), getHeight()); } }

//==============================================================================
PetalumaEditor::PetalumaEditor (PetalumaProcessor& p)
    : AudioProcessorEditor (p), dome (p), proc (p), strips (p.apvts, lnf.scale),
      kicks (p.apvts, "kick", { "No kick", "Louder, after the amp: a clean lift for solos", "Harder, into the amp: pushes it into distortion" }),
      power (p.apvts, "power", { "The preamp only. Use this with a power stage or a power amp after it", "One power tube by itself in Class A, about 5 watts: it breaks up early and gently. Follow it with a cabinet only", "Two power tubes working together, 50 watts: tighter and louder before it gives. Follow it with a cabinet only" })
{
    setLookAndFeel (&lnf); addAndMakeVisible (dome); addAndMakeVisible (strips); addAndMakeVisible (kicks); addAndMakeVisible (power);
    presets = std::make_unique<ufx::PresetBar> (proc, "Classic Petaluma", PetalumaProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    struct Row { Dial* d; const char* id; const char* name; const char* tip; float x, y, r; double start; };
    for (const auto& q : std::initializer_list<Row> {
             { &gain, "gain", "Gain", "How hard the first stages drive the rest of the amp", 118, 503, 50, 5.0 }, { &treble, "treble", "Treble", "Treble. On these amps it also adds drive as you turn it up", 224, 503, 50, 5.0 }, { &mid, "mid", "Middle", "Middle", 330, 503, 50, 5.0 },
             { &bass, "bass", "Bass", "Bass. The tone controls come before most of the gain, so turn it down as you turn the gain up", 436, 503, 50, 5.0 }, { &master, "master", "Master", "The voice's own level, after its gain stages", 542, 503, 50, 5.0 }, { &drive, "drive", "Drive", "Lead Drive", 648, 503, 50, 5.0 },
             { &contour, "contour", "", "Contour: one knob that lifts lows and highs and scoops the middle", 818, 498, 52, 5.0 },
             { &input, "input", "Input", "How hot the guitar or bass comes in. 0 dB suits an instrument plugged straight into an interface", 112, 659, 34, 0.0 }, { &kick, "kickdb", "Amount", "How much Boost or Push", 362, 659, 34, 10.0 }, { &output, "output", "Output", "Output level", 450, 659, 34, 0.0 } })
    {
        auto& d = *q.d; d.x = q.x; d.y = q.y; d.r = q.r; d.s.setTitle (q.d == &contour ? "Contour" : q.name); d.s.setTooltip (q.tip); d.s.setDoubleClickReturnValue (true, q.start);
        d.name.setText (q.name, juce::dontSendNotification); d.name.setJustificationType (juce::Justification::centred); d.name.setInterceptsMouseClicks (false, false);
        d.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true); if (q.r < 40) d.s.getProperties().set ("marks", 12);
        addAndMakeVisible (d.s); addAndMakeVisible (d.name); d.link = std::make_unique<SliderLink> (proc.apvts, q.id, d.s);
    }
    for (size_t i = 0; i < 5; ++i)
    {
        auto& t = tubes[i]; const auto name = juce::String ((int) hz[i]); t.setSliderStyle (juce::Slider::LinearVertical); t.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); t.setTitle (name + " Hz"); t.setTooltip (name + " Hz. Double-click for the middle"); t.setDoubleClickReturnValue (true, 0.0); t.getProperties().set ("tube", (int) i);
        t.setPopupDisplayEnabled (true, true, this); addChildComponent (t); tubeLinks[i] = std::make_unique<SliderLink> (proc.apvts, "eq" + name, t);
    }
    for (auto* b : { &fat, &bright, &eq }) { b->setClickingTogglesState (true); addAndMakeVisible (b); }
    fatA = std::make_unique<ButtonLink> (proc.apvts, "fat", fat); brightA = std::make_unique<ButtonLink> (proc.apvts, "bright", bright); eqA = std::make_unique<ButtonLink> (proc.apvts, "eq", eq);
    emblem = juce::Drawable::parseSVGPath (emblemPath); art = juce::ImageCache::getFromMemory (PetalumaData::jukebox_jpg, PetalumaData::jukebox_jpgSize);
    timerCallback(); startTimerHz (20);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));
    setResizable (true, true); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

PetalumaEditor::~PetalumaEditor() { setLookAndFeel (nullptr); }

void PetalumaEditor::timerCallback()                                            // each voice shows only the controls it really has
{
    auto on = [] (juce::Component& c, bool v) { if (c.isEnabled() != v) c.setEnabled (v); }; auto dial = [&on] (Dial& d, bool v) { on (d.s, v); d.name.setAlpha (v ? 1.0f : 0.4f); }; auto value = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const int m = juce::roundToInt (value ("model")); const bool depot = petaluma::isDepot (m), lit = value ("eq") > 0.5f; dial (kick, value ("kick") > 0.5f); dial (drive, m == petaluma::Lead); dial (contour, lit); on (power, depot); on (fat, ! depot); on (bright, m == petaluma::Rhythm1 || m == petaluma::Lead);
    const float s = eq.getToggleState() ? 1.0f : 0.0f; if (! depot && s > 0.0f) { bubbles += 0.05f; for (auto& t : tubes) { t.getProperties().set ("time", bubbles); t.repaint(); } }
    for (auto& t : tubes) { on (t, lit); }
    if (eq.getButtonText() != (lit ? "On" : "Off")) eq.setButtonText (lit ? "On" : "Off");
    if (m == shown) return;
    const bool turned = shown < 0 || petaluma::isDepot (shown) != depot; shown = m; if (! turned) return;
    contour.s.setVisible (depot); for (auto& t : tubes) t.setVisible (! depot); eq.setTitle (depot ? "Contour" : "Equalizer"); eq.setTooltip (depot ? "Contour on or off" : "The five-band equalizer on or off");
    fat.setTooltip (depot ? "Only River Town has a Fat switch" : "Fattens the low middle"); bright.setTooltip (depot ? "Only River Town has a Bright switch" : "Adds sparkle, on Rhythm 1 and Lead"); drive.s.setTooltip (depot ? "Only River Town's Lead has a Drive knob" : "Lead Drive: how hard the lead's two extra tube stages are pushed"); repaint();
}

void PetalumaEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; cover = {}; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    dome.setBounds (0, 0, getWidth(), px (Dome::H)); strips.setBounds (px (70), px (276), px (860), px (72)); presets->setBounds (px (502), px (650), px (310), px (32));
    power.setBounds (px (152), px (351), px (406), px (28)); fat.setBounds (px (591), px (351), px (163), px (28)); bright.setBounds (px (759), px (351), px (163), px (28)); kicks.setBounds (px (166), px (650), px (150), px (32));
    for (auto* d : dials) { const float top = d->y - d->r; d->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (84), px (20)); d->s.setBounds (px (d->x - d->r), px (top), px (d->r * 2), px (d->r * 2 + 20)); d->name.setBounds (px (d->x - 62), px (top - 23), px (124), px (22)); }
    eq.setBounds (px (862), px (417), px (60), px (26)); for (size_t i = 0; i < 5; ++i) tubes[i].setBounds (px (724.0f + 40.0f * (float) i), px (450), px (28), px (108));
}

void PetalumaEditor::paint (juce::Graphics& g)
{
    if (cover.isNull())                                                         // the painted cabinet, fitted once for each window size
    {
        cover = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true); juce::Graphics q (cover); q.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        q.drawImage (art.getWidth() > getWidth() * 3 / 2 ? art.rescaled (getWidth(), getHeight(), juce::Graphics::highResamplingQuality) : art, getLocalBounds().toFloat());
        q.addTransform (juce::AffineTransform::scale (scale)); q.setColour (juce::Colour (0xffffd873)); q.setFont (typed (18)); q.drawText ("Depot '07", juce::Rectangle<float> (80, 257, 200, 20), juce::Justification::centredLeft, false); q.drawText ("River Town '90", juce::Rectangle<float> (592, 257, 200, 20), juce::Justification::centredLeft, false);
        q.setColour (ivory); q.setFont (sans (14)); q.drawText ("Two channels, two voices each", juce::Rectangle<float> (300, 257, 258, 20), juce::Justification::centredRight, false); q.setFont (sansBold (15)); q.drawText ("Power", juce::Rectangle<float> (84, 352, 62, 28), juce::Justification::centredLeft, false);
        for (auto [t, x, w] : { std::tuple<const char*, float, float> { "Kick", 166.0f, 150.0f }, { "Presets", 502.0f, 310.0f } }) q.drawText (t, juce::Rectangle<float> (x, 626, w, 18), juce::Justification::centred, false);
        q.fillPath (emblem, emblem.getTransformToScaleToFit ({ 826, 636, 32, 54 }, true)); q.setFont (typed (13.5f)); q.drawText ("Umberfield", juce::Rectangle<float> (861, 647, 80, 18), juce::Justification::centredLeft, false); q.setFont (sans (13)); q.drawText ("Audio", juce::Rectangle<float> (861, 664, 60, 14), juce::Justification::centredLeft, false);
    }
    g.drawImageAt (cover, 0, 0); juce::Graphics::ScopedSaveState save (g); g.addTransform (juce::AffineTransform::scale (scale)); const bool depot = petaluma::isDepot (juce::jmax (0, shown));
    g.setColour (juce::Colour (0xffffd873)); g.setFont (typed (18)); g.drawText (depot ? "Contour" : "Five bands", juce::Rectangle<float> (718, 420, 140, 22), juce::Justification::centredLeft, false);
    if (! depot) { g.setFont (sansBold (13)); g.setColour (ivory); const char* names[] = { "80", "240", "750", "2.2k", "6.6k" }; for (int i = 0; i < 5; ++i) g.drawText (names[i], juce::Rectangle<float> (718.0f + 40.0f * (float) i, 562, 40, 18), juce::Justification::centred, false); }
}
