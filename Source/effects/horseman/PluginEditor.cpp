#include "PluginEditor.h"
#include "HorsemanArt.h"

namespace
{
    const juce::Colour ink { 0xff33241a }, cream { 0xffefe3c4 }, brass { 0xffe3b24c }, rust { 0xffa8452e };
    const char* const diodeIds[] { "diodea", "diodeb" };

    void tenScale (juce::Slider& sl)
    {
        sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
        sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
        sl.updateText();
    }
}

// ------------------------------------------------------------------ look
UnicornLook::UnicornLook()
    : print::Look ({ ink, cream, ink, juce::Colour (0xffe8783c) },
                   juce::Typeface::createSystemTypefaceFor (HorsemanArt::LimelightRegular_ttf, HorsemanArt::LimelightRegular_ttfSize),
                   juce::Typeface::createSystemTypefaceFor (HorsemanArt::BarlowCondensedSemiBold_ttf, HorsemanArt::BarlowCondensedSemiBold_ttfSize))
{
    markOn = ink;
    markOff = ink.withAlpha (0.32f);
}

// a fluted dark wood knob in three deco steps, with a brass pointer
void UnicornLook::drawKnob (juce::Graphics& g, print::P c, float r, float angle)
{
    auto disc = [&] (float q) { juce::Path p; p.addEllipse (c.x - q, c.y - q, q * 2.0f, q * 2.0f); return p; };

    g.setColour (ink.withAlpha (0.45f));
    g.fillPath (disc (r), juce::AffineTransform::translation (r * 0.07f, r * 0.12f));
    g.setColour (ink);
    g.fillPath (disc (r));
    g.setColour (brass);
    const int flutes = 40;
    for (int i = 0; i < flutes; ++i)                       // the light on the fluted edge: upper left
    {
        const float a = angle + juce::MathConstants<float>::twoPi * (float) i / (float) flutes;
        const float light = 0.5f + 0.5f * std::cos (a + 0.8f);
        print::cutLine (g, print::turned (c, a, r * 0.80f), print::turned (c, a, r * 0.98f), std::max (1.0f, r * 0.055f) * (0.25f + light));
    }
    const float step = r * 0.76f, cap = r * 0.52f;
    g.setColour (juce::Colour (0xff6b4226)); g.fillPath (disc (step));
    g.setColour (ink); print::hatchRound (g, disc (step), c, step, std::max (2.0f, r * 0.085f));
    g.strokePath (disc (step), juce::PathStrokeType (std::max (1.4f, r * 0.05f)));
    g.setColour (juce::Colour (0xff8a5a34)); g.fillPath (disc (cap));
    g.setColour (ink); print::hatchRound (g, disc (cap), c, cap, std::max (2.0f, r * 0.075f));
    g.strokePath (disc (cap), juce::PathStrokeType (std::max (1.2f, r * 0.04f)));

    // the pointer: a long tapered horn
    const auto tip = print::turned (c, angle, r * 0.97f), left = print::turned (c, angle - 1.2f, r * 0.13f), right = print::turned (c, angle + 1.2f, r * 0.13f);
    juce::Path horn;
    horn.startNewSubPath (tip); horn.lineTo (right); horn.quadraticTo (print::turned (c, angle, -r * 0.12f), left); horn.closeSubPath();
    g.setColour (ink); g.strokePath (horn, juce::PathStrokeType (std::max (2.4f, r * 0.09f), juce::PathStrokeType::mitered));
    g.setColour (cream); g.fillPath (horn);
}

// ------------------------------------------------------------------ the wave
ClippedWave::ClippedWave()
{
    setTooltip ("One wave at full drive after the diodes (solid), over the wave that went in (dotted). The output level is matched, so a taller wave here is not louder.");
}

void ClippedWave::show (int diodeA, int diodeB)
{
    if (diodeA != a || diodeB != b) { a = diodeA; b = diodeB; repaint(); }
}

