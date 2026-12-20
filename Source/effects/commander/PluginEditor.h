#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// The gain-reduction meter: a needle-style bar from 0 to -30 dB, with the input and output peaks beside it.
class CommanderMeter : public juce::Component
{
public:
    explicit CommanderMeter (TheCommanderProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void tick();
private:
    TheCommanderProcessor& proc;
    float gr = 0.0f, inDb = -60.0f, outDb = -60.0f;
};

class TheCommanderEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit TheCommanderEditor (TheCommanderProcessor&);
    ~TheCommanderEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);
    void syncRatio();

    PedalLookAndFeel look { juce::Colour (0xffe0b040) };   // must stay the first member

    TheCommanderProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 900, baseH = 520;

    CommanderMeter meter;
    juce::ComboBox modeBox;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    std::unique_ptr<CA> modeAtt;
    juce::OwnedArray<juce::TextButton> ratioBtns;
    juce::ToggleButton link { "Stereo link" };
    std::unique_ptr<BA> linkAtt;
    Knob input, threshold, attack, release, output, colour, mix, expthr, expratio, exprange, schpf;
    juce::Label compTitle, expTitle;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheCommanderEditor)
};
