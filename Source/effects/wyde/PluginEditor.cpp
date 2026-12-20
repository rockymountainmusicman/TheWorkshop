#include "PluginEditor.h"

namespace { const juce::Colour mint { 0xff4fd6a8 }; }

void FieldView::drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float v, const juce::String& label, juce::Colour c)
{
    g.setColour (juce::Colour (0xff0a1512));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colour (0x33ffffff));
    g.drawVerticalLine ((int) r.getCentreX(), r.getY(), r.getBottom());
    const float x = r.getCentreX() + v * r.getWidth() * 0.5f;
    auto bar = juce::Rectangle<float> (juce::jmin (x, r.getCentreX()), r.getY() + 3.0f, std::abs (x - r.getCentreX()), r.getHeight() - 6.0f);
    g.setColour (v < 0.0f ? juce::Colour (0xffff6b5e) : c);
    g.fillRoundedRectangle (bar, 2.0f);
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (label, r.toNearestInt().reduced (6, 0), juce::Justification::centredLeft);
    g.drawText (juce::String (v, 2), r.toNearestInt().reduced (6, 0), juce::Justification::centredRight);
}

void FieldView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b1512));
    g.fillRoundedRectangle (b, 8.0f);

    auto top = b.reduced (12.0f);
    auto meters = top.removeFromBottom (54.0f);
    const float width = proc.apvts.getRawParameterValue ("width")->load() / 200.0f;

    // the field: outline is the widest possible picture, the glow shows the current width
    const auto c = top.getCentre();
    const float hMax = top.getHeight() * 0.48f, wMax = top.getWidth() * 0.46f;
    g.setColour (juce::Colour (0x22ffffff));
    g.drawEllipse (c.x - wMax, c.y - hMax, wMax * 2.0f, hMax * 2.0f, 1.0f);
    g.drawVerticalLine ((int) c.x, top.getY(), top.getBottom());
    g.drawHorizontalLine ((int) c.y, top.getX(), top.getRight());
    for (int i = 4; i >= 1; --i)
    {
        const float s = (float) i / 4.0f;
        const float ww = wMax * width * s, hh = hMax * (0.55f + 0.45f * s);
        g.setColour (mint.withAlpha (0.05f + 0.07f * (4 - i)));
        g.fillEllipse (c.x - ww, c.y - hh, ww * 2.0f, hh * 2.0f);
    }
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("L", (int) top.getX(), (int) c.y - 8, 20, 16, juce::Justification::left);
    g.drawText ("R", (int) top.getRight() - 20, (int) c.y - 8, 20, 16, juce::Justification::right);

    auto m1 = meters.removeFromTop (24.0f);
    meters.removeFromTop (6.0f);
    drawMeter (g, m1, proc.corrIn.load(), "IN  correlation", juce::Colours::lightgrey);
    drawMeter (g, meters, proc.corrOut.load(), "OUT correlation", mint);
}

TheWydeEditor::TheWydeEditor (TheWydeProcessor& p)
    : AudioProcessorEditor (&p), processor (p), field (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (field);

    setupKnob (width,  "width",  "WIDTH",     " %");
    setupKnob (mid,    "mid",    "MID",       " dB");
    setupKnob (side,   "side",   "SIDE",      " dB");
    setupKnob (bass,   "bass",   "BASS MONO", " Hz");
    setupKnob (air,    "air",    "AIR",       " dB");
    setupKnob (spread, "spread", "SPREAD",    " %");
    setupKnob (output, "output", "OUTPUT",    " dB");

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        presets = std::make_unique<ufx::PresetBar> (processor, "TheWyde", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (20);
}

TheWydeEditor::~TheWydeEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TheWydeEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    k.s.setTextValueSuffix (suffix);
    content.addAndMakeVisible (k.s);

    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (k.l);

    k.att = std::make_unique<SA> (processor.apvts, id, k.s);
}

void TheWydeEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff0f1714)); }

void TheWydeEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 18);
    presets->setBounds (r.removeFromTop (34).removeFromRight (400).withSizeKeepingCentre (400, 28));
    r.removeFromTop (8);
    field.setBounds (r.removeFromTop (230));
    r.removeFromTop (14);

    const int cellW = r.getWidth() / 7;
    for (Knob* k : { &width, &mid, &side, &bass, &air, &spread, &output })
    {
        auto c = r.removeFromLeft (cellW);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
}
