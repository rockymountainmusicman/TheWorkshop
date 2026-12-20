#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

class TunerFxEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit TunerFxEditor (TunerFxProcessor&);
    ~TunerFxEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void nudgeReference (float delta);

    PedalLookAndFeel look { juce::Colour (0xff4cc38a) };   // must stay the first member

    TunerFxProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 640, baseH = 400;

    juce::Slider refSlider;
    juce::Label refLabel;
    juce::TextButton minus { "-" }, plus { "+" }, reset { "440" };
    // while tuning: THRU (listen: the audio keeps playing) or MUTE (silent stage tuning); the "mute" parameter
    juce::TextButton thruBtn { "THRU  (listen while tuning)" }, muteBtn { "MUTE  (silent while tuning)" };
    juce::Label outLabel;
    void setMute (bool);
    void syncMute();
    std::unique_ptr<SA> refAtt;
    std::unique_ptr<ufx::PresetBar> presets;   // reference presets + your own (Save / Delete)

    std::vector<float> samples;
    bool hasPitch = false;
    int noteIndex = 9, octave = 4, missCount = 0;
    float freq = 0.0f, cents = 0.0f, shownCents = 0.0f;
    juce::Rectangle<int> display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerFxEditor)
};
