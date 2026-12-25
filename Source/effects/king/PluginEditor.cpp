#include "PluginEditor.h"

namespace
{
    const juce::Colour gold { 0xffd4a73a };
}

static void tenScale (juce::Slider& sl)
{
    sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
    sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
    sl.updateText();
}

TheKingEditor::TheKingEditor (TheKingProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);

    setupStrip (strips[0], 1);
    setupStrip (strips[1], 2);

    setupTrim (inTrim,  inTrimL,  "INPUT TRIM");
    setupTrim (outTrim, outTrimL, "OUTPUT TRIM");
    aInTrim  = std::make_unique<SA> (processor.apvts, "intrim",  inTrim);
    aOutTrim = std::make_unique<SA> (processor.apvts, "outtrim", outTrim);

    for (auto& st : strips)
        for (auto* sl : { &st.gain, &st.tone, &st.pres, &st.vol })
            tenScale (*sl);
    for (int i = 0; i < 2; ++i)
    {
        strips[i].vol.textFromValueFunction = [this, i] (double v) { return processor.volumeText (i, v); };
        strips[i].vol.updateText();
    }
    startTimerHz (5);

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        // "The King" was this pedal's first name: presets people saved are in the folder of that name
        presets = std::make_unique<ufx::PresetBar> (processor, "The King", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
}

// An old song can be louder than 10: its value box says by how much.
void TheKingEditor::timerCallback()
{
    for (int i = 0; i < 2; ++i)
        if (const float k = processor.getKeptDb (i); k != shownKept[i])
        {
            shownKept[i] = k;
            strips[i].vol.updateText();
        }
}

TheKingEditor::~TheKingEditor()
{
    setLookAndFeel (nullptr);
}

void TheKingEditor::setupKnob (juce::Slider& sl, juce::Label& lb, const juce::String& name)
{
    sl.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    sl.setNumDecimalPlacesToDisplay (1);
    sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
    sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
    content.addAndMakeVisible (sl);

    lb.setText (name, juce::dontSendNotification);
    lb.setJustificationType (juce::Justification::centred);
    lb.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (lb);
}

void TheKingEditor::setupTrim (juce::Slider& sl, juce::Label& lb, const juce::String& name)
{
    sl.setSliderStyle (juce::Slider::LinearHorizontal);
    sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
    sl.setTextValueSuffix (" dB");
    content.addAndMakeVisible (sl);

    lb.setText (name, juce::dontSendNotification);
    lb.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (lb);
}

void TheKingEditor::setupStrip (Strip& s, int ch)
{
    const auto n = juce::String (ch);
    auto& apvts = processor.apvts;

    s.title.setText ("CHANNEL " + n, juce::dontSendNotification);
    s.title.setColour (juce::Label::textColourId, gold);
    s.title.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    content.addAndMakeVisible (s.title);

    content.addAndMakeVisible (s.active);
    s.aActive = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "active" + n, s.active);

    s.clip.addItemList ({ "Off", "Soft (1 diode)", "Hard (2 diodes)", "Asymmetric (1 + 2)" }, 1);
    content.addAndMakeVisible (s.clip);
    s.aClip = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, "clip" + n, s.clip);

    setupKnob (s.gain, s.gainL, "GAIN");
    setupKnob (s.tone, s.toneL, "TONE");
    setupKnob (s.pres, s.presL, "PRESENCE");
    setupKnob (s.vol,  s.volL,  "VOLUME");

    s.aGain = std::make_unique<SA> (apvts, "gain" + n, s.gain);
    s.aTone = std::make_unique<SA> (apvts, "tone" + n, s.tone);
    s.aPres = std::make_unique<SA> (apvts, "pres" + n, s.pres);
    s.aVol  = std::make_unique<SA> (apvts, "vol"  + n, s.vol);
}

void TheKingEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1f26), 0.0f, 0.0f,
                                             juce::Colour (0xff0e0f13), 0.0f, (float) baseH, false));
    g.fillAll();

    auto header = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20).removeFromTop (44);
    g.setColour (gold);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("THE UNICYCLE", header.removeFromLeft (220), juce::Justification::centredLeft);

    for (const auto& r : panels)
    {
        g.setColour (juce::Colour (0x14ffffff));
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (gold.withAlpha (0.25f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
    }
}

void TheKingEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void TheKingEditor::layout()
{
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    auto header = area.removeFromTop (44);
    presets->setBounds (header.removeFromRight (360).withSizeKeepingCentre (360, 28));
    area.removeFromTop (8);

    for (int i = 0; i < 2; ++i)
    {
        auto& s = strips[i];
        panels[i] = area.removeFromTop (190);
        auto inner = panels[i].reduced (14, 10);

        auto head = inner.removeFromTop (28);
        s.title.setBounds (head.removeFromLeft (110));
        s.active.setBounds (head.removeFromLeft (60));
        s.clip.setBounds (head.removeFromRight (170));

        const int w = inner.getWidth() / 4;
        juce::Slider* sl[] { &s.gain, &s.tone, &s.pres, &s.vol };
        juce::Label*  lb[] { &s.gainL, &s.toneL, &s.presL, &s.volL };
        for (int k = 0; k < 4; ++k)
        {
            auto cell = inner.removeFromLeft (w);
            lb[k]->setBounds (cell.removeFromTop (18));
            sl[k]->setBounds (cell);
        }
        area.removeFromTop (10);
    }

    auto r1 = area.removeFromTop (28);
    inTrimL.setBounds (r1.removeFromLeft (110));
    inTrim.setBounds (r1);
    auto r2 = area.removeFromTop (28);
    outTrimL.setBounds (r2.removeFromLeft (110));
    outTrim.setBounds (r2);
}
