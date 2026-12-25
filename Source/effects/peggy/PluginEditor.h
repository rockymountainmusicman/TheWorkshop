#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The footlights. They come up from the middle of the stage the harder the tubes are pushed.
class Footlights : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Footlights (PeggyProcessor&);
    void paint (juce::Graphics&) override;
    void pose (float h) { stopTimer(); heat = h; repaint(); }
    static constexpr int W = 1000, H = 66;
private:
    void timerCallback() override;
    PeggyProcessor& proc; float heat = 0.0f;
};

// The three amps as the three acts on the bill.
class PeggyActs : public juce::Component
{
public:
    PeggyActs (juce::AudioProcessorValueTreeState&, float& scale);
    void resized() override;
private:
    struct Act : public juce::Button { Act (int i, float& s) : juce::Button ({}), index (i), scale (s) {} void paintButton (juce::Graphics&, bool, bool) override; int index; float& scale; };
    juce::OwnedArray<Act> acts;
    juce::ParameterAttachment link;
};

// A row of buttons for one choice.
class PeggySegments : public juce::Component
{
public:
    PeggySegments (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::StringArray& tips);
    void resized() override;
    juce::OwnedArray<juce::TextButton> buttons;
private:
    juce::ParameterAttachment link;
};

class PeggyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PeggyEditor (PeggyProcessor&);
    ~PeggyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Footlights lights;
private:
    struct Dial { juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label name; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; float x = 0, r = 0; };
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    static constexpr int baseW = 1000, baseH = 650; static constexpr float row = 374;
    float scale = 1.0f; int shown = -1;
    PeggyProcessor& proc;
    peggylook::StageLook lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    Dial input, volume, treble, bass, kick, output;
    PeggyActs acts; PeggySegments kicks;
    juce::TextButton high { "Ultra High" }, low { "Ultra Low" }, cut { "Designer's Cut" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> highA, lowA, cutA;
    juce::Path emblem; juce::Image stage, cover;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PeggyEditor)
};
