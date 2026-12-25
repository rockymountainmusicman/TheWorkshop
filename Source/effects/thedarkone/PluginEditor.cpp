#include "PluginEditor.h"

namespace
{
    const juce::Colour gold { 0xffc9a24a };
    const juce::Colour ink { 0xff0a0a0c };
}

//==============================================================================
void DarkVu::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff050506));
    g.fillRoundedRectangle (b, 6.0f);
    auto face = b.reduced (8.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe9d9a8), face.getCentreX(), face.getY(), juce::Colour (0xffc7b27a), face.getCentreX(), face.getBottom(), false));
    g.fillRoundedRectangle (face, 4.0f);

    // scale: 0 at the right, -20 at the left, on an arc
    const auto pivot = juce::Point<float> (face.getCentreX(), face.getBottom() + face.getHeight() * 0.55f);
    const float radius = face.getHeight() * 1.18f;
    auto angleFor = [] (float db) { return juce::jmap (db, -20.0f, 0.0f, -0.78f, 0.78f); };
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    for (float db : { -20.0f, -15.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f })
    {
        const float a = angleFor (db);
        const auto p1 = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * radius;
        const auto p2 = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (radius - 10.0f);
        g.setColour (db > -3.0f ? juce::Colour (0xffa3271c) : ink);
        g.drawLine ({ p1, p2 }, 1.6f);
        const auto pt = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (radius - 22.0f);
        g.drawText (juce::String ((int) -db), juce::Rectangle<float> (pt.x - 14, pt.y - 7, 28, 14), juce::Justification::centred);
    }
    g.setColour (ink);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (title + "  GR dB", face.removeFromBottom (22.0f), juce::Justification::centred);

    // the needle (rests at 0 = right; gain reduction swings it left)
    const float a = angleFor (-value);
    juce::Path needle;
    needle.startNewSubPath (pivot);
    needle.lineTo (pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (radius + 2.0f));
    g.saveState();
    g.reduceClipRegion (getLocalBounds().reduced (8));
    g.setColour (juce::Colour (0xff1b1b1f));
    g.strokePath (needle, juce::PathStrokeType (1.8f));
    g.restoreState();
}

//==============================================================================
TheDarkOneEditor::TheDarkOneEditor (TheDarkOneProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (optoVu);
    content.addAndMakeVisible (discVu);

    setupKnob (optoThr, "optoThr", "THRESHOLD");
    setupKnob (optoGain, "optoGain", "GAIN");
    setupKnob (discThr, "discThr", "THRESHOLD");
    setupKnob (ratio, "ratio", "RATIO");
    setupKnob (attack, "attack", "ATTACK");
    setupKnob (recover, "recover", "RECOVER");
    setupKnob (discGain, "discGain", "GAIN");
    setupKnob (input, "input", "INPUT");
    setupKnob (mix, "mix", "MIX");
    setupKnob (output, "output", "OUTPUT");
    setupToggle (optoOn, "optoOn");
    setupToggle (discOn, "discOn");
    setupToggle (bypass, "bypass");
    optoOn.setTooltip ("Optical stage in: 2:1, slow attack, two-stage program-dependent release");
    discOn.setTooltip ("Discrete stage in: VCA compressor / limiter after the optical stage");

    setupCombo (modeBox, "mode");
    setupCombo (hpfBox, "schpf");
    setupCombo (xfmrBox, "xfmr");
    xfmrBox.setTooltip ("Nickel: cleanest, a touch of air. Iron: Class-A colour, even harmonics, lift around 110 Hz. "
                        "Steel: the most colour, saturating lows, lift around 40 Hz. Push INPUT for more.");
    hpfBox.setTooltip ("Sidechain high-pass for both stages: keeps the bass from pumping the mix");
    for (auto* l : { &modeL, &hpfL, &xfmrL })
    {
        l->setColour (juce::Label::textColourId, juce::Colours::grey);
        l->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        l->setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (*l);
    }
    modeL.setText ("MODE", juce::dontSendNotification);
    hpfL.setText ("SIDECHAIN HPF", juce::dontSendNotification);
    xfmrL.setText ("TRANSFORMER", juce::dontSendNotification);

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        // your own presets stay in the folder they were in before the new name
        presets = std::make_unique<ufx::PresetBar> (processor, "TheDarkOne", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (30);
}

TheDarkOneEditor::~TheDarkOneEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TheDarkOneEditor::setupKnob (Knob& k, const char* id, const juce::String& title)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    content.addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    content.addAndMakeVisible (k.l);
    k.att = std::make_unique<SA> (processor.apvts, id, k.s);
}

void TheDarkOneEditor::setupToggle (juce::ToggleButton& t, const char* id)
{
    content.addAndMakeVisible (t);
    buttonAtts.push_back (std::make_unique<BA> (processor.apvts, id, t));
}

