#include "PluginEditor.h"
#include "Emblem.h"
using namespace thebumblebeelook;

//==============================================================================
Racer::Racer (BumblebeeProcessor& p) : proc (p) { setTooltip ("The propeller turns while you play. The exhaust flames grow as you push the amp: full flames mean a tube has run out of room and is clipping"); startTimerHz (30); }

void Racer::timerCallback()
{
    const float s = proc.heat.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, s * 0.8f), was = heat; heat += (goal - heat) * (goal > heat ? 0.6f : 0.12f); if (heat < 0.003f) heat = 0.0f;
    speed += ((heat > 0.004f ? 1.0f : 0.0f) - speed) * 0.08f; if (speed < 0.004f) speed = 0.0f; angle = std::fmod (angle + speed * 1.1f, juce::MathConstants<float>::twoPi); flicker = std::fmod (flicker + 0.9f, 100.0f);
    if (speed > 0.0f || std::abs (heat - was) > 0.002f) repaint();
}

void Racer::paint (juce::Graphics& g)                                           // in the painted plane's own units: nose to the right, tilted nine degrees up
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H)); g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (-9.0f)).scaled (1.04f).translated (196, 116));
    const float hot = juce::jlimit (0.0f, 1.0f, (heat - 0.12f) / 0.75f);
    if (hot > 0.0f) for (int i = 0; i < 2; ++i) for (int layer = 0; layer < 3; ++layer)
    {
        const float x = 100.0f + 12.0f * (float) i, y = -47.0f, wave = 0.86f + 0.14f * std::sin (flicker * 2.1f + (float) i * 1.7f), len = (12.0f + 74.0f * hot) * wave * (1.0f - 0.30f * (float) layer), fat = (4.0f + 7.0f * hot) * (1.0f - 0.28f * (float) layer);
        juce::Path f; f.startNewSubPath (x, y + 1.5f); f.cubicTo (x - len * 0.25f, y - fat * 1.7f, x - len * 0.6f, y - fat * 0.4f, x - len, y - fat * 1.5f - 6.0f * std::sin (flicker + (float) i)); f.cubicTo (x - len * 0.65f, y + fat * 0.3f, x - len * 0.2f, y + fat * 0.7f, x, y + 1.5f); g.setColour (layer == 0 ? red : layer == 1 ? juce::Colour (0xfff08a1c) : juce::Colour (0xffffe27a)); g.fillPath (f);
    }
    const juce::Point<float> hub (141, 0); const float long_ = 62.0f, thin = 9.0f;                                                                   // the propeller, seen almost from the side
    if (speed > 0.05f) { g.setColour (cream.withAlpha (0.34f * speed)); g.fillEllipse (hub.x - thin, hub.y - long_, thin * 2, long_ * 2); g.setColour (honey.withAlpha (0.75f * speed)); g.drawEllipse (hub.x - thin, hub.y - long_, thin * 2, long_ * 2, 2.0f); }
    for (int blade = 0; blade < 2; ++blade)
    {
        const float a = angle + juce::MathConstants<float>::pi * (float) blade, up = std::cos (a), side = std::sin (a), w = 3.0f + 4.0f * std::abs (side); const juce::Point<float> tip (hub.x + thin * side, hub.y - long_ * up);
        juce::Path p; p.startNewSubPath (hub.x - 2.5f, hub.y); p.quadraticTo (hub.x - w + thin * side * 0.6f, hub.y - long_ * up * 0.6f, tip.x, tip.y); p.quadraticTo (hub.x + w + thin * side * 0.6f, hub.y - long_ * up * 0.6f, hub.x + 2.5f, hub.y); p.closeSubPath();
        g.setColour (ink.withAlpha (1.0f - 0.55f * speed)); g.strokePath (p, juce::PathStrokeType (3.0f)); g.setColour (juce::Colour (0xff8a4a1c).withAlpha (1.0f - 0.55f * speed)); g.fillPath (p); if (std::abs (up) > 0.35f) { g.setColour (honey.withAlpha (1.0f - 0.4f * speed)); g.fillEllipse (juce::Rectangle<float> (5, 9).withCentre (hub + (tip - hub) * 0.88f)); }
    }
    juce::Path nose; nose.startNewSubPath (130, -13); nose.cubicTo (146, -11, 154, -5, 156, 0); nose.cubicTo (154, 5, 146, 11, 130, 13); nose.closeSubPath(); g.setColour (red); g.fillPath (nose); g.setColour (ink); g.strokePath (nose, juce::PathStrokeType (4.0f));
}

