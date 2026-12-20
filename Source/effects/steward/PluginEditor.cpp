#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xff3fc1a5 };
    const juce::Colour paper  { 0xfff1e6c4 };   // warm meter face
    const juce::Colour ink    { 0xff2a2620 };
    const juce::Colour red    { 0xffc0392b };
}

//==============================================================================
void VuFace::paint (juce::Graphics& g)
{
    auto f = getLocalBounds().toFloat().reduced (2.0f);

    // housing and face
    g.setColour (juce::Colour (0xff0b0b0d));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
    g.setGradientFill (juce::ColourGradient (paper.brighter (0.15f), f.getCentreX(), f.getY(),
                                             paper.darker (0.25f), f.getCentreX(), f.getBottom(), false));
    g.fillRoundedRectangle (f.reduced (4.0f), 7.0f);

    auto face = f.reduced (4.0f);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (face.toNearestInt());

    const float halfAngle = juce::degreesToRadians (36.0f);
    const float L = face.getWidth() * 0.84f;
    const juce::Point<float> pivot (face.getCentreX(), face.getY() + 34.0f + L);

    auto pointAt = [&] (float frac, float radius)
    {
        const float a = -halfAngle + 2.0f * halfAngle * frac;
        return juce::Point<float> (pivot.x + radius * std::sin (a), pivot.y - radius * std::cos (a));
    };

    // arc, with the red zone from 0 to +3 VU
    const float rArc = L * 0.93f;
    const float f0 = fracForVu (-20.0f), fz = fracForVu (0.0f), f3 = fracForVu (3.0f);
    auto arc = [&] (float fa, float fb, juce::Colour c, float w)
    {
        juce::Path p;
        const float a0 = -halfAngle + 2.0f * halfAngle * fa, a1 = -halfAngle + 2.0f * halfAngle * fb;
        p.addCentredArc (pivot.x, pivot.y, rArc, rArc, 0.0f, a0, a1, true);
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (w));
    };
    arc (f0, fz, ink, 1.6f);
    arc (fz, f3, red, 5.0f);

    // ticks and numbers
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    const int majors[] = { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 };
    for (int v : majors)
    {
        const float fr = fracForVu ((float) v);
        g.setColour (v > 0 ? red : ink);
        g.drawLine (juce::Line<float> (pointAt (fr, rArc), pointAt (fr, rArc - 11.0f)), 1.8f);
        const auto tp = pointAt (fr, rArc - 24.0f);
        g.drawText (v > 0 ? "+" + juce::String (v) : juce::String (v),
                    juce::Rectangle<float> (28.0f, 16.0f).withCentre (tp), juce::Justification::centred);
    }
    for (float v = -20.0f; v <= 3.01f; v += 1.0f)   // minor ticks
    {
        if (v < -10.0f && std::fmod (std::abs (v), 5.0f) > 0.01f) continue;
        g.setColour (v > 0 ? red : ink);
        g.drawLine (juce::Line<float> (pointAt (fracForVu (v), rArc), pointAt (fracForVu (v), rArc - 5.0f)), 1.0f);
    }

    g.setColour (ink.withAlpha (0.85f));
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("VU", face.withTrimmedTop (face.getHeight() * 0.50f).withHeight (30.0f), juce::Justification::centred);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (name, face.reduced (10.0f).removeFromBottom (16.0f), juce::Justification::bottomLeft);

    // needle (overshoot allowed slightly past full scale, like a real movement)
    const float nf = juce::jlimit (-0.01f, 1.04f, fracForVu (vu) * (vu <= -20.0f ? (vu + 40.0f) / 20.0f : 1.0f));
    const auto tip = pointAt (nf, L * 1.02f);
    g.setColour (juce::Colour (0x40000000));
    g.drawLine (juce::Line<float> (pivot.translated (2.0f, 2.0f), tip.translated (2.0f, 2.0f)), 2.2f);
    g.setColour (juce::Colour (0xff111111));
    g.drawLine (juce::Line<float> (pivot, tip), 1.8f);
}

