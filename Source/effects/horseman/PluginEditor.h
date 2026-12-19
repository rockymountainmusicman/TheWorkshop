#pragma once

#include "PluginProcessor.h"
#include "Look.h"

class TheHorsemanEditor : public juce::AudioProcessorEditor
{
public:
    explicit TheHorsemanEditor (TheHorsemanProcessor&);
    ~TheHorsemanEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name);
    void setupBar (juce::Slider&, juce::Label&, const juce::String& name, const juce::String& suffix);

    PedalLookAndFeel look { juce::Colour (0xffd4af37) };   // must stay the first member

    TheHorsemanProcessor& processor;

    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 480, baseH = 480;
    void layout();

    juce::Rectangle<int> panel;
    juce::ToggleButton active { "On" };
    juce::Slider gain, volume, treble, cleanFade, clipFreq, inTrim, outTrim;
    juce::Label gainL, volumeL, trebleL, cleanFadeL, clipFreqL, inTrimL, outTrimL;
    juce::ComboBox presetBox;
    std::unique_ptr<BA> aActive;
    std::unique_ptr<SA> aGain, aVolume, aTreble, aFade, aClip, aIn, aOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheHorsemanEditor)
};
