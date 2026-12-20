#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// Two sine waves, one nudged up and one down by the Detune amount, drifting against each other. Purely illustrative.
class TwinWaveView : public juce::Component
{
public:
    explicit TwinWaveView (TheMitchProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void advance (float dt) { phase += dt; repaint(); }
private:
    TheMitchProcessor& proc;
    float phase = 0.0f;
};

class TheMitchEditor : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    explicit TheMitchEditor (TheMitchProcessor&);
    ~TheMitchEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);

    PedalLookAndFeel look { juce::Colour (0xff9a86ff) };   // must stay the first member

    TheMitchProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 820, baseH = 480;

    TwinWaveView waves;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    Knob detune, delay, width, mix, tone, output;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheMitchEditor)
};
