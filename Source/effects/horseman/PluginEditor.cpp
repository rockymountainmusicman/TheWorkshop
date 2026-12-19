#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xffd4af37 };
}

static void tenScale (juce::Slider& sl)
{
    sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
    sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
    sl.updateText();
}

TheHorsemanEditor::TheHorsemanEditor (TheHorsemanProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    auto& s = processor.apvts;

    content.addAndMakeVisible (active);
    aActive = std::make_unique<BA> (s, "active", active);

    setupKnob (gain,   gainL,   "GAIN");
    setupKnob (volume, volumeL, "LEVEL");
    setupKnob (treble, trebleL, "TREBLE");
    setupBar (cleanFade, cleanFadeL, "CLEAN FADE",  "");
    setupBar (clipFreq,  clipFreqL,  "CLIP FILTER", " Hz");
    setupBar (inTrim,    inTrimL,    "INPUT TRIM",  " dB");
    setupBar (outTrim,   outTrimL,   "OUTPUT TRIM", " dB");

    // Clean Fade shows 0-10 like the knobs
    cleanFade.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
    cleanFade.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };

    aGain   = std::make_unique<SA> (s, "gain",      gain);
    aVolume = std::make_unique<SA> (s, "volume",    volume);
    aTreble = std::make_unique<SA> (s, "treble",    treble);
    aFade   = std::make_unique<SA> (s, "cleanfade", cleanFade);
    aClip   = std::make_unique<SA> (s, "clipfreq",  clipFreq);
    aIn     = std::make_unique<SA> (s, "intrim",    inTrim);
    aOut    = std::make_unique<SA> (s, "outtrim",   outTrim);

    for (auto* sl : { &gain, &volume, &treble, &cleanFade })
        tenScale (*sl);

    for (int i = 0; i < processor.getNumPresets(); ++i)
        presetBox.addItem (processor.getPresetName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this] { processor.applyPreset (presetBox.getSelectedId() - 1); };
    content.addAndMakeVisible (presetBox);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
}

TheHorsemanEditor::~TheHorsemanEditor()
{
    setLookAndFeel (nullptr);
}

void TheHorsemanEditor::setupKnob (juce::Slider& sl, juce::Label& lb, const juce::String& name)
{
    sl.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    sl.setNumDecimalPlacesToDisplay (1);
    sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
    sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
    content.addAndMakeVisible (sl);

    lb.setText (name, juce::dontSendNotification);
    lb.setJustificationType (juce::Justification::centred);
    lb.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (lb);
}

void TheHorsemanEditor::setupBar (juce::Slider& sl, juce::Label& lb, const juce::String& name, const juce::String& suffix)
{
    sl.setSliderStyle (juce::Slider::LinearHorizontal);
    sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
    sl.setTextValueSuffix (suffix);
    content.addAndMakeVisible (sl);

    lb.setText (name, juce::dontSendNotification);
    lb.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (lb);
}

void TheHorsemanEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1f1e16), 0.0f, 0.0f,
                                             juce::Colour (0xff0e0d09), 0.0f, (float) baseH, false));
    g.fillAll();

    auto header = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20).removeFromTop (44);
    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("THE HORSEMAN", header.removeFromLeft (280), juce::Justification::centredLeft);

    g.setColour (juce::Colour (0x14ffffff));
    g.fillRoundedRectangle (panel.toFloat(), 10.0f);
    g.setColour (accent.withAlpha (0.25f));
    g.drawRoundedRectangle (panel.toFloat().reduced (0.5f), 10.0f, 1.0f);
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
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    auto header = area.removeFromTop (44);
    presetBox.setBounds (header.removeFromRight (170).withSizeKeepingCentre (170, 28));
    area.removeFromTop (8);

    panel = area.removeFromTop (210);
    auto inner = panel.reduced (14, 10);
    active.setBounds (inner.removeFromTop (28).removeFromLeft (80));

    const int w = inner.getWidth() / 3;
    juce::Slider* sl[] { &gain, &treble, &volume };
    juce::Label*  lb[] { &gainL, &trebleL, &volumeL };
    for (int k = 0; k < 3; ++k)
    {
        auto cell = inner.removeFromLeft (w);
        lb[k]->setBounds (cell.removeFromTop (18));
        sl[k]->setBounds (cell);
    }

    area.removeFromTop (12);
    juce::Slider* bars[] { &cleanFade, &clipFreq, &inTrim, &outTrim };
    juce::Label*  names[] { &cleanFadeL, &clipFreqL, &inTrimL, &outTrimL };
    for (int k = 0; k < 4; ++k)
    {
        auto row = area.removeFromTop (28);
        names[k]->setBounds (row.removeFromLeft (110));
        bars[k]->setBounds (row);
        if (k == 1) area.removeFromTop (10);   // gap between voicing and trims
    }
}
