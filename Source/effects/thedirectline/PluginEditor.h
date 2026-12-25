#pragma once

#include "PluginProcessor.h"
#include "UserPresets.h"

// The face of The Direct Line: a telephone exchange from the 1940s, printed in ink, army green and brass on buff paper. Your
// instrument is the cord. Plug it into the Tube line or the Clean line, and the operator says how the call is going. All drawn in code.
namespace dl
{
struct Fonts
{
    juce::Typeface::Ptr title, caps, label;
    Fonts();
    static juce::Font of (const juce::Typeface::Ptr& t, float h) { return juce::Font (juce::FontOptions (t).withHeight (h)); }
};

struct Look final : public juce::LookAndFeel_V4
{
    explicit Look (const Fonts&);
    juce::Font getComboBoxFont (juce::ComboBox&) override               { return Fonts::of (fonts.label, 16.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override      { return Fonts::of (fonts.label, 16.0f); }
    juce::Font getPopupMenuFont() override                              { return Fonts::of (fonts.label, 17.0f); }
    const Fonts& fonts;
};

class Knob final : public juce::Slider
{
public:
    Knob (const juce::String& name, const juce::String& help, float diameter, const Fonts&, float extraFrom = 2.0f);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent& e) override { over = true;  repaint(); juce::Slider::mouseEnter (e); }
    void mouseExit (const juce::MouseEvent& e) override  { over = false; repaint(); juce::Slider::mouseExit (e); }
    void placeAt (float cx, float cy);
private:
    juce::Point<float> centre() const { return { (float) getWidth() * 0.5f, d * 0.5f + 14.0f }; }
    const float d;
    const float extraFrom;               // from here the marks are red: further than the real box goes
    const Fonts& fonts;
    bool over = false;
};

// A lamp with words beside it, or one of the two lines on the switchboard: a card with a jack.
class Push final : public juce::Button
{
public:
    Push (const juce::String& text, const juce::String& help, const Fonts&, int line = -1, const juce::String& words = {});
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::Point<float> jack() const;     // where the cord goes in
    float glow = 0.0f;                   // the tube in the drawing, 0 to 1
private:
    const int line;
    const juce::String words;
    const Fonts& fonts;
};

// The needle: 0 VU is -18 dBFS, the house level.
class Meter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Meter (const Fonts&);
    void paint (juce::Graphics&) override;
    void show (float level);
private:
    const Fonts& fonts;
    float needle = 0.0f;                 // 0 to 1 across the scale
};

// The cord, over everything on the switchboard. It swings from one jack to the other.
class Cord final : public juce::Component
{
public:
    Cord() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    void move (int line, bool atOnce);
    juce::Point<float> from, jacks[2];
private:
    float at = 0.0f;                     // 0 = the Tube jack, 1 = the Clean jack
};
}

class DirectLineEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DirectLineEditor (DirectLineProcessor&);
    ~DirectLineEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();                      // the buttons follow the parameters
    static constexpr int baseW = 900, baseH = 560;

private:
    void timerCallback() override { refresh(); tick(); }
    void tick();
    juce::String message (bool& warn) const;
    float get (const char* id) const { return processor.apvts.getRawParameterValue (id)->load(); }
    void tap (const char* id, float value);
    void paintBack (juce::Graphics&);

    struct Back final : juce::Component
    {
        DirectLineEditor* owner = nullptr;
        void paint (juce::Graphics& g) override { owner->paintBack (g); }
    };

    DirectLineProcessor& processor;
    dl::Fonts fonts;                  // before everything that draws with them
    dl::Look look { fonts };
    juce::Component content;             // laid out at baseW x baseH and scaled to the window
    Back back;
    juce::Path emblem;
    std::unique_ptr<ufx::PresetBar> presets;
    dl::Knob gain, output;
    dl::Meter meter;
    dl::Push tubeLine, cleanLine, on, pad, flip, match;
    dl::Cord cord;
    juce::Label operatorSays;
    float glow = 0.0f;
    juce::TooltipWindow tips { this, 600 };

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::vector<std::unique_ptr<SA>> attachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DirectLineEditor)
};
