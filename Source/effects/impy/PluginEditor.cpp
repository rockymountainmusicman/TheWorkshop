#include "PluginEditor.h"

namespace
{
// shading lines inside a shape, heavier towards the right
void hatch (juce::Graphics& g, const juce::Path& shape, float step, float from, float to)
{
    juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (shape); const auto b = shape.getBounds(); g.setColour (impylook::ink);
    for (float y = b.getY(); y < b.getBottom(); y += step)
    {
        juce::Path wedge; const float x0 = b.getX() + b.getWidth() * from, x1 = b.getX() + b.getWidth() * to, t = step * 0.62f;
        wedge.addTriangle (x0, y + t * 0.5f, x1, y, x1, y + t); g.fillPath (wedge);
    }
}
}

void Tower::timerCallback()
{
    const float s = proc.swing.exchange (0.0f), goal = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (s, -48.0f) / 40.0f);
    const float before = height, ringBefore = ring;
    if (goal >= height) { height += (goal - height) * 0.75f; fall = 0.0f; } else { fall += 0.0022f; height = juce::jmax (goal, height - fall); }
    if (s > 0.97f) { if (ring < 0.3f) phase = 0.0f; ring = 1.0f; } else ring *= 0.9f;
    if (ring < 0.02f) ring = 0.0f;
    phase += 1.9f;
    if (std::abs (before - height) > 1.0e-4f || ring > 0.0f || ringBefore > 0.0f) repaint();
}

