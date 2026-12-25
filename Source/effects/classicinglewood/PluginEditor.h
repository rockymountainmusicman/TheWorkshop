#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The front of the card. Two palms sway with the vibrato, one for each side, and the pier lights come on the harder the tubes are pushed.
class Shore : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Shore (InglewoodProcessor&);
    void paint (juce::Graphics&) override;
    void pose (float h, float l, float r) { stopTimer(); heat = h; lean[0] = l; lean[1] = r; repaint(); }
    static constexpr int W = 1000, H = 266;
private:
    void timerCallback() override;
    InglewoodProcessor& proc; float heat = 0.0f, lean[2] {};
};

// The three amps as the three stamps on the card.
class Stamps : public juce::Component
{
public:
    Stamps (juce::AudioProcessorValueTreeState&, float& scale);
    void resized() override;
private:
    struct Stamp : public juce::Button { Stamp (int i, float& s) : juce::Button ({}), index (i), scale (s) {} void paintButton (juce::Graphics&, bool, bool) override; int index; float& scale; };
    juce::OwnedArray<Stamp> stamps;
    juce::ParameterAttachment link;
};

// A row of buttons for one choice.
class ClassicinglewoodSegments : public juce::Component
{
public:
    ClassicinglewoodSegments (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::StringArray& tips);
    void resized() override;
    juce::OwnedArray<juce::TextButton> buttons;
private:
    juce::ParameterAttachment link;
};

class InglewoodEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit InglewoodEditor (InglewoodProcessor&);
    ~InglewoodEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Shore shore;
private:
    struct Dial { juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label name; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; float x = 0, r = 0; };
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    static constexpr int baseW = 1000, baseH = 650; static constexpr float row = 372;
    float scale = 1.0f; int shown = -1;
    InglewoodProcessor& proc;
    classicinglewoodlook::CoastLook lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    Dial input, volume, treble, bass, speed, depth, kick, output;
    Stamps stamps; ClassicinglewoodSegments kicks;
    juce::TextButton mellow { "Mellow" }, vibrato { "Vibrato" }, stereo { "Stereo" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> mellowA, vibratoA, stereoA;
    juce::Path emblem; juce::Image card, cover;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InglewoodEditor)
};
