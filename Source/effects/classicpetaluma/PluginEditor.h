#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The dome: a record turning behind the glass while you play, and a string of bulbs that lights from both ends to the middle the harder the tubes are pushed.
class Dome : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Dome (PetalumaProcessor&);
    void paint (juce::Graphics&) override;
    void pose (float h, float a) { stopTimer(); heat = h; angle = a; repaint(); }
    static constexpr int W = 1000, H = 238;
private:
    void timerCallback() override;
    PetalumaProcessor& proc; float heat = 0.0f, angle = 0.4f, speed = 0.0f;
};

// The seven voices as the typed title strips on a jukebox, four on one amp and three on the other.
class Strips : public juce::Component
{
public:
    Strips (juce::AudioProcessorValueTreeState&, float& scale);
    void resized() override;
private:
    struct Strip : public juce::Button { Strip (int i, float& s) : juce::Button ({}), index (i), scale (s) {} void paintButton (juce::Graphics&, bool, bool) override; int index; float& scale; };
    juce::OwnedArray<Strip> strips;
    juce::ParameterAttachment link;
};

// A row of buttons for one choice.
class ClassicpetalumaSegments : public juce::Component
{
public:
    ClassicpetalumaSegments (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::StringArray& tips);
    void resized() override;
    juce::OwnedArray<juce::TextButton> buttons;
private:
    juce::ParameterAttachment link;
};

class PetalumaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PetalumaEditor (PetalumaProcessor&);
    ~PetalumaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Dome dome;
private:
    using SliderLink = juce::AudioProcessorValueTreeState::SliderAttachment; using ButtonLink = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Dial { juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label name; std::unique_ptr<SliderLink> link; float x = 0, r = 0, y = 0; };
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    static constexpr int baseW = 1000, baseH = 720;
    float scale = 1.0f, bubbles = 0.0f; int shown = -1;
    PetalumaProcessor& proc;
    classicpetalumalook::JukeLook lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    Dial input, gain, treble, mid, bass, master, drive, contour, kick, output;
    std::array<Dial*, 10> dials { &input, &gain, &treble, &mid, &bass, &master, &drive, &contour, &kick, &output };
    std::array<juce::Slider, 5> tubes; std::array<std::unique_ptr<SliderLink>, 5> tubeLinks;
    Strips strips; ClassicpetalumaSegments kicks, power;
    juce::TextButton fat { "Fat" }, bright { "Bright" }, eq { "On" };
    std::unique_ptr<ButtonLink> fatA, brightA, eqA;
    juce::Path emblem; juce::Image art, cover;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PetalumaEditor)
};
