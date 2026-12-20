#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// Stereo field picture: a soft ellipse whose width follows the Width control, plus a correlation bar for before and after.
class FieldView : public juce::Component
{
public:
    explicit FieldView (TheWydeProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float value, const juce::String& label, juce::Colour);
    TheWydeProcessor& proc;
};

class TheWydeEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit TheWydeEditor (TheWydeProcessor&);
    ~TheWydeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override { field.repaint(); }
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);

    PedalLookAndFeel look { juce::Colour (0xff4fd6a8) };   // must stay the first member

    TheWydeProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 860, baseH = 500;

    FieldView field;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    Knob width, mid, side, bass, air, spread, output;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheWydeEditor)
};