//==============================================================================
Keys::Keys (juce::Component& owner, juce::AudioProcessorValueTreeState& v, const juce::String& id, const juce::StringArray& names, const juce::StringArray& titles, const juce::StringArray& tipText)
    : link (*v.getParameter (id), [this] (float x) { for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == juce::roundToInt (x), juce::dontSendNotification); }, v.undoManager)
{
    for (int i = 0; i < names.size(); ++i) { auto* b = buttons.add (new juce::TextButton (names[i])); b->setTitle (titles[i]); b->setTooltip (tipText[i]); owner.addAndMakeVisible (b); b->onClick = [this, i] { link.setValueAsCompleteGesture ((float) i); }; }
    link.sendInitialUpdate();
}

//==============================================================================
BumblebeeEditor::BumblebeeEditor (BumblebeeProcessor& p)
    : AudioProcessorEditor (p), racer (p), proc (p),
      amps (*this, p.apvts, "model", { "Clean", "Drive", "Clean", "Drive", "Clean" }, { "Hive '84 clean", "Hive '84 drive", "Hive '97 clean", "Hive '97 drive", "Meadow '76" },
            { "The classic Hive, clean: two tube stages, warm and full", "The classic Hive with its two extra drive stages: smooth and singing. The tone controls shape the sound on its way in",
              "The later Hive, clean: brighter and more open", "The later Hive's drive: thicker, with a second set of tone controls after it", "The big clean amp, with its stepped Low and High filters. It stays clean almost all the way up" }),
      power (*this, p.apvts, "power", { "Preamp", "50 W", "100 W" }, { "Preamp only", "50 watts", "100 watts" }, { "The preamp only. Follow it with a power stage and a cabinet", "On through two of the power tubes, their transformer and speaker load. Follow it with a cabinet only", "On through all four power tubes. Follow it with a cabinet only" }),
      kicks (*this, p.apvts, "kick", { "Off", "Boost", "Push" }, { "Kick off", "Kick boost", "Kick push" }, { "No kick", "A clean lift after the amp", "Drives the amp's input harder, so it distorts" })
{
    setLookAndFeel (&lnf); addAndMakeVisible (racer);
    presets = std::make_unique<ufx::PresetBar> (proc, "The Bumblebee", BumblebeeProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    struct Row { int d; const char* id; const char* name; const char* title; const char* tip; float x, y, r; double start; };
    const float row = 392, big = 47, mid = 547, small = 31;
    for (const auto& q : std::initializer_list<Row> {
             { Volume, "volume", "Volume", "", "How hard the first stages play. With the drive on, it also sets how much reaches the drive", 92, row, big, 5 }, { Treble, "treble", "Treble", "", "Treble, before any drive", 194, row, big, 5 }, { Mid, "mid", "Middle", "", "Middle, before any drive", 296, row, big, 5 }, { Bass, "bass", "Bass", "", "Bass, before any drive. Turn it down as you turn the drive up", 398, row, big, 5 },
             { Trim, "trim", "Trim", "", "How much of the clean sound is fed to the drive. On the real amps this one hides inside", 501, row, big, 3 }, { Drive, "drive", "Drive", "", "How hard the second drive stage is pushed", 603, row, big, 5 }, { Ratio, "ratio", "Ratio", "", "The level of the drive on its way to the Master", 705, row, big, 5 },
             { Master, "master", "Master", "", "The amp's level into the power tubes", 808, row, big, 5 }, { Presence, "presence", "Presence", "", "Edge in the power tubes. It works when the 50 W or 100 W power is on", 910, row, big, 5 },
             { Treble2, "treble2", "Treble", "Treble after the drive", "Treble after the drive", 408, mid, small, 5 }, { Mid2, "mid2", "Middle", "Middle after the drive", "Middle after the drive", 501, mid, small, 5 }, { Bass2, "bass2", "Bass", "Bass after the drive", "Bass after the drive", 594, mid, small, 5 },
             { Low, "low", "Low", "Low filter", "How much bottom comes through, in seven steps", 750, mid, small, 7 }, { High, "high", "High", "High filter", "How much top comes through, in seven steps", 866, mid, small, 3 },
             { Input, "input", "Input", "", "How hot the guitar or bass comes in. 0 dB suits an instrument plugged straight into an interface", 88, 664, 31, 0 }, { KickAmount, "kickdb", "Amount", "Kick amount", "How much Boost or Push", 340, 664, 31, 10 }, { Output, "output", "Output", "", "Output level", 430, 664, 31, 0 } })
    {
        auto& d = dials[(size_t) q.d]; d.x = q.x; d.y = q.y; d.r = q.r; d.s.setTitle (*q.title ? q.title : q.name); d.s.setTooltip (q.tip); d.s.setDoubleClickReturnValue (true, q.start);
        d.name.setText (q.name, juce::dontSendNotification); d.name.setJustificationType (juce::Justification::centred); d.name.setInterceptsMouseClicks (false, false); d.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        auto& set = d.s.getProperties(); const bool plated = q.d >= Treble2 && q.d <= High; set.set ("onPlate", plated); if (plated) { d.name.setColour (juce::Label::textColourId, cream); d.s.setColour (juce::Slider::textBoxTextColourId, cream); }
        if (q.d == Low || q.d == High) { set.set ("marks", 6); set.set ("first", 1); } else if (q.r < 40) { set.set ("marks", q.d >= Input ? 12 : 10); set.set ("numbers", false); }
        addAndMakeVisible (d.s); addAndMakeVisible (d.name); d.link = std::make_unique<SliderLink> (proc.apvts, q.id, d.s);
    }
    const char* const ids[] = { "bright", "deep", "jazz", "lift" }; const char* const names[] = { "Bright", "Deep", "Jazz", "Lift" };
    const char* const what[] = { "Lets the top through as the Volume comes down. On the Meadow it does the same", "Fills in the middle on the Hive, and the bottom on the Meadow", "Up: the rounder jazz tone circuit. Down: the rock one", "Lets go of the tone controls, for a full-bodied jump in level and drive" };
    for (size_t i = 0; i < 4; ++i) { auto& l = levers[i]; l.b.setButtonText (names[i]); l.b.setTooltip (what[i]); addAndMakeVisible (l.b); l.link = std::make_unique<ButtonLink> (proc.apvts, ids[i], l.b); }
    emblem = juce::Drawable::parseSVGPath (emblemPath); art = juce::ImageCache::getFromMemory (BumblebeeData::airrace_jpg, BumblebeeData::airrace_jpgSize);
    timerCallback(); startTimerHz (20);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));
    setResizable (true, true); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

