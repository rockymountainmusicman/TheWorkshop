#pragma once

#include "PluginProcessor.h"
#include "Look.h"

class NamFxEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    private juce::ChangeListener,
                    private juce::Timer
{
public:
    explicit NamFxEditor (NamFxProcessor&);
    ~NamFxEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void chooseFile();
    void loadFile (const juce::File&);
    void refreshInfo();

    PedalLookAndFeel look { juce::Colour (0xffd9534f) };   // must stay the first member

    NamFxProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 640, baseH = 420;
    juce::Rectangle<int> modelPanel, levelPanel;

    juce::TextButton loadBtn { "Load model (.nam)" }, clearBtn { "Clear" };
    juce::Label info, hint;
    juce::Slider inKnob, outKnob;
    juce::Label inLabel, outLabel;
    std::unique_ptr<SA> inAtt, outAtt;
    float inLevel = -60.0f, outLevel = -60.0f;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamFxEditor)
};