void TheDarkOneEditor::setupCombo (juce::ComboBox& b, const char* id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id))) b.addItemList (p->choices, 1);
    content.addAndMakeVisible (b);
    comboAtts.push_back (std::make_unique<CA> (processor.apvts, id, b));
}

void TheDarkOneEditor::timerCallback()
{
    optoVu.setReduction (processor.optoGr.exchange (0.0f));
    discVu.setReduction (processor.discreteGr.exchange (0.0f));
    const float d = juce::Decibels::gainToDecibels (processor.outPeak.exchange (0.0f), -60.0f);
    outLevel = d > outLevel ? d : juce::jmax (d, outLevel - 1.2f);
    repaint (outArea.withTrimmedTop (outArea.getHeight() - 40));
}

void TheDarkOneEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0c0c0e));
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    // brushed black faceplate
    auto face = juce::Rectangle<float> (10.0f, 10.0f, (float) baseW - 20.0f, (float) baseH - 20.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1d21), 0, face.getY(), juce::Colour (0xff101012), 0, face.getBottom(), false));
    g.fillRoundedRectangle (face, 10.0f);
    g.setColour (gold.withAlpha (0.35f));
    g.drawRoundedRectangle (face.reduced (0.5f), 10.0f, 1.2f);

    g.setColour (gold);
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawText ("The Dual", 30, 18, 260, 40, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawFittedText ("Optical + discrete mastering compressor, Nickel / Iron / Steel", 250, 18, baseW - 515 - 250, 40, juce::Justification::centredLeft, 2, 1.0f);

    auto section = [&] (juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (juce::Colour (0x0cffffff));
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (gold.withAlpha (0.25f));
        g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.0f);
        g.setColour (gold);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (t, r.removeFromTop (24).reduced (12, 0), juce::Justification::centredLeft);
    };
    section (optoArea, "OPTICAL");
    section (discArea, "DISCRETE");
    section (outArea, "OUTPUT");

    // output level bar
    auto bar = outArea.reduced (14).removeFromBottom (14).toFloat();
    g.setColour (juce::Colour (0xff050506));
    g.fillRoundedRectangle (bar, 3.0f);
    const float w = bar.getWidth() * juce::jlimit (0.0f, 1.0f, (outLevel + 60.0f) / 60.0f);
    g.setColour (outLevel > -1.0f ? juce::Colour (0xffd8452f) : outLevel > -6.0f ? gold : juce::Colour (0xff6a8f5a));
    g.fillRoundedRectangle (bar.withWidth (w), 3.0f);
}

void TheDarkOneEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    presets->setBounds (baseW - 410, 24, 380, 28);
    bypass.setBounds (baseW - 505, 24, 90, 28);

    // the two meters on top
    optoVu.setBounds (40, 70, 440, 170);
    discVu.setBounds (520, 70, 440, 170);

    auto row = juce::Rectangle<int> (24, 256, baseW - 48, baseH - 280);
    optoArea = row.removeFromLeft (250); row.removeFromLeft (12);
    discArea = row.removeFromLeft (440); row.removeFromLeft (12);
    outArea = row;

    auto place = [] (Knob& k, juce::Rectangle<int> r) { k.l.setBounds (r.removeFromTop (16)); k.s.setBounds (r); };

    {
        auto r = optoArea.reduced (10).withTrimmedTop (18);
        optoOn.setBounds (optoArea.getRight() - 60, optoArea.getY() + 2, 50, 22);
        auto top = r.removeFromTop (120);
        place (optoThr, top.removeFromLeft (top.getWidth() / 2));
        place (optoGain, top);
        r.removeFromTop (8);
        modeL.setBounds (r.removeFromTop (16));
        modeBox.setBounds (r.removeFromTop (26).reduced (20, 0));
        r.removeFromTop (6);
        hpfL.setBounds (r.removeFromTop (16));
        hpfBox.setBounds (r.removeFromTop (26).reduced (20, 0));
    }
    {
        auto r = discArea.reduced (10).withTrimmedTop (18);
        discOn.setBounds (discArea.getRight() - 60, discArea.getY() + 2, 50, 22);
        auto top = r.removeFromTop (110), bottom = r.withTrimmedTop (8).removeFromTop (110);
        const int w3 = top.getWidth() / 3;
        place (discThr, top.removeFromLeft (w3));
        place (ratio, top.removeFromLeft (w3));
        place (discGain, top);
        place (attack, bottom.removeFromLeft (bottom.getWidth() / 2).reduced (20, 0));
        place (recover, bottom.reduced (20, 0));
    }
    {
        auto r = outArea.reduced (10).withTrimmedTop (18);
        xfmrL.setBounds (r.removeFromTop (16));
        xfmrBox.setBounds (r.removeFromTop (26).reduced (10, 0));
        r.removeFromTop (8);
        auto knobs = r.removeFromTop (110);
        const int w3 = knobs.getWidth() / 3;
        place (input, knobs.removeFromLeft (w3));
        place (mix, knobs.removeFromLeft (w3));
        place (output, knobs);
    }
}
