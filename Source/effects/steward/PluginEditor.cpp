#include "PluginEditor.h"

using namespace steward::colour;

//==============================================================================
namespace
{
    constexpr float halfAngle = 36.0f * juce::MathConstants<float>::pi / 180.0f;
    constexpr float frame = 6.0f;

    struct Dial      // where the needle turns: well below the window, like the long needle of a real VU meter
    {
        explicit Dial (juce::Rectangle<float> f) : length (f.getWidth() * 0.84f), pivot (f.getCentreX(), f.getY() + 27.0f + length) {}
        steward::P at (float frac, float r) const { return steward::turned (pivot, angle (frac), r); }
        static float angle (float frac) { return halfAngle * (2.0f * frac - 1.0f); }
        float length;
        steward::P pivot;
    };
}

void VuFace::paintDial (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat(), face = all.reduced (frame);
    g.setColour (ink);   g.fillRect (all);
    g.setColour (ivory); g.fillRoundedRectangle (face, 3.0f);
    g.setColour (ink);   g.drawRoundedRectangle (face.reduced (3.5f), 2.0f, 0.9f);

    const Dial d (face);
    const float rArc = d.length * 0.93f, zero = fracForVu (0.0f);
    auto arc = [&] (float a, float b, float r, float w)
    {
        juce::Path p;
        p.addCentredArc (d.pivot.x, d.pivot.y, r, r, 0.0f, Dial::angle (a), Dial::angle (b), true);
        g.strokePath (p, juce::PathStrokeType (w));
    };
    arc (fracForVu (-20.0f), zero, rArc, 2.2f);
    g.setColour (hot);
    arc (zero, 1.0f, rArc + 1.5f, 6.5f);

    for (float v = -20.0f; v <= 3.01f; v += 1.0f)   // minor ticks
    {
        if (v < -10.0f && std::fmod (std::abs (v), 5.0f) > 0.01f) continue;
        const float fr = fracForVu (v);
        g.setColour (v > 0 ? hot : ink);
        g.drawLine (juce::Line<float> (d.at (fr, rArc), d.at (fr, rArc - 6.0f)), 1.2f);
    }
    g.setFont (fonts->labelFont (17.0f));
    for (int v : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
    {
        const float fr = fracForVu ((float) v);
        g.setColour (v > 0 ? hot : ink);
        g.drawLine (juce::Line<float> (d.at (fr, rArc + 1.0f), d.at (fr, rArc - 11.0f)), 2.4f);
        g.drawText (v > 0 ? "+" + juce::String (v) : juce::String (v),
                    juce::Rectangle<float> (30.0f, 18.0f).withCentre (d.at (fr, rArc - 21.0f)), juce::Justification::centred, false);
    }

    g.setColour (ink);
    g.setFont (fonts->titleFont (27.0f));
    g.drawText ("VU", face.withTrimmedTop (face.getHeight() * 0.56f).withHeight (32.0f), juce::Justification::centred, false);
    g.setFont (fonts->titleFont (16.0f));
    g.drawText (name, face.reduced (12.0f, 9.0f).removeFromBottom (18.0f), juce::Justification::bottomLeft, false);
}

void VuFace::paint (juce::Graphics& g)
{
    dial.paint (g, getWidth(), getHeight(), [this] (juce::Graphics& ig) { paintDial (ig); });

    const auto face = getLocalBounds().toFloat().reduced (frame);
    const Dial d (face);
    g.reduceClipRegion (face.toNearestInt());

    // needle (overshoot allowed slightly past full scale, like a real movement)
    const float nf = juce::jlimit (-0.01f, 1.04f, fracForVu (vu) * (vu <= -20.0f ? (vu + 40.0f) / 20.0f : 1.0f));
    const auto tip = d.at (nf, d.length * 0.985f), shoulder = d.at (nf, d.length * 0.80f);
    g.setColour (ink.withAlpha (0.22f));
    g.drawLine (juce::Line<float> (d.pivot.translated (3.5f, 2.0f), tip.translated (3.5f, 2.0f)), 2.4f);
    g.setColour (ink);
    g.drawLine (juce::Line<float> (d.pivot, shoulder), 3.4f);
    g.drawLine (juce::Line<float> (shoulder, tip), 1.9f);
}

//==============================================================================
void GainBar::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (ink);   g.fillRect (b);
    g.setColour (ivory); g.fillRect (b.reduced (2.5f));

    auto in = b.reduced (16.0f, 2.5f);
    const auto numbers = in.removeFromBottom (13.0f);
    const float mid = in.getCentreX(), half = in.getWidth() * 0.5f, full = juce::jmax (1.0f, maxDb);

    // the gain: yellow when it lifts the level, brown when it brings it down
    const float x = mid + juce::jlimit (-1.0f, 1.0f, gain / full) * half;
    g.setColour (gain >= 0.0f ? light : wood);
    g.fillRect (juce::Rectangle<float> (juce::jmin (mid, x), in.getY(), std::abs (x - mid), in.getHeight()));

    g.setColour (ink);
    g.setFont (fonts->labelFont (12.5f));
    for (int i = -8; i <= 8; ++i)
    {
        const float t = (float) i / 8.0f, tx = mid + t * half;
        const bool named = i % 4 == 0;
        g.fillRect (juce::Rectangle<float> (named ? 1.8f : 1.0f, named ? 5.0f : 3.0f).withPosition (tx - (named ? 0.9f : 0.5f), numbers.getY() - (named ? 5.0f : 3.0f)));
        if (named)
        {
            const float v = std::abs (t) * full;
            const auto text = (i > 0 ? "+" : i < 0 ? "-" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1);
            g.drawText (text, juce::Rectangle<float> (34.0f, 12.0f).withCentre ({ tx, numbers.getCentreY() }), juce::Justification::centred, false);
        }
    }
    g.fillRect (juce::Rectangle<float> (in.getX() - 13.0f, numbers.getY(), in.getWidth() + 26.0f, 1.0f));
    g.fillRect (x - 1.4f, in.getY(), 2.8f, in.getHeight());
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
    content.setLookAndFeel (&look);   // so the controls have it as they are made
    auto& s = processor.apvts;

    content.addAndMakeVisible (inFace);
    content.addAndMakeVisible (outFace);
    content.addAndMakeVisible (gainBar);
    for (auto* b : { &active, &autoLevel, &limiter }) content.addAndMakeVisible (*b);
    aActive  = std::make_unique<BA> (s, "active",  active);
    aAuto    = std::make_unique<BA> (s, "auto",    autoLevel);
    aLimiter = std::make_unique<BA> (s, "limiter", limiter);

    refL.setText ("0 VU =", juce::dontSendNotification);
    refL.setFont (look.fonts->titleFont (15.5f));
    refL.setJustificationType (juce::Justification::centredRight);
    content.addAndMakeVisible (refL);
    refBox.addItemList ({ "-24 dBFS", "-20 dBFS", "-18 dBFS", "-16 dBFS", "-14 dBFS" }, 1);
    content.addAndMakeVisible (refBox);
    aRef = std::make_unique<CA> (s, "ref", refBox);

    setupKnob (target,  targetL,  "Target",  " VU", false);
    setupKnob (speed,   speedL,   "Speed",   "",    true);
    setupKnob (range,   rangeL,   "Range",   " dB", false);
    setupKnob (manual,  manualL,  "Manual",  " dB", false);
    setupKnob (ceiling, ceilingL, "Ceiling", " dB", false);
    setupKnob (gate,    gateL,    "Gate",    " LUFS", false);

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

    setOpaque (true);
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
    content.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void TheStewardEditor::setupKnob (juce::Slider& sl, juce::Label& lb, const juce::String& name,
                                  const juce::String& suffix, bool)
{
    content.addAndMakeVisible (sl);   // first, so its value box is made with our colours
    sl.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    sl.setTextValueSuffix (suffix);

    lb.setText (name, juce::dontSendNotification);
    lb.setJustificationType (juce::Justification::centred);
    lb.setFont (look.fonts->titleFont (17.0f));
    content.addAndMakeVisible (lb);
}

void TheStewardEditor::timerCallback()
{
    inFace.setVu (processor.inVu.load());
    outFace.setVu (processor.outVu.load());
    const float gain = processor.gainDb.load(), limited = processor.limiterDb.load(), loud = processor.loudness.load();
    const bool hold = processor.holding.load() > 0.5f && autoLevel.getToggleState() && active.getToggleState();
    gainBar.setGain (gain, (float) range.getValue() > 0 && autoLevel.getToggleState() ? (float) range.getValue() : 24.0f);

    // redraw the readings only when what they show has changed
    const auto tenth = [] (float v) { return juce::roundToInt (v * 10.0f); };
    const auto toWindow = juce::AffineTransform::scale ((float) getWidth() / (float) baseW);
    const bool newGain = tenth (gain) != tenth (gainNow);
    const bool newLamps = hold != holdOn || (limited > 0.2f) != (limitDb > 0.2f) || tenth (loud) != tenth (loudNow);
    gainNow = gain; limitDb = limited; loudNow = loud; holdOn = hold;
    if (newGain)  repaint (gainRow.withWidth (84).transformedBy (toWindow));
    if (newLamps) repaint (ledRow.expanded (4, 0).transformedBy (toWindow));
}

void TheStewardEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    scene.paint (g, baseW, baseH, [this] (juce::Graphics& ig)
    {
        steward::drawScene (ig, *look.fonts, juce::Rectangle<int> (cabX, cabY, cabW, cabH).toFloat(), (float) baseW, (float) baseH);
        ig.setColour (ink);
        ig.setFont (look.fonts->titleFont (15.5f));
        ig.drawText ("Gain Ride", gainRow.withWidth (84).withHeight (18), juce::Justification::centredLeft, false);
        ig.fillRect (gainRow.getX(), gainRow.getBottom() + 41, gainRow.getWidth(), 1);
    });

    auto lamp = [&] (juce::Rectangle<int> r, const juce::String& text, bool on, juce::Colour c)
    {
        steward::drawLamp (g, { (float) r.getX() + 12.0f, (float) r.getCentreY() }, 7.5f, on, c);
        g.setColour (ink);
        g.setFont (look.fonts->titleFont (15.0f));
        g.drawText (text, r.withTrimmedLeft (25), juce::Justification::centredLeft, false);
    };
    auto r = ledRow;
    lamp (r.removeFromLeft (70), "Hold",  holdOn, light);
    lamp (r.removeFromLeft (74), "Limit", limitDb > 0.2f, hot);

    g.setColour (ink);
    g.setFont (look.fonts->labelFont (17.0f));
    g.drawText ((gainNow >= 0.0f ? "+" : "") + juce::String (gainNow, 1) + " dB", gainRow.withWidth (84).withTrimmedTop (18), juce::Justification::centredLeft, false);
    g.drawText (loudNow > -90.0f ? juce::String (loudNow, 1) + " LUFS" : juce::String ("-- LUFS"), r, juce::Justification::centredRight, false);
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
    presets->setBounds (300, 12, 380, 28);

    auto area = juce::Rectangle<int> (cabX, cabY, cabW, cabH).reduced (20, 0).withTrimmedTop (16);

    auto meters = area.removeFromTop (168);
    inFace.setBounds (meters.removeFromLeft ((meters.getWidth() - 16) / 2));
    meters.removeFromLeft (16);
    outFace.setBounds (meters);
    area.removeFromTop (10);

    gainRow = area.removeFromTop (36);
    auto row = gainRow;
    row.removeFromLeft (84);
    ledRow = row.removeFromRight (222);
    row.removeFromRight (8);
    gainBar.setBounds (row);
    area.removeFromTop (7);

    auto toggles = area.removeFromTop (28);
    active.setBounds (toggles.removeFromLeft (80));
    autoLevel.setBounds (toggles.removeFromLeft (124));
    limiter.setBounds (toggles.removeFromLeft (96));
    refBox.setBounds (toggles.removeFromRight (116));
    refL.setBounds (toggles.removeFromRight (76));
    area.removeFromTop (12);
    area.removeFromBottom (8);

    juce::Slider* sl[] { &target, &speed, &range, &manual, &ceiling, &gate };
    juce::Label*  lb[] { &targetL, &speedL, &rangeL, &manualL, &ceilingL, &gateL };
    const int w = area.getWidth() / 6;
    for (int k = 0; k < 6; ++k)
    {
        auto cell = area.removeFromLeft (w);
        lb[k]->setBounds (cell.removeFromTop (20));
        sl[k]->setBounds (cell);
    }
}
