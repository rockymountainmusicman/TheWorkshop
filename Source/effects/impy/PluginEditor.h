#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The fairground tower. The puck climbs as far as the transistor swings; when it runs out of voltage, the bell rings.
class Tower : public juce::Component, private juce::Timer
{
public:
    explicit Tower (ImpyProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); startTimerHz (30); }
    void paint (juce::Graphics&) override;
    void pose (float h, float r) { stopTimer(); height = h; ring = r; repaint(); }
private:
    void timerCallback() override;
    ImpyProcessor& proc;
    float height = 0.0f, fall = 0.0f, ring = 0.0f, phase = 0.0f;
};

class ImpyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ImpyEditor (ImpyProcessor&);
    ~ImpyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Tower tower;
private:
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    static constexpr int baseW = 820, baseH = 600;
    float scale = 1.0f;
    ImpyProcessor& proc;
    impylook::Engraved lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    juce::Slider boost { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox }, input { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }, output { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::TextButton wire { "Hardwired" }, match { "Match loudness" };
    juce::ComboBox pickup;
    juce::Label inputL, outputL, pickupL;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> boostA, inputA, outputA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> wireA, matchA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pickupA;
    juce::String gainText, ohmText;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImpyEditor)
};
