#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The crate label. The sun behind the hills burns hotter the harder the tubes are pushed.
class Label : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Label (FullertonProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override { back = front = {}; }
    void pose (float h) { stopTimer(); heat = h; repaint(); }
    static constexpr int W = 1000, H = 300;
private:
    void timerCallback() override;
    void drawBack (juce::Graphics&) const;
    void drawFront (juce::Graphics&) const;
    void drawHeart (juce::Graphics&, bool fetzer) const;
    FullertonProcessor& proc; juce::Image back, front; float heat = 0.0f; bool fetzer = false;
};

// A row of buttons for one choice.
class Segments : public juce::Component
{
public:
    Segments (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::StringArray& tips, float& scale);
    void resized() override;
    juce::OwnedArray<juce::TextButton> buttons;
private:
    juce::ParameterAttachment link;
};

// The eight amps as crate ends, in two rows.
class Crates : public juce::Component
{
public:
    Crates (juce::AudioProcessorValueTreeState&, float& scale);
    void resized() override;
private:
    struct Crate : public juce::Button { Crate (int i, float& s) : juce::Button ({}), index (i), scale (s) {} void paintButton (juce::Graphics&, bool, bool) override; int index; float& scale; };
    juce::OwnedArray<Crate> crates;
    juce::ParameterAttachment link;
};

class FullertonEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FullertonEditor (FullertonProcessor&);
    ~FullertonEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Label label;
private:
    struct Dial { juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label name; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; float x = 0, r = 0; };
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    static constexpr int baseW = 1000, baseH = 734;
    float scale = 1.0f; int shownModel = -1;
    FullertonProcessor& proc;
    classicfullertonlook::CrateLook lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    Dial input, volume, treble, middle, bass, kick, output;
    Crates crates; Segments jack, heart, kicks;
    juce::TextButton bright { "Bright" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> brightA;
    juce::Path emblem; juce::Image crate;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FullertonEditor)
};