BumblebeeEditor::~BumblebeeEditor() { setLookAndFeel (nullptr); }

void BumblebeeEditor::timerCallback()                                           // each amp lights only the controls it really has
{
    using namespace bumblebee; auto value = [this] (const char* id) { return juce::roundToInt (proc.apvts.getRawParameterValue (id)->load()); };
    auto on = [] (juce::Component& c, bool v) { if (c.isEnabled() != v) c.setEnabled (v); }; auto dial = [&] (int d, bool v) { on (dials[(size_t) d].s, v); dials[(size_t) d].name.setAlpha (v ? 1.0f : 0.45f); };
    const int m = value ("model"); const bool drive = isDrive (m); dial (Trim, drive); dial (Drive, drive); dial (Ratio, m == Drive84); dial (Presence, m != Meadow && value ("power") > 0); for (int d : { Treble2, Mid2, Bass2 }) dial (d, m == Drive97); for (int d : { Low, High }) dial (d, m == Meadow); dial (KickAmount, value ("kick") > 0);
    on (levers[1].b, is84 (m) || m == Meadow); on (levers[2].b, is84 (m) || m == Meadow); on (levers[3].b, is84 (m)); on (*power.buttons[1], m != Meadow);
    for (int i = 1; i < 3; ++i) { const bool lit = m == Meadow ? i == 2 && value ("power") > 0 : value ("power") == i; if (power.buttons[i]->getToggleState() != lit) power.buttons[i]->setToggleState (lit, juce::dontSendNotification); }       // the Meadow always plays all four
}

void BumblebeeEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; cover = {}; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    racer.setBounds (box (0, 0, Racer::W, Racer::H)); const float keyX[] = { 54, 154, 282, 382, 510 }, keyW[] = { 98, 98, 98, 98, 108 }; for (int i = 0; i < 5; ++i) amps.buttons[i]->setBounds (box (keyX[i], 272, keyW[i], 28)); for (int i = 0; i < 3; ++i) power.buttons[i]->setBounds (box (686.0f + 87.0f * (float) i, 272, 85, 28));
    presets->setBounds (box (486, 652, 318, 30)); for (int i = 0; i < 3; ++i) kicks.buttons[i]->setBounds (box (138.0f + 52.0f * (float) i, 652, 51, 30));
    for (size_t i = 0; i < 4; ++i) levers[i].b.setBounds (box (52.0f + 71.0f * (float) i, 482, 69, 110));
    for (auto& d : dials) { const float top = d.y - d.r; d.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (84), px (19)); d.s.setBounds (px (d.x - juce::jmax (d.r, 32.0f)), px (top), px (juce::jmax (d.r, 32.0f) * 2), px (d.r * 2 + 19)); d.name.setBounds (box (d.x - 60, top - 22, 120, 21)); }
}

void BumblebeeEditor::paint (juce::Graphics& g)
{
    if (cover.isNull())                                                         // the painted panel, fitted once for each window size
    {
        cover = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true); juce::Graphics q (cover); q.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        q.drawImage (art.getWidth() > getWidth() * 3 / 2 ? art.rescaled (getWidth(), getHeight(), juce::Graphics::highResamplingQuality) : art, getLocalBounds().toFloat()); q.addTransform (juce::AffineTransform::scale (scale));
        using R = juce::Rectangle<float>; q.setColour (honey); q.setFont (deco (17)); for (auto [t, x, w] : { std::tuple<const char*, float, float> { "Hive '84", 44.0f, 218.0f }, { "Hive '97", 272.0f, 218.0f }, { "Meadow '76", 500.0f, 128.0f }, { "Power tubes", 676.0f, 280.0f } }) q.drawText (t, R (x, 250, w, 20), juce::Justification::centred, false);
        q.setFont (deco (15)); q.drawText ("After the drive: Hive '97", R (352, 478, 298, 18), juce::Justification::centred, false); q.drawText ("Filters: Meadow '76", R (660, 478, 296, 18), juce::Justification::centred, false);
        q.setColour (ink); q.setFont (sansBold (16.5f)); q.drawText ("Kick", R (138, 626, 155, 20), juce::Justification::centred, false); q.drawText ("Presets", R (486, 626, 318, 20), juce::Justification::centred, false);
        q.fillPath (emblem, emblem.getTransformToScaleToFit ({ 826, 638, 32, 54 }, true)); q.setFont (deco (16)); q.drawText ("Umberfield", R (862, 646, 96, 20), juce::Justification::centredLeft, false); q.setFont (sans (14)); q.drawText ("Audio", R (862, 663, 60, 16), juce::Justification::centredLeft, false);
    }
    g.drawImageAt (cover, 0, 0);
}
