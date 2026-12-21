#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// The live display: the last few seconds of input (grey), output (green) and gain reduction (red, from the top), with the
// threshold and the close point (threshold minus hysteresis). Drag the threshold line up or down to set it.
class GateDisplay : public juce::Component
{
public:
    explicit GateDisplay (GateKeeperProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void tick() { repaint(); }

    static constexpr float kFloorDb = -84.0f;
private:
    float dbToY (float db, juce::Rectangle<float> a) const;
    float yToDb (float y, juce::Rectangle<float> a) const;
    juce::Rectangle<float> historyArea() const;
    GateKeeperProcessor& proc;
    bool dragging = false;
};

// The transfer curve: key level in, gain out, for the current settings.
class GateCurve : public juce::Component
{
public:
    explicit GateCurve (GateKeeperProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void tick() { repaint(); }
private:
    GateKeeperProcessor& proc;
};

class GateKeeperEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit GateKeeperEditor (GateKeeperProcessor&);
    ~GateKeeperEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& id, const juce::String& title, const juce::String& suffix, const juce::String& tip);

    PedalLookAndFeel look { juce::Colour (0xff3fd08a) };   // must stay the first member

    GateKeeperProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 1000, baseH = 620;

    GateDisplay display;
    GateCurve curve;
    juce::ComboBox modeBox, keyBox;
    std::unique_ptr<CA> modeAtt, keyAtt;
    juce::TextButton listen { "LISTEN" };
    std::unique_ptr<BA> listenAtt;
    juce::Label keyStatus;
    std::unique_ptr<ufx::PresetBar> presets;
    Knob threshold, hysteresis, range, ratio, knee, attack, hold, release, lookahead,
         scgain, schpf, sclpf, link, mix, output;
    juce::Label gateTitle, timeTitle, scTitle, outTitle;
    bool lightOn = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GateKeeperEditor)
};
