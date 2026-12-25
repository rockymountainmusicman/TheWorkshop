#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// The wheel in the panel: five figures that light up by how much of each space is heard; a dot for the left channel (and one
// for the right when Spread is up) travels between them. Redrawn at most 20 times a second, and only when something moved.
class RingView : public juce::Component, private juce::Timer
{
public:
    explicit RingView (SpaceWheelProcessor&);
    void paint (juce::Graphics&) override;
    std::function<void (const std::array<float, SpaceWheelProcessor::numSlots>&)> onGains;   // for the lamps on the slots

private:
    void timerCallback() override;
    juce::Point<float> nodePos (int slot) const;
    SpaceWheelProcessor& proc;
    SpaceWheelProcessor::View view;
    std::array<bool, SpaceWheelProcessor::numSlots> active {};
    juce::String modeText;
    int tick = 0;
};

// The step sequence: per step, the slot (click to change, right-click to go back), the length (click / right-click)
// and the glide (drag up or down).
class SequenceGrid : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit SequenceGrid (SpaceWheelProcessor&);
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

    SpaceWheelProcessor& proc;
    juce::RangedAudioParameter* dragParam = nullptr;
    std::vector<float> cache;
    int playing = -1;
};

class SlotStrip : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    SlotStrip (SpaceWheelProcessor&, int slot, std::function<void (const juce::String&)> report);
    ~SlotStrip() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void setLamp (float gain);

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

private:
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
    void setupKnob (Knob&, const char* what, const juce::String& title);
    void chooseFile();
    void choosePair();

    SpaceWheelProcessor& proc;
    const int slot;
    std::function<void (const juce::String&)> report;
    juce::ToggleButton on;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt;
    juce::Label name;
    juce::ComboBox source;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAtt;
    float lamp = 0.0f;
    juce::TextButton loadBtn { "Load" }, pairBtn { "L+R" }, prevBtn { "<" }, nextBtn { ">" }, clearBtn { "Clear" };
    Knob level, pan, start, length, size;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragOver = false;
};

class SpaceWheelEditor : public juce::AudioProcessorEditor,
                         public juce::FileDragAndDropTarget,
                         private juce::ChangeListener,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater
{
public:
    explicit SpaceWheelEditor (SpaceWheelProcessor&);
    ~SpaceWheelEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };
    struct Selector { juce::ComboBox box; juce::Label l; std::unique_ptr<CA> att; };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { updateEnablement(); }
    void setupKnob (Knob&, const juce::String& id, const juce::String& title);
    void setupSelector (Selector&, const juce::String& id, const juce::String& title);
    void chooseFolder();
    void showStatus (const juce::String&);
    void updateEnablement();
    void layout();

    spacewheel::Look look;   // must stay the first member

    SpaceWheelProcessor& processor;
    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 1080, baseH = 800;
    juce::Rectangle<int> motionPanel, seqPanel;
    juce::Image panel;

    RingView ring;
    SequenceGrid grid;
    std::vector<std::unique_ptr<SlotStrip>> strips;
    juce::TextButton folderBtn { "Load folder..." };
    juce::ToggleButton storeToggle { "Store IRs in session" }, syncToggle { "Tempo sync" };
    juce::Label status;
    Selector mode, curve, tails, division;
    Knob rate, glide, spread, morph, mix, output;
    juce::Slider stepsSlider;
    juce::Label stepsLabel;
    std::unique_ptr<SA> stepsAtt;
    std::unique_ptr<BA> syncAtt;
    std::unique_ptr<ufx::PresetBar> presets;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceWheelEditor)
};
