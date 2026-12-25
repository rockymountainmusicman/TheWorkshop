#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

class TheKingEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit TheKingEditor (TheKingProcessor&);
    ~TheKingEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    float shownKept[2] {};
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct Strip
    {
        juce::Label title;
        juce::ToggleButton active { "On" };
        juce::ComboBox clip;
        juce::Slider gain, tone, pres, vol;
        juce::Label gainL, toneL, presL, volL;
        std::unique_ptr<SA> aGain, aTone, aPres, aVol;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> aActive;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> aClip;
    };

    void setupStrip (Strip&, int channel);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name);
    void setupTrim (juce::Slider&, juce::Label&, const juce::String& name);

    PedalLookAndFeel look { juce::Colour (0xffd4a73a) };   // must stay the first member

    TheKingProcessor& processor;

    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 600, baseH = 570;
    void layout();
    Strip strips[2];
    juce::Rectangle<int> panels[2];
    juce::Slider inTrim, outTrim;
    juce::Label inTrimL, outTrimL;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    std::unique_ptr<SA> aInTrim, aOutTrim;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheKingEditor)
};
