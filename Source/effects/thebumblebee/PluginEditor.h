#pragma once
#include "Look.h"
#include "PluginProcessor.h"
#include "UserPresets.h"

// The racer on the poster: its propeller turns while you play, and flames come from its exhaust the harder the tubes are pushed.
class Racer : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Racer (BumblebeeProcessor&);
    void paint (juce::Graphics&) override;
    void pose (float h, float a) { stopTimer(); heat = h; angle = a; speed = h > 0 ? 1.0f : 0.0f; repaint(); }
    static constexpr int W = 390, H = 226;
private:
    void timerCallback() override;
    BumblebeeProcessor& proc; float heat = 0.0f, angle = 0.35f, speed = 0.0f, flicker = 0.0f;
};

// Buttons for one choice, placed one by one.
class Keys
{
public:
    Keys (juce::Component& owner, juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::StringArray& names, const juce::StringArray& titles, const juce::StringArray& tips);
    juce::OwnedArray<juce::TextButton> buttons;
private:
    juce::ParameterAttachment link;
};

class BumblebeeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BumblebeeEditor (BumblebeeProcessor&);
    ~BumblebeeEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    Racer racer;
private:
    using SliderLink = juce::AudioProcessorValueTreeState::SliderAttachment; using ButtonLink = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Dial { juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label name; std::unique_ptr<SliderLink> link; float x = 0, r = 0, y = 0; };
    struct Lever { juce::ToggleButton b; std::unique_ptr<ButtonLink> link; };
    void timerCallback() override;
    int px (float v) const { return juce::roundToInt (v * scale); }
    juce::Rectangle<int> box (float x, float y, float w, float h) const { return { px (x), px (y), px (w), px (h) }; }
    static constexpr int baseW = 1000, baseH = 720;
    float scale = 1.0f;
    BumblebeeProcessor& proc;
    thebumblebeelook::CockpitLook lnf;
    std::unique_ptr<ufx::PresetBar> presets;
    enum { Volume, Treble, Mid, Bass, Trim, Drive, Ratio, Master, Presence, Treble2, Mid2, Bass2, Low, High, Input, KickAmount, Output, DialCount };
    std::array<Dial, DialCount> dials; std::array<Lever, 4> levers;
    Keys amps, power, kicks;
    juce::Path emblem; juce::Image art, cover;
    juce::TooltipWindow tips { this, 700 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BumblebeeEditor)
};
