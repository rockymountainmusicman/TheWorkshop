#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The railway poster. The train makes more steam the harder the tubes are pushed.
class Poster : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Poster (DartfordProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override { back = front = {}; }
    void pose (float h) { stopTimer(); heat = h; drift = 0.4f; repaint(); }
    static constexpr int W = 360, H = 640;
private:
    void timerCallback() override;
    void drawBack (juce::Graphics&) const;
    void drawFront (juce::Graphics&) const;
    void drawSteam (juce::Graphics&) const;
    DartfordProcessor& proc; juce::Image back, front; float heat = 0.0f, drift = 0.0f;
};

// A row of buttons for one choice.
class ClassicdartfordSegments : public juce::Component
{
public:
    ClassicdartfordSegments (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::StringArray& tips);
    void resized() override;
    juce::OwnedArray<juce::TextButton> buttons;
private:
    juce::ParameterAttachment link;
};

class DartfordEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DartfordEditor (DartfordProcessor&);
    ~DartfordEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Poster poster;
private:
    struct Dial { juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label name; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; float x = 0, y = 0, r = 0; };
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    static constexpr int baseW = 1000, baseH = 640;
    float scale = 1.0f;
    DartfordProcessor& proc;
    classicdartfordlook::PlateLook lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    Dial normal, boost, treble, bass, input, cut, kick, output;
    ClassicdartfordSegments jack, plug, kicks;
    juce::Path emblem; juce::Image plate;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DartfordEditor)
};
