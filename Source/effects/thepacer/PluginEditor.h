#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// The stage, seen from above: the listener in the middle, the sound moving around them with a fading trail.
// The rotation table shows its turning loudspeaker and beam; the joystick and space desk use the depth of the room.
class PacerStage : public juce::Component
{
public:
    void push (float x, float z, float angle, float hit, int machine);
    void paint (juce::Graphics&) override;
private:
    static constexpr int trailLen = 48;
    std::array<juce::Point<float>, trailLen> trail {};
    int head = 0, machine = 0;
    float angle = 0.0f, hit = 0.0f;
};

class ThePacerEditor : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    explicit ThePacerEditor (ThePacerProcessor&);
    ~ThePacerEditor() override;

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
    void machineChanged (int machine);

    PedalLookAndFeel look { juce::Colour (0xff4fd1c5) };   // must stay the first member

    ThePacerProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 1000, baseH = 600;

    PacerStage stage;
    std::array<juce::TextButton, pacer::kNumMachines> machineButtons;
    Knob speed, depth, color, character, symmetry, offset, dance, threshold, counter, mix, output;
    juce::ToggleButton sync { "SYNC" }, retrigger { "RETRIGGER" }, reverse { "REVERSE" }, clamp { "CLAMP" }, bypass { "BYPASS" };
    juce::ComboBox divisionBox, shapeBox, lawBox, inputBox;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::Label shapeL, lawL, inputL, divisionL, blurb;
    std::vector<std::unique_ptr<BA>> buttonAtts;
    std::vector<std::unique_ptr<CA>> comboAtts;
    juce::Rectangle<int> machineArea, stageArea, motionArea, triggerArea, outArea;
    int shownMachine = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThePacerEditor)
};