void ClippedWave::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (2.0f);
    const auto& curve = gold::clipperBank().table[(size_t) gold::pairIndex (a, b)];
    const double drive = gold::parts::gainRailVolts;
    // volts to height on a square-root scale, so 0.3 V of germanium and 4 V of Zener both show
    auto yOf = [&] (double v) { return r.getCentreY() - (float) (std::copysign (std::sqrt (std::abs (v) / drive), v)) * r.getHeight() * 0.48f; };

    juce::Path in, out;
    const int n = 160;
    for (int i = 0; i <= n; ++i)
    {
        const float x = r.getX() + r.getWidth() * (float) i / (float) n;
        const double v = drive * std::sin (2.0 * gold::pi * 1.5 * i / n);
        const print::P pi (x, yOf (v)), po (x, yOf (curve.f (v)));
        if (i == 0) { in.startNewSubPath (pi); out.startNewSubPath (po); }
        else        { in.lineTo (pi); out.lineTo (po); }
    }

    juce::Path shade (out);
    shade.lineTo (r.getRight(), r.getCentreY());
    shade.lineTo (r.getX(), r.getCentreY());
    shade.closeSubPath();
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (shade);
        g.setColour (rust.withAlpha (0.85f));
        for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 4.5f)
            g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 1.3f);
    }
    g.setColour (ink.withAlpha (0.6f));
    g.drawHorizontalLine (juce::roundToInt (r.getCentreY()), r.getX(), r.getRight());
    juce::Path dotted;
    const float dash[] { 2.0f, 4.0f };
    juce::PathStrokeType (1.3f).createDashedStroke (dotted, in, dash, 2);
    g.fillPath (dotted);
    g.setColour (ink);
    g.strokePath (out, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved));
}

// ------------------------------------------------------------------ editor
TheHorsemanEditor::TheHorsemanEditor (TheHorsemanProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      panel (juce::ImageCache::getFromMemory (HorsemanArt::panel_jpg, HorsemanArt::panel_jpgSize))
{
    setLookAndFeel (&look);
    setOpaque (true);
    addAndMakeVisible (content);      // first, so every control gets the look as it is made
    auto& s = processor.apvts;

    active.setTitle ("On");
    content.addAndMakeVisible (active);
    aActive = std::make_unique<BA> (s, "active", active);

    setupKnob (gain,      gainL,      "Gain");
    setupKnob (treble,    trebleL,    "Treble");
    setupKnob (volume,    volumeL,    "Level");
    setupKnob (cleanFade, cleanFadeL, "Clean fade");
    setupKnob (clipFreq,  clipFreqL,  "Clip filter", " Hz");
    setupKnob (inTrim,    inTrimL,    "Input trim",  " dB");
    setupKnob (outTrim,   outTrimL,   "Output trim", " dB");
    for (auto* lb : { &gainL, &trebleL, &volumeL })
        lb->setFont (look.titleFont (21.0f));

    aGain   = std::make_unique<SA> (s, "gain",      gain);
    aVolume = std::make_unique<SA> (s, "volume",    volume);
    aTreble = std::make_unique<SA> (s, "treble",    treble);
    aFade   = std::make_unique<SA> (s, "cleanfade", cleanFade);
    aClip   = std::make_unique<SA> (s, "clipfreq",  clipFreq);
    aIn     = std::make_unique<SA> (s, "intrim",    inTrim);
    aOut    = std::make_unique<SA> (s, "outtrim",   outTrim);

    for (auto* sl : { &gain, &volume, &treble, &cleanFade })
        tenScale (*sl);

    setupDiodes();

    for (int i = 0; i < processor.getNumPresets(); ++i)
        presetBox.addItem (processor.getPresetName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTitle ("Presets");
    presetBox.onChange = [this] { processor.applyPreset (presetBox.getSelectedId() - 1); };
    content.addAndMakeVisible (presetBox);

    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
}

TheHorsemanEditor::~TheHorsemanEditor()
{
    cancelPendingUpdate();
    setLookAndFeel (nullptr);
}

// The plugin still reports "The Horseman" to the DAW, because some DAWs look a saved plugin up by that name. The app's
// window shows the new name.
void TheHorsemanEditor::parentHierarchyChanged()
{
    // only in this plugin's own app: The Workshop has this editor in its window too
    auto* app = juce::JUCEApplicationBase::getInstance();
    if (app != nullptr && app->getApplicationName() == "The Horseman")
        if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
            window->setName ("The Unicorn");
}

void TheHorsemanEditor::setupKnob (juce::Slider& sl, juce::Label& lb, const juce::String& name, const juce::String& suffix)
{
    content.addAndMakeVisible (sl);   // first, so the value box gets the look
    sl.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 20);
    sl.setTextValueSuffix (suffix);
    sl.setTitle (name);

    lb.setText (name, juce::dontSendNotification);
    lb.setFont (look.labelFont (18.0f));
    lb.setJustificationType (juce::Justification::centred);
    lb.setInterceptsMouseClicks (false, false);
    content.addAndMakeVisible (lb);
}

// ------------------------------------------------------------------ diodes
int TheHorsemanEditor::diode (int side) const
{
    return (int) processor.apvts.getRawParameterValue (diodeIds[side])->load();
}

void TheHorsemanEditor::setupDiodes()
{
    const char* titles[] { "Diode on the top of the wave", "Diode on the bottom of the wave" };
    for (int side = 0; side < 2; ++side)
    {
        auto& box = diodeBox[side];
        box.addItemList (TheHorsemanProcessor::diodeNames(), 1);
        box.setTitle (titles[side]);
        box.setTooltip (juce::String (titles[side]) + ". Germanium is the original circuit; Schottky clips earliest, then germanium, silicon, LED and Zener, which stays the cleanest.");
        box.onChange = [this, side] { pickDiode (side, diodeBox[side].getSelectedItemIndex()); };
        content.addAndMakeVisible (box);
        aDiode[side] = std::make_unique<juce::ParameterAttachment> (*processor.apvts.getParameter (diodeIds[side]),
                                                                    [this] (float) { triggerAsyncUpdate(); });
    }
    link.setClickingTogglesState (true);
    link.setTooltip ("On: both sides use the same diode. Off: pick one for each side, so the wave clips unevenly and gains even harmonics.");
    link.setToggleState (diode (0) == diode (1), juce::dontSendNotification);
    link.onClick = [this] { if (link.getToggleState()) pickDiode (0, diode (0)); };
    content.addAndMakeVisible (link);
    content.addAndMakeVisible (wave);
    handleAsyncUpdate();
}

void TheHorsemanEditor::pickDiode (int side, int d)
{
    aDiode[side]->setValueAsCompleteGesture ((float) d);
    if (link.getToggleState())
        aDiode[1 - side]->setValueAsCompleteGesture ((float) d);
}

void TheHorsemanEditor::handleAsyncUpdate()
{
    const int a = diode (0), b = diode (1);
    diodeBox[0].setSelectedItemIndex (a, juce::dontSendNotification);
    diodeBox[1].setSelectedItemIndex (b, juce::dontSendNotification);
    if (a != b)
        link.setToggleState (false, juce::dontSendNotification);
    wave.show (a, b);
}

// ------------------------------------------------------------------ painting and layout
void TheHorsemanEditor::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (panel, getLocalBounds().toFloat());
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setColour (ink);
    g.setFont (look.titleFont (40.0f));
    g.drawText ("The Unicorn", 26, 14, 330, 46, juce::Justification::centredLeft);
    g.setFont (look.titleFont (19.0f));
    g.drawText ("Clipping diodes", 516, 305, 200, 24, juce::Justification::centredLeft);
    g.setFont (look.labelFont (16.0f));
    g.drawText ("Top of the wave", 516, 334, 140, 18, juce::Justification::centredLeft);
    g.drawText ("Bottom of the wave", 516, 390, 140, 18, juce::Justification::centredLeft);
}

void TheHorsemanEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void TheHorsemanEditor::layout()
{
    active.setBounds (526, 22, 68, 30);
    presetBox.setBounds (606, 22, 228, 30);

    juce::Slider* big[] { &gain, &treble, &volume };
    juce::Label*  bigL[] { &gainL, &trebleL, &volumeL };
    for (int k = 0; k < 3; ++k)
    {
        const juce::Rectangle<int> cell (24 + k * 154, 290, 154, 176);
        bigL[k]->setBounds (cell.withHeight (26));
        big[k]->setBounds (cell.withTrimmedTop (26));
    }

    diodeBox[0].setBounds (516, 353, 136, 28);
    diodeBox[1].setBounds (516, 409, 136, 28);
    link.setBounds (734, 306, 88, 26);
    wave.setBounds (668, 344, 154, 94);

    juce::Slider* small[] { &cleanFade, &clipFreq, &inTrim, &outTrim };
    juce::Label*  smallL[] { &cleanFadeL, &clipFreqL, &inTrimL, &outTrimL };
    for (int k = 0; k < 4; ++k)
    {
        const juce::Rectangle<int> cell (30 + k * 150, 482, 140, 100);
        smallL[k]->setBounds (cell.withHeight (20));
        small[k]->setBounds (cell.withTrimmedTop (18));
    }
}
