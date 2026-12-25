#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The bass drum at the top of the bill. Red rays burst from behind it the harder the tubes are pushed.
class Drum : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Drum (GoldenBeastProcessor&);
    void paint (juce::Graphics&) override;
    void pose (float h) { stopTimer(); heat = h; repaint(); }
    static constexpr int W = 260, H = 190;
private:
    void timerCallback() override;
    GoldenBeastProcessor& proc; float heat = 0.0f; int model = 0;
};

// The three amps as acts on the bill.
class Acts : public juce::Component
{
public:
    Acts (juce::AudioProcessorValueTreeState&, float& scale);
    void resized() override;
private:
    struct Act : public juce::Button { Act (int i, float& s) : juce::Button ({}), index (i), scale (s) {} void paintButton (juce::Graphics&, bool, bool) override; int index; float& scale; };
    juce::OwnedArray<Act> acts;
    juce::ParameterAttachment link;
};

// A row of buttons for one choice.
class GoldenbeastSegments : public juce::Component
{
public:
    GoldenbeastSegments (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::StringArray& tips);
    void resized() override;
    juce::OwnedArray<juce::TextButton> buttons;
private:
    juce::ParameterAttachment link;
};

class GoldenBeastEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GoldenBeastEditor (GoldenBeastProcessor&);
    ~GoldenBeastEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Drum drum;
private:
    struct Dial { juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label name; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; float x = 0, r = 0; };
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    static constexpr int baseW = 1000, baseH = 660; static constexpr float row = 432;
    float scale = 1.0f;
    GoldenBeastProcessor& proc;
    goldenbeastlook::BillLook lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    Dial input, bright, normal, gain, master, treble, middle, bass, kick, output;
    Acts acts; GoldenbeastSegments jack, plug, kicks;
    juce::Path emblem; juce::Image bill;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GoldenBeastEditor)
};
