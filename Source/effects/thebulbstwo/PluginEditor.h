#pragma once

#include "PluginProcessor.h"
#include "common/UserPresets.h"

// The Bulbs Two's panel: a streamlined table radio of about 1940, in marbled jade with butterscotch knobs and brass trim. Every control
// sits where it does on the plain panel (plain/), and the window is the same size.
class RadioLook : public juce::LookAndFeel_V4
{
public:
    RadioLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getPopupMenuFont() override;
};

// The cabinet itself. It never changes, so it is drawn once and kept.
class RadioCabinet : public juce::Component
{
public:
    RadioCabinet() { setBufferedToImage (true); setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
};

// Live view of the tube's static transfer curve for the current drive / bias / tube / wiring, on the radio's lit dial.
class ThebulbstwoBulbCurveView : public juce::Component
{
public:
    explicit ThebulbstwoBulbCurveView (BulbsTwoProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    BulbsTwoProcessor& proc;
};

// Six tubes behind the glass; the selected one glows. Bound to the "tube" choice parameter.
class ThebulbstwoBulbSelector : public juce::Component
{
public:
    explicit ThebulbstwoBulbSelector (juce::RangedAudioParameter& param);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void setGlow (float g) { glow = g; repaint(); }
private:
    int indexAt (juce::Point<float>) const;
    juce::Rectangle<float> cellFor (int i) const;

    juce::ParameterAttachment attachment;
    int selected = 3;
    float glow = 0.0f;
};

class BulbsTwoEditor : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    explicit BulbsTwoEditor (BulbsTwoProcessor&);
    ~BulbsTwoEditor() override;

    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;
    void setupLabel (juce::Label&, const juce::String& title);
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix);

    RadioLook look;   // must stay the first member

    BulbsTwoProcessor& processor;
    juce::Component content;   // drawn at a fixed base size and scaled to the window
    static constexpr int baseW = 920, baseH = 560;

    RadioCabinet cabinet;
    ThebulbstwoBulbSelector selector;
    ThebulbstwoBulbCurveView curve;
    juce::ComboBox modeBox;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::Label modeLabel;
    std::unique_ptr<CA> modeAtt;
    Knob drive, bias, mix, hp, lp, output;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BulbsTwoEditor)
};
