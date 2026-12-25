#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "../../ResizingPanel.h"
#include <array>

class NamFxEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    public ResizingPanel,
                    private juce::ChangeListener,
                    private juce::Timer
{
public:
    explicit NamFxEditor (NamFxProcessor&);
    ~NamFxEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    int panelWidth() const override  { return baseW; }
    int panelHeight() const override { return baseH; }

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label name;
        std::unique_ptr<SA> att;
    };

    // The title bar of a section. A click folds the section away or opens it.
    struct Header : juce::Button
    {
        Header (const juce::String& t, const NamLook& l) : juce::Button (t), look (l) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        const NamLook& look;
        bool folded = false;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void chooseFile();
    void loadFile (const juce::File&);
    void refreshInfo();
    void setUp (Knob&, const char* name, const char* id, const juce::String& tip);
    void updateSections();           // what is folded or not in use, and the panel height that leaves
    void layoutContent();
    void showPlace (int);

    NamLook look;                    // must stay the first member

    NamFxProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 800;
    int baseH = 0;
    juce::Rectangle<int> dial, levelsPanel, prePanel, postPanel, inMeter, outMeter, lampArea;

    juce::TextButton loadBtn { "Load a capture" }, clearBtn { "Clear" }, matchBtn { "Match Level" };
    juce::Label info, hint;
    Header levelsHeader { "Levels", look }, eqHeader { "Baxandall EQ", look };
    std::array<juce::TextButton, 4> placeBtns;
    Knob inKnob, outKnob;
    std::array<Knob, 3> pre, post;
    std::unique_ptr<BA> matchAtt;
    std::unique_ptr<juce::ParameterAttachment> placeAtt;
    int place = NamFxProcessor::eqBoth;

    float inLevel = -60.0f, outLevel = -60.0f;
    float inHold = -60.0f;           // the loudest recent peak: what the input light goes by
    int holdTicks = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamFxEditor)
};
