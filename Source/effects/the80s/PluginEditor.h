#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "UserPresets.h"

// 2 x 16 character backlit LCD, drawn as a dot-matrix-style display
class E80Lcd : public juce::Component
{
public:
    void setLines (const juce::String& a, const juce::String& b) { if (a != l1 || b != l2) { l1 = a; l2 = b; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    juce::String l1, l2;
};

// two red seven-segment digits for the memory number (blinking while a new number is chosen)
class E80Digits : public juce::Component
{
public:
    void set (int n, bool blink) { if (n != number || blink != blinking) { number = n; blinking = blink; repaint(); } }
    void tick() { if (blinking) { phase = ! phase; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    int number = 1; bool blinking = false, phase = true;
};

// the 7-LED input level meter
class E80Meter : public juce::Component
{
public:
    void tick (float peak) { const float d = juce::Decibels::gainToDecibels (peak, -60.0f); level = d > level ? d : juce::jmax (d, level - 1.5f); repaint(); }
    void paint (juce::Graphics&) override;
private:
    float level = -60.0f;
};

// a front-panel key with an optional indicator LED above it
class E80Key : public juce::Button
{
public:
    E80Key (const juce::String& text, bool hasLed = false) : juce::Button (text), led (hasLed) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool ledOn = false;
private:
    bool led;
};

class The80sEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit The80sEditor (The80sProcessor&);
    ~The80sEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    enum class Mode { parameter, balance, outLevel, utility };

    void timerCallback() override;
    void rebuildRows();
    void updateLcd();
    void dataStep (int dir);
    void message (const juce::String& text) { flash = text; flashTicks = 30; updateLcd(); }

    PedalLookAndFeel look { juce::Colour (0xffe8433a) };   // must stay the first member

    The80sProcessor& processor;
    juce::Component content;   // drawn at a fixed base size and scaled to the window
    static constexpr int baseW = 1120, baseH = 640;

    // front panel
    E80Lcd lcd;
    E80Digits digits;
    E80Meter meter;
    juce::Slider inputKnob, dataKnob;
    E80Key paramKey { "PARAMETER", true }, upKey { "+" }, downKey { "-" }, balanceKey { "BALANCE", true },
           memUp { "+" }, memDown { "-" }, storeKey { "STORE" }, recallKey { "RECALL" },
           utilityKey { "UTILITY", true }, triggerKey { "TRIGGER", true }, bypassKey { "BYPASS", true };
    std::unique_ptr<SA> inputAtt;
    double lastDataKnob = 0.0;

    // parameter list
    struct Row { juce::Label name; juce::Slider slider; juce::TextButton button; std::unique_ptr<SA> att; };
    std::array<Row, e80::kMaxParams> rows;
    juce::Slider balanceS, outS;
    juce::Label balanceL, outL, listTitle;
    juce::ToggleButton vintageT { "Vintage converters (31.25 kHz, 16-bit, 12 kHz)" };
    juce::ComboBox memoryBox;
    std::unique_ptr<SA> balAtt, outAtt;
    std::unique_ptr<BA> vintAtt;

    Mode mode = Mode::parameter;
    int selected = 0, shownProgram = -1, pendingMemory = 1;
    juce::String flash;
    int flashTicks = 0;

    std::unique_ptr<ufx::PresetBar> presets;   // your own presets (Save / Delete), next to the memories

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (The80sEditor)
};
