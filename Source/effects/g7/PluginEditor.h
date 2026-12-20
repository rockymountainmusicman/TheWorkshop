#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// Live EQ curve, drawn like The Pool Deck's: the response of the circuit for the current sliders, with a marker on each band.
class G7CurveView : public juce::Component
{
public:
    explicit G7CurveView (TheG7Processor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    bool refresh();                                      // true when the sliders changed and the curve needs repainting
private:
    TheG7Processor& proc;
    std::array<double, g7::kNumSliders> shown {};
    bool first = true;
};

// The pedal's slide pots: a slot, a fader cap and the +15 / 0 / -15 marks.
class G7FaderLook : public PedalLookAndFeel
{
public:
    explicit G7FaderLook (juce::Colour c) : PedalLookAndFeel (c), accentColour (c) {}
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
private:
    juce::Colour accentColour;
};

class TheG7Editor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit TheG7Editor (TheG7Processor&);
    ~TheG7Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Fader { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;

    G7FaderLook look { juce::Colour (0xff6cc4ff) };     // must stay the first member

    TheG7Processor& processor;
    juce::Component content;   // drawn at a fixed base size and scaled to the window
    static constexpr int baseW = 900, baseH = 600;

    G7CurveView curve;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::TextButton flatBtn { "Flat" };
    std::array<Fader, g7::kNumSliders> faders;
    juce::Rectangle<int> faderArea, ledArea;
    float driveShown = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheG7Editor)
};
