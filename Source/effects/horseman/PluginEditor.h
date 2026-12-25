#pragma once

#include "PluginProcessor.h"
#include "PrintLook.h"

// The Unicorn's own knobs and colours: dark wood on gold.
class UnicornLook final : public print::Look
{
public:
    UnicornLook();
    void drawKnob (juce::Graphics&, print::P centre, float radius, float angle) override;
};

// One wave after the chosen diodes, over the wave that went in.
class ClippedWave final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ClippedWave();
    void show (int diodeA, int diodeB);
    void paint (juce::Graphics&) override;

private:
    int a = 0, b = 0;
};

class TheHorsemanEditor : public juce::AudioProcessorEditor, private juce::AsyncUpdater
{
public:
    explicit TheHorsemanEditor (TheHorsemanProcessor&);
    ~TheHorsemanEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name, const juce::String& suffix = {});
    void setupDiodes();
    void pickDiode (int side, int diode);
    int diode (int side) const;
    void handleAsyncUpdate() override;      // the diodes changed, here or in the DAW
    void layout();

    UnicornLook look;          // must stay the first member
    TheHorsemanProcessor& processor;
    juce::Image panel;         // art/panel.jpg, drawn at twice the base size

    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 860, baseH = 600;

    juce::ToggleButton active { "On" };
    juce::Slider gain, volume, treble, cleanFade, clipFreq, inTrim, outTrim;
    juce::Label gainL, volumeL, trebleL, cleanFadeL, clipFreqL, inTrimL, outTrimL;
    juce::ComboBox presetBox, diodeBox[2];
    juce::TextButton link { "Matched" };
    ClippedWave wave;
    juce::TooltipWindow tips { this };
    std::unique_ptr<juce::ParameterAttachment> aDiode[2];
    std::unique_ptr<BA> aActive;
    std::unique_ptr<SA> aGain, aVolume, aTreble, aFade, aClip, aIn, aOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheHorsemanEditor)
};
