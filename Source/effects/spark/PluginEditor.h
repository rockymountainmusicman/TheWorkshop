#pragma once
#include "PluginProcessor.h"

class SparkEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SparkEditor (SparkProcessor&);
    ~SparkEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    juce::ComboBox presetBox;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix, int decimals);

    SparkProcessor& proc;
    Knob freq, drive, character, amount, output;
    juce::ToggleButton listen { "Listen (exciter only)" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    float meter = 0.0f;
};
