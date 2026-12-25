#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// The wheel in the panel: five figures that light up by how much of each movement is heard; a dot for the left channel (and
// one for the right when Spread is up) travels between them. Click a figure to park the wheel on it, click again to let it
// turn. Redrawn at most 20 times a second, and only when something moved.
class SpacemodRingView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit SpacemodRingView (SpaceModProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    std::function<void (const std::array<float, SpaceModProcessor::numSlots>& gains, const std::array<float, SpaceModProcessor::numSlots>& phase)> onFrame;

private:
    void timerCallback() override;
    juce::Point<float> nodePos (int slot) const;
    int slotAt (juce::Point<float>) const;
    SpaceModProcessor& proc;
    SpaceModProcessor::View view;
    std::array<bool, SpaceModProcessor::numSlots> active {};
    std::array<int, SpaceModProcessor::numSlots> types {};
    juce::String modeText;
    int hold = 0, hover = -1;
};

// The step sequence: per step, the slot (click to change, right-click to go back), the length (click / right-click)
// and the glide (drag up or down).
class SpacemodSequenceGrid : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit SpacemodSequenceGrid (SpaceModProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void timerCallback() override;
    int stepAt (float x) const;
    juce::Rectangle<float> cell (int step, int row) const;   // row 0 = slot, 1 = length, 2 = glide
    void setParam (const juce::String& id, float plainValue);
    float get (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    SpaceModProcessor& proc;
    juce::RangedAudioParameter* dragParam = nullptr;
    std::vector<float> cache;
    int playing = -1;
};

class SpacemodSlotStrip : public juce::Component
{
public:
    SpacemodSlotStrip (SpaceModProcessor&, int slot);
    void paint (juce::Graphics&) override;
    void resized() override;
    void frame (float gain, float phase);

private:
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
    void setupKnob (Knob&, const char* what, const juce::String& title);
    void showType (int type);

    SpaceModProcessor& proc;
    const int slot;
    juce::ToggleButton on;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt;
    juce::ComboBox movement;
    Knob speed, depth, color, level, pan;
    juce::Rectangle<int> scope;
    float lamp = 0.0f, turn = 0.0f;
    int shown = -1;
};

class SpaceModEditor : public juce::AudioProcessorEditor,
                       private juce::AudioProcessorValueTreeState::Listener,
                       private juce::AsyncUpdater
{
public:
    explicit SpaceModEditor (SpaceModProcessor&);
    ~SpaceModEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };
    struct Selector { juce::ComboBox box; juce::Label l; std::unique_ptr<CA> att; };

    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { updateEnablement(); }
    void setupKnob (Knob&, const juce::String& id, const juce::String& title);
    void setupSelector (Selector&, const juce::String& id, const juce::String& title);
    void updateEnablement();
    void layout();

    spacemod::Look look;   // must stay the first member

    SpaceModProcessor& processor;
    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 1080, baseH = 800;
    juce::Rectangle<int> motionPanel, seqPanel;
    juce::Image panel;

    SpacemodRingView ring;
    SpacemodSequenceGrid grid;
    std::vector<std::unique_ptr<SpacemodSlotStrip>> strips;
    juce::ToggleButton syncToggle { "Tempo sync" };
    Selector mode, curve, speeds, division;
    Knob rate, glide, spread, morph, breeze, mix, output;
    juce::Slider stepsSlider;
    juce::Label stepsLabel;
    std::unique_ptr<SA> stepsAtt;
    std::unique_ptr<BA> syncAtt;
    std::unique_ptr<ufx::PresetBar> presets;
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceModEditor)
};
