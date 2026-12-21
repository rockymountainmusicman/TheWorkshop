#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// The spectrum: input (grey), output (teal), the noise level (orange) and the threshold (dashed), 20 Hz to 20 kHz.
// The Low / High band is shaded; drag its edges to move them.
class QuietSpectrumView : public juce::Component
{
public:
    explicit QuietSpectrumView (QuietProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void tick();
private:
    float xOf (double hz) const;
    double hzOf (float x) const;
    float yOf (float db) const;
    QuietProcessor& proc;
    std::array<float, quiet::kDisplay> in {}, out {}, noise {}, thresh {};
    int lastFrames = -1;
    juce::RangedAudioParameter* dragging = nullptr;
};

class QuietEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit QuietEditor (QuietProcessor&);
    ~QuietEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);

    PedalLookAndFeel look { juce::Colour (0xff35c8b4) };   // must stay the first member

    QuietProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 920, baseH = 560;

    QuietSpectrumView spectrum;
    juce::TextButton learnBtn { "LEARN" }, clearBtn { "Clear print" };
    juce::Label printLabel, meterLabel;
    juce::ComboBox modeBox;
    std::unique_ptr<CA> modeAtt;
    juce::ToggleButton linkBtn { "Stereo link" }, listenBtn { "Listen to noise" };
    std::unique_ptr<BA> linkAtt, listenAtt;
    std::unique_ptr<ufx::PresetBar> presets;
    Knob reduction, sensitivity, release, smoothing, low, high, mix, output;
    float shownReduction = 0.0f;
    int blink = 0;
    bool broughtToFront = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuietEditor)
};
