#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// Two reels that turn at the chosen tape speed, the machine's name plate and two VU meters.
class OxydeReelView : public juce::Component
{
public:
    explicit OxydeReelView (OxydeProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void tick();
private:
    void drawReel (juce::Graphics&, juce::Point<float> c, float radius, float angle, float fill);
    void drawVu (juce::Graphics&, juce::Rectangle<float>, float db, const juce::String& label);
    OxydeProcessor& proc;
    float angle = 0.0f, inDb = -40.0f, outDb = -40.0f;
};

class OxydeEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit OxydeEditor (OxydeProcessor&);
    ~OxydeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override { reels.tick(); syncSpeed(); }
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);
    void syncSpeed();

    PedalLookAndFeel look { juce::Colour (0xffd9773a) };   // must stay the first member

    OxydeProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 900, baseH = 540;

    OxydeReelView reels;
    juce::ComboBox machineBox;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    std::unique_ptr<CA> machineAtt;
    juce::OwnedArray<juce::TextButton> speedBtns;
    juce::ToggleButton autoGain { "Auto gain" };
    std::unique_ptr<BA> autoAtt;
    Knob drive, bias, bump, wow, flutter, hiss, mix, output;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OxydeEditor)
};
