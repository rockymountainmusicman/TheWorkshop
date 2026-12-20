#pragma once
#include "PluginProcessor.h"
#include "UserPresets.h"

// Waveform display for one LFO. Draw on it with the mouse to create a "Free" wave.
class WaveView : public juce::Component
{
public:
    WaveView (TremProcessor&, int lfoIndex, juce::Colour colour);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { lastIdx = -1; }

    void randomise();
    void smoothWave();
    void flatten();

private:
    void paintAt (juce::Point<float>);
    int shapeIndex() const;
    void snapshotToFree();

    TremProcessor& proc;
    int lfo;
    juce::Colour colour;
    int lastIdx = -1;
    float lastVal = 1.0f;
};

class LfoPanel : public juce::Component
{
public:
    LfoPanel (TremProcessor&, int lfoIndex, const juce::String& title, juce::Colour colour);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

private:
    struct Knob
    {
        juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label l;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix, int decimals);

    TremProcessor& proc;
    int lfo;
    juce::String title, prefix;
    juce::Colour colour;

    WaveView wave;
    juce::ComboBox shapeBox, divBox, feelBox;
    juce::ToggleButton syncBtn { "Sync to DAW" };
    juce::TextButton randBtn { "Random" }, smoothBtn { "Smooth" }, flatBtn { "Flat" };
    Knob rate, depth, phase, pan;
    juce::Label divLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAtt, divAtt, feelAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAtt;
};

class TremEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TremEditor (TremProcessor&);
    ~TremEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)

    struct Knob
    {
        juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label l;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix, int decimals);

    TremProcessor& proc;
    LfoPanel panelA, panelB;
    Knob mix, xmod, smooth, output;
    juce::ToggleButton autoGain { "Auto gain" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAtt;
    juce::Rectangle<int> meterArea;
};
