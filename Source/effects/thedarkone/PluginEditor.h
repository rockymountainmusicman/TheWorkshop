#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// Needle meter showing gain reduction (0 .. -20 dB), with VU-like ballistics
class DarkVu : public juce::Component
{
public:
    explicit DarkVu (const juce::String& t) : title (t) {}
    void setReduction (float db)
    {
        const float target = juce::jlimit (0.0f, 20.0f, db);
        value += (target - value) * (target > value ? 0.35f : 0.12f);
        repaint();
    }
    void paint (juce::Graphics&) override;
private:
    juce::String title;
    float value = 0.0f;
};

class TheDarkOneEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit TheDarkOneEditor (TheDarkOneProcessor&);
    ~TheDarkOneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;
    void setupKnob (Knob&, const char* id, const juce::String& title);
    void setupToggle (juce::ToggleButton&, const char* id);
    void setupCombo (juce::ComboBox&, const char* id);

    PedalLookAndFeel look { juce::Colour (0xffc9a24a) };   // must stay the first member

    TheDarkOneProcessor& processor;
    juce::Component content;   // drawn at a fixed base size and scaled to the window
    static constexpr int baseW = 1000, baseH = 560;

    DarkVu optoVu { "OPTICAL" }, discVu { "DISCRETE" };
    Knob optoThr, optoGain, discThr, ratio, attack, recover, discGain, input, mix, output;
    juce::ToggleButton optoOn { "IN" }, discOn { "IN" }, bypass { "BYPASS" };
    juce::ComboBox modeBox, hpfBox, xfmrBox;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::Label modeL, hpfL, xfmrL;
    std::vector<std::unique_ptr<BA>> buttonAtts;
    std::vector<std::unique_ptr<CA>> comboAtts;
    juce::Rectangle<int> optoArea, discArea, outArea;
    float outLevel = -60.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheDarkOneEditor)
};
