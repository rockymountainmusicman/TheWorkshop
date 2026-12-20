#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// The curve: the summed response (stereo / mid / left / right bands in one colour, side bands in another), each band's own
// curve faintly, and a point per band. Drag a point (frequency and gain), wheel = width, double-click empty space = a new
// band there, double-click a point = switch it off. Shift-drag for fine moves.
class UfeqCurve : public juce::Component
{
public:
    explicit UfeqCurve (UfeqProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    std::function<void (int band)> onSelect;
    int selected = 0;

private:
    float xOf (double f) const;
    double fOf (float x) const;
    float yOf (double db) const;
    double dbOf (float y) const;
    juce::Point<float> pointOf (int band) const;
    int hit (juce::Point<float>) const;
    void set (int band, const char* what, float value);
    void gesture (int band, bool begin);

    UfeqProcessor& proc;
    int dragging = -1;
    static constexpr double kRange = 30.0;   // +/- dB shown
};

class UfeqEditor : public juce::AudioProcessorEditor,
                   private juce::Timer
{
public:
    explicit UfeqEditor (UfeqProcessor&);
    ~UfeqEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> att; };

    void timerCallback() override { curve.repaint(); syncEnables(); }
    void selectBand (int band);
    void syncEnables();
    void setupKnob (Knob&, const juce::String& title);

    PedalLookAndFeel look { juce::Colour (0xff4aa3ff) };   // must stay the first member

    UfeqProcessor& processor;
    juce::Component content;
    static constexpr int baseW = 980, baseH = 560;

    UfeqCurve curve;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::ComboBox bandBox, typeBox, chanBox, slopeBox;
    std::unique_ptr<CA> typeAtt, chanAtt, slopeAtt;
    juce::ToggleButton onBtn { "On" };
    std::unique_ptr<BA> onAtt;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    Knob freq, gain, q, output;
    juce::Label typeL, chanL, slopeL;
    int band = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UfeqEditor)
};