void Tower::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight(), u = w / 300.0f, cx = w * 0.5f; using R = juce::Rectangle<float>;
    g.setColour (impylook::mist); g.fillAll();
    g.setColour (impylook::ink.withAlpha (0.28f)); for (float x = 5 * u; x < w; x += 7 * u) g.drawLine (x, 0, x + std::sin (x) * u, h - 64 * u, 0.9f * u);   // sky
    const float ground = h - 64 * u; g.setColour (impylook::wood.darker (0.35f)); g.fillRect (0.0f, ground, w, h - ground);
    g.setColour (impylook::ink); g.fillRect (0.0f, ground, w, 3 * u); for (int i = 1; i < 7; ++i) g.fillRect (0.0f, ground + (float) (i * i) * 1.7f * u + 3 * u, w, 1.3f * u);

    const float top = 92 * u, bottom = ground - 34 * u, bw = 78 * u;                                     // the tower
    juce::Path base; base.addQuadrilateral (cx - 62 * u, ground + 14 * u, cx - 46 * u, bottom, cx + 46 * u, bottom, cx + 62 * u, ground + 14 * u);
    g.setColour (impylook::spark); g.fillPath (base); hatch (g, base, 4 * u, 0.45f, 1.0f); g.setColour (impylook::ink); g.strokePath (base, juce::PathStrokeType (3 * u));
    juce::Path board; board.addRectangle (cx - bw / 2, top, bw, bottom - top);
    g.setColour (impylook::pale); g.fillPath (board); hatch (g, board, 4 * u, 0.7f, 1.0f); g.setColour (impylook::ink); g.strokePath (board, juce::PathStrokeType (3 * u));

    const float y0 = bottom - 16 * u, y1 = top + 14 * u;
    static const char* names[] = { "HUM", "BREEZE", "WARM", "STOUT", "MIGHTY" };
    for (int i = 0; i <= 20; ++i)
    {
        const float y = y0 + (y1 - y0) * (float) i / 20.0f, len = (i % 4 == 0 ? 15.0f : 8.0f) * u; g.setColour (impylook::ink);
        g.fillRect (cx - bw / 2, y - u, len, 2 * u); g.fillRect (cx + bw / 2 - len, y - u, len, 2 * u);
    }
    g.setFont (impylook::serif (17 * u));
    for (int i = 0; i < 5; ++i)
    {
        const float y = y0 + (y1 - y0) * ((float) i + 0.5f) / 5.0f; const bool lit = height > (float) i / 5.0f + 0.02f;
        const auto plate = i % 2 ? R (cx + bw / 2 + 6 * u, y - 12 * u, 88 * u, 24 * u) : R (cx - bw / 2 - 94 * u, y - 12 * u, 88 * u, 24 * u);
        g.setColour (lit ? impylook::brass : impylook::pale); g.fillRect (plate); g.setColour (impylook::ink); g.drawRect (plate, 1.6f * u); g.drawText (names[i], plate, juce::Justification::centred);
    }
    g.setColour (impylook::ink); g.fillRect (cx - 7 * u, y1 - 14 * u, 14 * u, y0 - y1 + 24 * u);              // the slot
    const float py = y0 + (y1 - 6 * u - y0) * height; const R puck (cx - 19 * u, py - 9 * u, 38 * u, 18 * u);
    g.setColour (impylook::spark); g.fillRoundedRectangle (puck, 4 * u); g.setColour (impylook::ink); g.drawRoundedRectangle (puck, 4 * u, 2.4f * u); g.fillRect (cx + 6 * u, py - 5 * u, 10 * u, 2 * u); g.fillRect (cx + 6 * u, py - u, 10 * u, 2 * u); g.fillRect (cx + 6 * u, py + 3 * u, 10 * u, 2 * u);

    {   // the bell
        juce::Graphics::ScopedSaveState save (g); const float by = 78 * u;
        g.addTransform (juce::AffineTransform::rotation (ring * 0.16f * std::sin (phase), cx, by - 58 * u));
        juce::Path bell; bell.startNewSubPath (cx - 45 * u, by); bell.cubicTo (cx - 30 * u, by - 12 * u, cx - 34 * u, by - 50 * u, cx, by - 52 * u); bell.cubicTo (cx + 34 * u, by - 50 * u, cx + 30 * u, by - 12 * u, cx + 45 * u, by); bell.closeSubPath();
        g.setColour (impylook::ink); g.fillEllipse (cx - 9 * u, by - 7 * u, 18 * u, 18 * u); g.fillEllipse (cx - 8 * u, by - 64 * u, 16 * u, 16 * u);
        g.setColour (impylook::brass.interpolatedWith (juce::Colour (0xfffff0b8), ring * 0.8f)); g.fillPath (bell); hatch (g, bell, 4 * u, 0.4f, 1.0f); g.setColour (impylook::ink); g.strokePath (bell, juce::PathStrokeType (3 * u));
    }
    if (ring > 0.05f) for (int i = 0; i < 10; ++i)
    {
        const float a = juce::MathConstants<float>::pi * (-0.62f + 1.24f * (float) i / 9.0f); const juce::Point<float> c (cx, 50 * u);
        g.setColour (impylook::spark.withAlpha (juce::jmin (1.0f, ring * 1.3f))); g.drawLine ({ c.getPointOnCircumference (58 * u, a), c.getPointOnCircumference ((64 + 22 * ring) * u, a) }, 3.2f * u);
    }
}

