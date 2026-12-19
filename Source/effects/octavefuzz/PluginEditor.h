#pragma once

#include "PluginProcessor.h"
#include "Look.h"

class OctaveFuzzEditor : public juce::AudioProcessorEditor
{
public:
    explicit OctaveFuzzEditor (OctaveFuzzProcessor&);
    ~OctaveFuzzEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name);
    void setupTrim (juce::Slider&, juce::Label&, const juce::String& name);

    PedalLookAndFeel look { juce::Colour (0xffe0702a) };   // must stay the first member

    OctaveFuzzProcessor& processor;

    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 480, baseH = 420;
    void layout();

    juce::Rectangle<int> panel;
    juce::ToggleButton active { "On" };
    juce::Slider drive, volume, blend, inTrim, outTrim;
    juce::Label driveL, volumeL, blendL, inTrimL, outTrimL;
    juce::ComboBox presetBox;
    std::unique_ptr<BA> aActive;
    std::unique_ptr<SA> aDrive, aVolume, aBlend, aIn, aOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OctaveFuzzEditor)
};