//==============================================================================
void GainBar::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff17171a));
    g.fillRoundedRectangle (b, 5.0f);
    auto bar = b.reduced (6.0f, 8.0f);

    g.setColour (juce::Colour (0x30ffffff));
    g.drawLine (bar.getCentreX(), bar.getY() - 3.0f, bar.getCentreX(), bar.getBottom() + 3.0f, 1.5f);

    g.setFont (juce::FontOptions (11.0f));
    for (float t : { -1.0f, -0.5f, 0.5f, 1.0f })
    {
        const float x = bar.getCentreX() + t * bar.getWidth() * 0.5f;
        g.setColour (juce::Colour (0x28ffffff));
        g.drawLine (x, bar.getY(), x, bar.getBottom(), 1.0f);
    }

    const float frac = juce::jlimit (-1.0f, 1.0f, gain / juce::jmax (1.0f, maxDb));
    const float x1 = bar.getCentreX(), x2 = bar.getCentreX() + frac * bar.getWidth() * 0.5f;
    g.setColour (gain >= 0.0f ? accent : juce::Colour (0xffe0a030));
    g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (x1, x2), bar.getY(), std::abs (x2 - x1), bar.getHeight()), 3.0f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ((gain >= 0.0f ? "+" : "") + juce::String (gain, 1) + " dB", b.toNearestInt(), juce::Justification::centred);
}

//==============================================================================
static void tenScale (juce::Slider& sl)
{
    sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
    sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
    sl.updateText();
}

TheStewardEditor::TheStewardEditor (TheStewardProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    auto& s = processor.apvts;

    content.addAndMakeVisible (inFace);
    content.addAndMakeVisible (outFace);
    content.addAndMakeVisible (gainBar);
    for (auto* b : { &active, &autoLevel, &limiter }) content.addAndMakeVisible (*b);
    aActive  = std::make_unique<BA> (s, "active",  active);
    aAuto    = std::make_unique<BA> (s, "auto",    autoLevel);
    aLimiter = std::make_unique<BA> (s, "limiter", limiter);

    refL.setText ("0 VU =", juce::dontSendNotification);
    refL.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    refL.setJustificationType (juce::Justification::centredRight);
    content.addAndMakeVisible (refL);
    refBox.addItemList ({ "-24 dBFS", "-20 dBFS", "-18 dBFS", "-16 dBFS", "-14 dBFS" }, 1);
    content.addAndMakeVisible (refBox);
    aRef = std::make_unique<CA> (s, "ref", refBox);

    setupKnob (target,  targetL,  "TARGET",  " VU", false);
    setupKnob (speed,   speedL,   "SPEED",   "",    true);
    setupKnob (range,   rangeL,   "RANGE",   " dB", false);
    setupKnob (manual,  manualL,  "MANUAL",  " dB", false);
    setupKnob (ceiling, ceilingL, "CEILING", " dB", false);
    setupKnob (gate,    gateL,    "GATE",    " LUFS", false);

    aTarget  = std::make_unique<SA> (s, "target",  target);
    aSpeed   = std::make_unique<SA> (s, "speed",   speed);
    aRange   = std::make_unique<SA> (s, "range",   range);
    aManual  = std::make_unique<SA> (s, "manual",  manual);
    aCeiling = std::make_unique<SA> (s, "ceiling", ceiling);
    aGate    = std::make_unique<SA> (s, "gate",    gate);
    tenScale (speed);   // after the attachment, which replaces the text functions

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        presets = std::make_unique<ufx::PresetBar> (processor, "The Steward", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (60);
}

TheStewardEditor::~TheStewardEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TheStewardEditor::setupKnob (juce::Slider& sl, juce::Label& lb, const juce::String& name,
                                  const juce::String& suffix, bool)
{
    sl.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    sl.setTextValueSuffix (suffix);
    content.addAndMakeVisible (sl);

    lb.setText (name, juce::dontSendNotification);
    lb.setJustificationType (juce::Justification::centred);
    lb.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (lb);
}

void TheStewardEditor::timerCallback()
{
    inFace.setVu (processor.inVu.load());
    outFace.setVu (processor.outVu.load());
    gainNow = processor.gainDb.load();
    gainBar.setGain (gainNow, (float) range.getValue() > 0 && autoLevel.getToggleState()
                                  ? (float) range.getValue() : 24.0f);
    limitDb = processor.limiterDb.load();
    holdOn = processor.holding.load() > 0.5f && autoLevel.getToggleState() && active.getToggleState();
    loudNow = processor.loudness.load();
    repaint (ledRow.transformedBy (juce::AffineTransform::scale ((float) getWidth() / (float) baseW)));
}

void TheStewardEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1d1f), 0.0f, 0.0f,
                                             juce::Colour (0xff0b0c0d), 0.0f, (float) baseH, false));
    g.fillAll();

    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("THE STEWARD", juce::Rectangle<int> (20, 20, 300, 44), juce::Justification::centredLeft);

    // gain-ride row captions and LEDs
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("GAIN RIDE", gainRow.withWidth (80), juce::Justification::centredLeft);

    auto led = [&] (juce::Rectangle<int> r, const juce::String& text, bool on, juce::Colour c)
    {
        auto dot = r.removeFromLeft (16).toFloat().withSizeKeepingCentre (12.0f, 12.0f);
        g.setColour (on ? c : c.withAlpha (0.18f));
        g.fillEllipse (dot);
        if (on) { g.setColour (c.withAlpha (0.25f)); g.fillEllipse (dot.expanded (4.0f)); }
        g.setColour (on ? juce::Colours::white : juce::Colours::grey);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (text, r.withTrimmedLeft (4), juce::Justification::centredLeft);
    };
    auto r = ledRow;
    led (r.removeFromLeft (70), "HOLD",  holdOn, juce::Colour (0xffe0a030));
    led (r.removeFromLeft (80), "LIMIT", limitDb > 0.2f, red);

    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (loudNow > -90.0f ? juce::String (loudNow, 1) + " LUFS" : juce::String ("-- LUFS"),
                r.removeFromRight (92), juce::Justification::centredRight);
}

void TheStewardEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void TheStewardEditor::layout()
{
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    auto header = area.removeFromTop (44);
    presets->setBounds (header.removeFromRight (380).withSizeKeepingCentre (380, 28));
    area.removeFromTop (8);

    auto meters = area.removeFromTop (190);
    inFace.setBounds (meters.removeFromLeft ((meters.getWidth() - 20) / 2));
    meters.removeFromLeft (20);
    outFace.setBounds (meters);
    area.removeFromTop (10);

    gainRow = area.removeFromTop (30);
    auto row = gainRow;
    row.removeFromLeft (84);
    ledRow = row.removeFromRight (260);
    gainBar.setBounds (row.reduced (0, 1));
    area.removeFromTop (8);

    auto toggles = area.removeFromTop (30);
    active.setBounds (toggles.removeFromLeft (80));
    autoLevel.setBounds (toggles.removeFromLeft (120));
    limiter.setBounds (toggles.removeFromLeft (100));
    refBox.setBounds (toggles.removeFromRight (110).reduced (0, 1));
    refL.setBounds (toggles.removeFromRight (70));
    area.removeFromTop (6);

    const int w = area.getWidth() / 6;
    juce::Slider* sl[] { &target, &speed, &range, &manual, &ceiling, &gate };
    juce::Label*  lb[] { &targetL, &speedL, &rangeL, &manualL, &ceilingL, &gateL };
    for (int k = 0; k < 6; ++k)
    {
        auto cell = area.removeFromLeft (w);
        lb[k]->setBounds (cell.removeFromTop (18));
        sl[k]->setBounds (cell);
    }
}
