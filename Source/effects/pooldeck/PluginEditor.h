#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// Combined frequency response of the EQ, drawn from the current knob settings.
class PoolCurveView : public juce::Component
{
public:
    explicit PoolCurveView (PoolDeckProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    PoolDeckProcessor& proc;
};

class PoolDeckEditor : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    explicit PoolDeckEditor (PoolDeckProcessor&);
    ~PoolDeckEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };
    struct Selector { juce::ComboBox box; juce::Label l; std::unique_ptr<CA> att; };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);
    void setupSelector (Selector&, const juce::String& id, const juce::String& title, const juce::StringArray& items);
    void layout();

    PedalLookAndFeel look { juce::Colour (0xff3fc1c9) };   // must stay the first member

    PoolDeckProcessor& processor;
    juce::Component content;   // everything is drawn at a fixed base size and scaled to the window
    static constexpr int baseW = 1000, baseH = 660;
    juce::Rectangle<int> curvePanel, passivePanel, midPanel, levelPanel;

    PoolCurveView curve;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::ToggleButton passiveOn { "Low / High section" }, midsOn { "Mid section" };
    Selector lowFreq, hiFreq, hiAttenFreq, midLowFreq, dipFreq, midHighFreq;
    Knob lowBoost, lowAtten, hiBoost, bandwidth, hiAtten;
    Knob midLow, dip, midHigh;
    Knob input, tube, mix, output;
    std::unique_ptr<BA> aPassive, aMids;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PoolDeckEditor)
};