ImpyEditor::ImpyEditor (ImpyProcessor& p) : AudioProcessorEditor (p), tower (p), proc (p)
{
    setLookAndFeel (&lnf); addAndMakeVisible (tower);
    presets = std::make_unique<ufx::PresetBar> (proc, "Impy", ImpyProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); }); addAndMakeVisible (*presets);
    auto& v = proc.apvts;
    boost.setTitle ("Boost"); boost.setTooltip ("How hard you swing. This is the original's one knob: from no boost to about 37 dB"); addAndMakeVisible (boost);
    boostA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (v, "boost", boost); boost.setDoubleClickReturnValue (true, 60.0);
    input.setTitle ("Input"); input.setTooltip ("How much of the guitar goes into the transistor. Turn it down for a cleaner, quieter boost, or up to push it harder"); addAndMakeVisible (input);
    inputA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (v, "input", input); input.setDoubleClickReturnValue (true, 0.0);
    output.setTitle ("Output"); output.setTooltip ("Output level"); addAndMakeVisible (output);
    outputA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (v, "output", output); output.setDoubleClickReturnValue (true, -13.0);
    wire.setClickingTogglesState (true); wire.setTooltip ("Take the knob out and wire the transistor straight to ground: full gain, all the time"); addAndMakeVisible (wire);
    wireA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (v, "wire", wire);
    match.setClickingTogglesState (true); match.setTooltip ("On: louder settings are turned back down, so you hear the tone and not the volume. Off: you hear the boost. Turn Output up to send all of it into the amp or pedal after this"); addAndMakeVisible (match);
    matchA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (v, "match", match);
    pickup.addItemList ({ "Off", "Single coil", "Humbucker" }, 1); pickup.setTooltip ("For a guitar recorded straight into an interface: what this pedal's input does to your pickups. More boost loads them down and takes off some top"); addAndMakeVisible (pickup);
    pickupA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (v, "pickup", pickup);
    for (auto [l, t] : { std::pair<juce::Label*, const char*> { &inputL, "Input" }, { &outputL, "Output" }, { &pickupL, "Pickup loading" } }) { l->setText (t, juce::dontSendNotification); l->setJustificationType (juce::Justification::centred); addAndMakeVisible (*l); }
    timerCallback(); startTimerHz (15);
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) v.state.getProperty ("width", baseW));
    setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

ImpyEditor::~ImpyEditor() { setLookAndFeel (nullptr); }

void ImpyEditor::timerCallback()
{
    const bool hw = wire.getToggleState(); const auto b = striker::bias (hw ? 0.0 : striker::knobOhms (boost.getValue() * 0.01));
    boost.setEnabled (! hw); boost.setAlpha (hw ? 0.35f : 1.0f);
    const juce::String a = juce::String (std::abs (b.gain) < 1.005 ? 0.0 : juce::Decibels::gainToDecibels (b.gain), 1) + " dB";
    const juce::String o = b.inputOhms > 1.0e6 ? juce::String (b.inputOhms / 1.0e6, 1) + " megohms" : juce::String (juce::roundToInt (b.inputOhms / 1000.0)) + " kilohms";
    if (a != gainText || o != ohmText) { gainText = a; ohmText = o; repaint(); }
}

void ImpyEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale; proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    tower.setBounds (0, px (64), px (300), getHeight() - px (64));
    presets->setBounds (px (400), px (17), px (404), px (30));
    boost.setBounds (px (445), px (84), px (230), px (230));
    wire.setBounds (px (475), px (386), px (170), px (38));
    pickupL.setBounds (px (475), px (462), px (170), px (20)); pickup.setBounds (px (475), px (488), px (170), px (32));
    match.setBounds (px (475), px (538), px (170), px (32));
    inputL.setBounds (px (324), px (462), px (140), px (20)); input.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (90), px (20)); input.setBounds (px (324), px (482), px (140), px (102));
    outputL.setBounds (px (656), px (462), px (140), px (20)); output.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (90), px (20)); output.setBounds (px (656), px (482), px (140), px (102));
}

void ImpyEditor::paint (juce::Graphics& g)
{
    g.fillAll (impylook::pale); g.setColour (impylook::mist); g.fillRect (0, 0, getWidth(), px (64)); g.setColour (impylook::ink);
    g.setFont (impylook::serif (38 * scale)); g.drawSingleLineText ("Impy", px (18), px (43));
    g.setFont (impylook::sans (16 * scale)); g.drawSingleLineText ("One-knob booster", px (112), px (43));
    const float w = 1.5f * scale; g.fillRect (0.0f, 64 * scale - w, (float) getWidth(), w); g.fillRect (300 * scale, 64 * scale, w, (float) getHeight()); g.fillRect (300 * scale, 446 * scale, (float) getWidth(), scale);
    const juce::Rectangle<int> area (px (300), 0, px (520), px (30));
    g.setFont (impylook::serif (27 * scale)); g.drawText ("Boost  " + gainText, area.withY (px (316)), juce::Justification::centred);
    g.setFont (impylook::sans (15.5f * scale)); g.drawText ("Your guitar sees " + ohmText, area.withY (px (346)), juce::Justification::centred);
}
