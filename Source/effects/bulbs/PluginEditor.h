#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// Live view of the tube's static transfer curve for the current drive / bias / tube / wiring.
class BulbCurveView : public juce::Component
{
public:
    explicit BulbCurveView (TheBulbsProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    TheBulbsProcessor& proc;
};

// Six glass bulbs; the selected one glows. Bound to the "tube" choice parameter.
class BulbSelector : public juce::Component
{
public:
    explicit BulbSelector (juce::RangedAudioParameter& param);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void setGlow (float g) { glow = g; repaint(); }
private:
    int indexAt (juce::Point<float>) const;
    juce::Rectangle<float> cellFor (int i) const;

    juce::ParameterAttachment attachment;
    int selected = 2;
    float glow = 0.0f;
};

class TheBulbsEditor : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    explicit TheBulbsEditor (TheBulbsProcessor&);
    ~TheBulbsEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);

    PedalLookAndFeel look { juce::Colour (0xffffa63d) };   // must stay the first member

    TheBulbsProcessor& processor;
    juce::Component content;   // drawn at a fixed base size and scaled to the window
    static constexpr int baseW = 920, baseH = 560;

    BulbSelector selector;
    BulbCurveView curve;
    juce::ComboBox modeBox;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::Label modeLabel;
    std::unique_ptr<CA> modeAtt;
    Knob drive, bias, mix, hp, lp, output;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheBulbsEditor)
};
