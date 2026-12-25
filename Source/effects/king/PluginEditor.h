#pragma once

#include "PluginProcessor.h"
#include "PrintLook.h"
#include "UserPresets.h"

// The Unicycle's own knobs and colours: cream crowns on circus purple.
class KingLook final : public print::Look
{
public:
    KingLook();
    void drawKnob (juce::Graphics&, print::P centre, float radius, float angle) override;
};

class TheKingEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit TheKingEditor (TheKingProcessor&);
    ~TheKingEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    void timerCallback() override;
    float shownKept[2] {};
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct Strip
    {
        juce::ToggleButton active { "On" };
        juce::ComboBox clip;
        juce::Slider gain, tone, pres, vol;
        juce::Label gainL, toneL, presL, volL;
        std::unique_ptr<SA> aGain, aTone, aPres, aVol;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> aActive;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> aClip;
    };

    void setupStrip (Strip&, int channel);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name, const juce::String& title);
    void layout();

    KingLook look;             // must stay the first member
    TheKingProcessor& processor;
    juce::Image panel;         // art/panel.jpg, drawn at twice the base size

    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 900, baseH = 590;
    Strip strips[2];
    juce::Slider inTrim, outTrim;
    juce::Label inTrimL, outTrimL;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    std::unique_ptr<SA> aInTrim, aOutTrim;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheKingEditor)
};
