#pragma once
#include "Look.h"
#include "PlateView.h"
#include "UserPresets.h"

class SandPlateEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SandPlateEditor (SandPlateProcessor&);
    ~SandPlateEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label l;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a;
    };
    void setup (Knob&, const char* id, const char* name, const char* tip, juce::Colour);
    void place (Knob&, juce::Rectangle<int>);
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }

    static constexpr int baseW = 1080, baseH = 700;
    float scale = 1.0f;
    SandPlateProcessor& proc;
    look::Engraved lnf;
    PlateView view;
    std::unique_ptr<ufx::PresetBar> presets;
    Knob speed[2], division[2], travel, depth, ring, height, wheel, mix, output;
    juce::TextButton sync[2], flat { "Flat view" }, centre { "Reset view" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncA[2];
    juce::ComboBox input; juce::Label inputL;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inputA;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SandPlateEditor)
};
