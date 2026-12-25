#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// A needle VU face. The scale is the usual non-linear VU scale: full deflection is +3 VU.
class VuFace : public juce::Component
{
public:
    explicit VuFace (const juce::String& title) : name (title) { setOpaque (true); }
    void setVu (float v) { if (std::abs (v - vu) > 0.005f) { vu = v; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    static float fracForVu (float v) { return juce::jlimit (0.0f, 1.0f, std::pow (10.0f, (v - 3.0f) / 20.0f)); }
    void paintDial (juce::Graphics&);

    juce::String name;
    float vu = -20.0f;
    steward::SharedFonts fonts;
    steward::Still dial;
};

// Centre-zero bar showing the gain the rider is applying.
class GainBar : public juce::Component
{
public:
    GainBar() { setOpaque (true); }
    void setGain (float db, float range) { if (std::abs (db - gain) > 0.01f || range != maxDb) { gain = db; maxDb = range; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    float gain = 0.0f, maxDb = 24.0f;
    steward::SharedFonts fonts;
};

class TheStewardEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TheStewardEditor (TheStewardProcessor&);
    ~TheStewardEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    void timerCallback() override;
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name, const juce::String& suffix, bool tenth);
    void layout();

    steward::Look look;   // must stay the first member

    TheStewardProcessor& processor;

    juce::Component content;   // all controls live here and are scaled to the window size
    static constexpr int baseW = 700, baseH = 540;
    static constexpr int cabX = 34, cabY = 64, cabW = 632, cabH = 428;   // the cabinet that holds them
    steward::Still scene;

    VuFace inFace { "Input" }, outFace { "Output" };
    GainBar gainBar;
    bool holdOn = false;
    float limitDb = 0.0f, gainNow = 0.0f, loudNow = -100.0f;

    juce::ToggleButton active { "On" }, autoLevel { "Auto Level" }, limiter { "Limiter" };
    juce::Label refL;
    juce::ComboBox refBox;
    std::unique_ptr<ufx::PresetBar> presets;   // factory presets + your own (Save / Delete)
    juce::Slider target, speed, range, manual, ceiling, gate;
    juce::Label targetL, speedL, rangeL, manualL, ceilingL, gateL;
    juce::Rectangle<int> gainRow, ledRow;

    std::unique_ptr<BA> aActive, aAuto, aLimiter;
    std::unique_ptr<CA> aRef;
    std::unique_ptr<SA> aTarget, aSpeed, aRange, aManual, aCeiling, aGate;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheStewardEditor)
};
