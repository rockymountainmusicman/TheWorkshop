#include "PluginEditor.h"

MagVibeEditor::MagVibeEditor (MagVibeProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setupKnob (speed, "speed", "SPEED",    " Hz", 2);
    setupKnob (depth, "depth", "DEPTH",    " %",  0);
    setupKnob (lag,   "lag",   "LDR LAG",  " %",  0);
    setupKnob (squash,"squash","OSC SHAPE"," %",  0);
    setupKnob (drive, "drive", "DRIVE",    " dB", 1);
    setupKnob (mix,   "mix",   "DRY / WET", " %", 0);
    setupKnob (level, "level", "LEVEL",    " dB", 1);
    for (int i = 0; i < proc.getNumPresets(); ++i)
        presetBox.addItem (proc.getPresetName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff22232a));
    presetBox.setColour (juce::ComboBox::textColourId, juce::Colours::white);
    presetBox.setColour (juce::ComboBox::outlineColourId, juce::Colour (0x55ffffff));
    presetBox.setColour (juce::ComboBox::arrowColourId, juce::Colours::lightgrey);
    presetBox.onChange = [this] { proc.applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    setResizable (true, true);
    setResizeLimits (700, 260, 1600, 600);
    setSize (900, 300);
    startTimerHz (30);
}
MagVibeEditor::~MagVibeEditor() { stopTimer(); }

void MagVibeEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& t, const juce::String& suffix, int decimals)
{
    k.s.setTextValueSuffix (suffix);
    k.s.setNumDecimalPlacesToDisplay (decimals);
    k.s.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffe0533d));
    k.s.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    k.s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    k.s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    addAndMakeVisible (k.s);
    k.l.setText (t, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (k.l);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
}

void MagVibeEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a2a22), 0.f, 0.f,
                                             juce::Colour (0xff1c1411), 0.f, (float) getHeight(), false));
    g.fillAll();
    g.setColour (juce::Colour (0xfff2d9a8));
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("MAGVIBE", 20, 10, 220, 36, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("optical LED / LDR vibrato and tremolo", 22, 42, 300, 16, juce::Justification::centredLeft);

    // the LED
    g.setColour (juce::Colour (0xff0d0806));
    g.fillEllipse (ledRect.expanded (4.f));
    g.setColour (juce::Colour (0xffff3b1d).withAlpha (0.15f + 0.85f * led));
    g.fillEllipse (ledRect);
    if (led > 0.3f)
    {
        g.setColour (juce::Colour (0xffff3b1d).withAlpha (0.25f * led));
        g.fillEllipse (ledRect.expanded (8.f * led));
    }
}

void MagVibeEditor::resized()
{
    presetBox.setBounds (getWidth() - 270, 16, 200, 28);
    auto r = getLocalBounds().reduced (14);
    ledRect = juce::Rectangle<float> ((float) getWidth() - 46.f, 22.f, 18.f, 18.f);
    r.removeFromTop (60);
    const int w = r.getWidth() / 7;
    for (auto* k : { &speed, &depth, &lag, &squash, &drive, &mix, &level })
    {
        auto cell = r.removeFromLeft (w).reduced (6, 0);
        k->l.setBounds (cell.removeFromTop (20));
        k->s.setBounds (cell);
    }
}

void MagVibeEditor::timerCallback()
{
    led = proc.ledDisplay.load();
    repaint (ledRect.expanded (20.f).toNearestInt());
}
