#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xffe0702a };
}

static void tenScale (juce::Slider& sl)
{
    sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
    sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
    sl.updateText();
}

OctaveFuzzEditor::OctaveFuzzEditor (OctaveFuzzProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    auto& s = processor.apvts;

    content.addAndMakeVisible (active);
    aActive = std::make_unique<BA> (s, "active", active);

    setupKnob (drive,  driveL,  "DRIVE");
    setupKnob (volume, volumeL, "VOLUME");
    setupKnob (blend,  blendL,  "DRY BLEND");
    setupTrim (inTrim,  inTrimL,  "INPUT TRIM");
    setupTrim (outTrim, outTrimL, "OUTPUT TRIM");

    aDrive  = std::make_unique<SA> (s, "drive",   drive);
    aVolume = std::make_unique<SA> (s, "volume",  volume);
    aBlend  = std::make_unique<SA> (s, "blend",   blend);
    aIn     = std::make_unique<SA> (s, "intrim",  inTrim);
    aOut    = std::make_unique<SA> (s, "outtrim", outTrim);

    for (auto* sl : { &drive, &volume, &blend })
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

OctaveFuzzEditor::~OctaveFuzzEditor()
{
    setLookAndFeel (nullptr);
}

void OctaveFuzzEditor::setupKnob (juce::Slider& sl, juce::Label& lb, const juce::String& name)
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

void OctaveFuzzEditor::setupTrim (juce::Slider& sl, juce::Label& lb, const juce::String& name)
{
    sl.setSliderStyle (juce::Slider::LinearHorizontal);
    sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
    sl.setTextValueSuffix (" dB");
    content.addAndMakeVisible (sl);

    lb.setText (name, juce::dontSendNotification);
    lb.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (lb);
}

void OctaveFuzzEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff231a15), 0.0f, 0.0f,
                                             juce::Colour (0xff0f0b09), 0.0f, (float) baseH, false));
    g.fillAll();

    auto header = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20).removeFromTop (44);
    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("OCTAVE FUZZ", header.removeFromLeft (260), juce::Justification::centredLeft);

    g.setColour (juce::Colour (0x14ffffff));
    g.fillRoundedRectangle (panel.toFloat(), 10.0f);
    g.setColour (accent.withAlpha (0.25f));
    g.drawRoundedRectangle (panel.toFloat().reduced (0.5f), 10.0f, 1.0f);
}

void OctaveFuzzEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void OctaveFuzzEditor::layout()
{
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    auto header = area.removeFromTop (44);
    presetBox.setBounds (header.removeFromRight (170).withSizeKeepingCentre (170, 28));
    area.removeFromTop (8);

    panel = area.removeFromTop (210);
    auto inner = panel.reduced (14, 10);
    active.setBounds (inner.removeFromTop (28).removeFromLeft (80));

    const int w = inner.getWidth() / 3;
    juce::Slider* sl[] { &drive, &volume, &blend };
    juce::Label*  lb[] { &driveL, &volumeL, &blendL };
    for (int k = 0; k < 3; ++k)
    {
        auto cell = inner.removeFromLeft (w);
        lb[k]->setBounds (cell.removeFromTop (18));
        sl[k]->setBounds (cell);
    }

    area.removeFromTop (12);
    auto r1 = area.removeFromTop (28);
    inTrimL.setBounds (r1.removeFromLeft (110));
    inTrim.setBounds (r1);
    auto r2 = area.removeFromTop (28);
    outTrimL.setBounds (r2.removeFromLeft (110));
    outTrim.setBounds (r2);
}
