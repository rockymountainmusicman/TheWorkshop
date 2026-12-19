#include "PluginEditor.h"

SparkEditor::SparkEditor (SparkProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setupKnob (freq,      "freq",      "FREQUENCY", " Hz", 0);
    setupKnob (drive,     "drive",     "DRIVE",     " dB", 1);
    setupKnob (character, "character", "CHARACTER", " %",  0);
    setupKnob (amount,    "amount",    "AMOUNT",    " %",  0);
    setupKnob (output,    "output",    "OUTPUT",    " dB", 1);

    listen.setColour (juce::ToggleButton::textColourId, juce::Colours::lightgrey);
    listen.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xffff9d2e));
    addAndMakeVisible (listen);
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "listen", listen);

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
    setResizeLimits (640, 280, 1400, 700);
    setSize (640, 330);
    startTimerHz (30);
}

SparkEditor::~SparkEditor() { stopTimer(); }

void SparkEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title,
                             const juce::String& suffix, int decimals)
{
    k.slider.setTextValueSuffix (suffix);
    k.slider.setNumDecimalPlacesToDisplay (decimals);
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffff9d2e));
    k.slider.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    k.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    addAndMakeVisible (k.slider);

    k.label.setText (title, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.label.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (k.label);

    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
}

void SparkEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23262e), 0.f, 0.f,
                                             juce::Colour (0xff12141a), 0.f, (float) getHeight(), false));
    g.fillAll();

    g.setColour (juce::Colour (0xffff9d2e));
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("SPARK EXCITER", 20, 10, 300, 34, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("harmonic exciter  -  odd / even saturation of the high band", 22, 40, 400, 16, juce::Justification::centredLeft);

    // exciter activity meter (top right)
    const auto m = juce::Rectangle<float> ((float) getWidth() - 190.f, 20.f, 170.f, 12.f);
    g.setColour (juce::Colour (0xff0d0f13));
    g.fillRoundedRectangle (m, 4.f);
    g.setColour (juce::Colour (0xffff9d2e));
    g.fillRoundedRectangle (m.withWidth (m.getWidth() * juce::jlimit (0.0f, 1.0f, meter)), 4.f);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("EXCITER LEVEL", m.translated (0, 14).toNearestInt(), juce::Justification::centredRight);
}

void SparkEditor::resized()
{
    presetBox.setBounds (getWidth() - 400, 14, 180, 28);
    auto r = getLocalBounds().reduced (14);
    r.removeFromTop (54);
    auto bottom = r.removeFromBottom (30);
    listen.setBounds (bottom.removeFromLeft (220));

    const int w = r.getWidth() / 5;
    for (auto* k : { &freq, &drive, &character, &amount, &output })
    {
        auto cell = r.removeFromLeft (w).reduced (6, 0);
        k->label.setBounds (cell.removeFromTop (20));
        k->slider.setBounds (cell);
    }
}

void SparkEditor::timerCallback()
{
    const float v = proc.wetPeak.load();
    const float shown = juce::jlimit (0.0f, 1.0f, juce::Decibels::gainToDecibels (v + 1.0e-6f, -60.0f) / 60.0f + 1.0f);
    if (std::abs (shown - meter) > 0.002f) { meter = shown; repaint (0, 0, getWidth(), 50); }
}
