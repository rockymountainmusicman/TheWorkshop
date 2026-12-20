#include "PluginEditor.h"

namespace { const juce::Colour violet { 0xff9a86ff }; const juce::Colour pink { 0xffff7ab8 }; }

void TwinWaveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0d0b16));
    g.fillRoundedRectangle (b, 8.0f);

    const float cents = proc.apvts.getRawParameterValue ("detune")->load();
    const float mixv = proc.apvts.getRawParameterValue ("mix")->load() * 0.01f;
    const float lvl = juce::jlimit (0.0f, 1.0f, proc.level.load());
    // cents are shown exaggerated so the beating is visible: 50 cents = about 3 extra cycles across the view
    const float cyc = 6.0f, spread = cents / 50.0f * 3.0f;

    g.setColour (juce::Colour (0x18ffffff));
    g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());

    auto draw = [&] (float extra, juce::Colour c, float alpha)
    {
        juce::Path p;
        const int steps = juce::jmax (80, (int) b.getWidth());
        for (int i = 0; i <= steps; ++i)
        {
            const float u = (float) i / (float) steps;
            const float env = std::sin (juce::MathConstants<float>::pi * u);
            const float y = b.getCentreY() - env * b.getHeight() * (0.18f + 0.12f * lvl)
                              * std::sin (juce::MathConstants<float>::twoPi * (cyc + extra) * u + phase * (1.0f + extra * 0.4f));
            if (i == 0) p.startNewSubPath (b.getX() + u * b.getWidth(), y); else p.lineTo (b.getX() + u * b.getWidth(), y);
        }
        g.setColour (c.withAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    draw (0.0f, juce::Colours::white, 0.35f * (1.0f - mixv * 0.5f));     // dry
    draw (+spread * 0.5f, violet, 0.3f + 0.7f * mixv);
    draw (-spread * 0.5f, pink,   0.3f + 0.7f * mixv);

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.setColour (violet);  g.drawText ("R  -" + juce::String (cents, 1) + " cents", b.toNearestInt().reduced (12, 8), juce::Justification::bottomLeft);
    g.setColour (pink);    g.drawText ("L  +" + juce::String (cents, 1) + " cents", b.toNearestInt().reduced (12, 8), juce::Justification::bottomRight);
}

TheMitchEditor::TheMitchEditor (TheMitchProcessor& p)
    : AudioProcessorEditor (&p), processor (p), waves (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (waves);

    setupKnob (detune, "detune", "DETUNE", " ct");
    setupKnob (delay,  "delay",  "DELAY",  " ms");
    setupKnob (width,  "width",  "WIDTH",  " %");
    setupKnob (mix,    "mix",    "MIX",    " %");
    setupKnob (tone,   "tone",   "TONE",   " Hz");
    setupKnob (output, "output", "OUTPUT", " dB");

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        presets = std::make_unique<ufx::PresetBar> (processor, "TheMitch", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (30);
}

TheMitchEditor::~TheMitchEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TheMitchEditor::timerCallback() { waves.advance (0.12f); }

void TheMitchEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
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

void TheMitchEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff13111d)); }

void TheMitchEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 18);
    presets->setBounds (r.removeFromTop (34).removeFromRight (440));
    r.removeFromTop (8);
    waves.setBounds (r.removeFromTop (190));
    r.removeFromTop (14);

    const int cellW = r.getWidth() / 6;
    for (Knob* k : { &detune, &delay, &width, &mix, &tone, &output })
    {
        auto c = r.removeFromLeft (cellW);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
}
