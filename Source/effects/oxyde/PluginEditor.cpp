#include "PluginEditor.h"

namespace { const juce::Colour rust { 0xffd9773a }; }

void OxydeReelView::tick()
{
    const int sp = (int) proc.apvts.getRawParameterValue ("speed")->load();
    angle += 0.05f * (float) oxyde::speedIps (sp) / 7.5f;
    if (angle > juce::MathConstants<float>::twoPi) angle -= juce::MathConstants<float>::twoPi;
    auto fall = [] (float& shown, float peak) { const float db = juce::Decibels::gainToDecibels (peak, -40.0f); shown += (db - shown) * (db > shown ? 0.4f : 0.08f); };
    fall (inDb, proc.inPeak.exchange (0.0f));
    fall (outDb, proc.outPeak.exchange (0.0f));
    repaint();
}

void OxydeReelView::drawReel (juce::Graphics& g, juce::Point<float> c, float radius, float a, float fill)
{
    g.setColour (juce::Colour (0xff3a2c22));
    g.fillEllipse (juce::Rectangle<float> (radius * 2 * fill, radius * 2 * fill).withCentre (c));      // the tape pack
    g.setColour (juce::Colour (0xffb8b8bc));
    g.drawEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c), 2.0f);
    for (int k = 0; k < 3; ++k)
    {
        juce::Path spoke;
        spoke.addRoundedRectangle (-4.0f, -radius * 0.95f, 8.0f, radius * 0.7f, 3.0f);
        g.setColour (juce::Colour (0xffcfcfd4));
        g.fillPath (spoke, juce::AffineTransform::rotation (a + (float) k * juce::MathConstants<float>::twoPi / 3.0f).translated (c));
    }
    g.setColour (juce::Colour (0xff1a1a1d));
    g.fillEllipse (juce::Rectangle<float> (radius * 0.35f, radius * 0.35f).withCentre (c));
}

void OxydeReelView::drawVu (juce::Graphics& g, juce::Rectangle<float> r, float db, const juce::String& label)
{
    g.setColour (juce::Colour (0xfff1e2b8));
    g.fillRoundedRectangle (r, 6.0f);
    const auto pivot = juce::Point<float> (r.getCentreX(), r.getBottom() + r.getHeight() * 0.35f);
    const float len = r.getHeight() * 1.05f;
    g.setColour (juce::Colour (0xff3b2f20));
    for (int d : { -20, -10, -7, -5, -3, -1, 0, 1, 3 })
    {
        const float t = juce::jlimit (0.0f, 1.0f, ((float) d + 20.0f) / 23.0f), ang = -0.75f + 1.5f * t;
        const auto p1 = pivot + juce::Point<float> (std::sin (ang), -std::cos (ang)) * len * 0.82f;
        const auto p2 = pivot + juce::Point<float> (std::sin (ang), -std::cos (ang)) * len * 0.9f;
        g.setColour (d >= 0 ? juce::Colour (0xffc0392b) : juce::Colour (0xff3b2f20));
        g.drawLine ({ p1, p2 }, 1.5f);
    }
    // 0 VU = -18 dBFS
    const float vu = db + 18.0f, t = juce::jlimit (0.0f, 1.0f, (vu + 20.0f) / 23.0f), ang = -0.75f + 1.5f * t;
    g.setColour (juce::Colours::black);
    g.drawLine ({ pivot, pivot + juce::Point<float> (std::sin (ang), -std::cos (ang)) * len * 0.92f }, 1.6f);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (label, r.removeFromBottom (18.0f), juce::Justification::centred);
}

void OxydeReelView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff1d1c1f));
    g.fillRoundedRectangle (b, 8.0f);
    const float radius = b.getHeight() * 0.36f;
    const auto c1 = juce::Point<float> (b.getX() + radius + 24.0f, b.getCentreY() - 6.0f);
    const auto c2 = juce::Point<float> (c1.x + radius * 2.0f + 40.0f, c1.y);
    // the tape path between the reels, past the heads
    g.setColour (juce::Colour (0xff3a2c22));
    g.drawLine (c1.x, c1.y + radius * 0.8f, c2.x, c2.y + radius * 0.55f, 3.0f);
    drawReel (g, c1, radius, angle, 0.8f);
    drawReel (g, c2, radius, angle * 1.3f, 0.55f);
    const int m = (int) proc.apvts.getRawParameterValue ("machine")->load();
    const int sp = (int) proc.apvts.getRawParameterValue ("speed")->load();
    g.setColour (rust);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (juce::String (oxyde::machineName (m)).toUpperCase() + "   " + oxyde::speedName (sp),
                juce::Rectangle<float> (b.getX() + 16.0f, b.getBottom() - 26.0f, c2.x + radius - b.getX(), 20.0f), juce::Justification::centred);

    auto vu = b.withTrimmedLeft (c2.x + radius + 30.0f - b.getX()).reduced (12.0f, 20.0f);
    const float w = (vu.getWidth() - 12.0f) / 2.0f;
    drawVu (g, vu.removeFromLeft (w).withSizeKeepingCentre (w, juce::jmin (vu.getHeight(), w * 0.7f)), inDb, "IN");
    vu.removeFromLeft (12.0f);
    drawVu (g, vu.withSizeKeepingCentre (w, juce::jmin (vu.getHeight(), w * 0.7f)), outDb, "OUT");
}

OxydeEditor::OxydeEditor (OxydeProcessor& p)
    : AudioProcessorEditor (&p), processor (p), reels (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (reels);

    setupKnob (drive,   "drive",   "DRIVE",     " dB");
    setupKnob (bias,    "bias",    "BIAS",      " %");
    setupKnob (bump,    "bump",    "HEAD BUMP", " %");
    setupKnob (wow,     "wow",     "WOW",       " %");
    setupKnob (flutter, "flutter", "FLUTTER",   " %");
    setupKnob (hiss,    "hiss",    "HISS",      " %");
    setupKnob (mix,     "mix",     "MIX",       " %");
    setupKnob (output,  "output",  "OUTPUT",    " dB");
    bias.s.setTooltip ("Under-biased (left): brighter and grittier.  Over-biased (right): darker, cleaner, more headroom.");

    for (int i = 0; i < oxyde::kNumMachines; ++i) machineBox.addItem (oxyde::machineName (i), i + 1);
    machineBox.setTooltip ("Machine style (each a character, not a copy of any one maker's machine)");
    content.addAndMakeVisible (machineBox);
    machineAtt = std::make_unique<CA> (processor.apvts, "machine", machineBox);

    for (int i = 0; i < oxyde::kNumSpeeds; ++i)
    {
        auto* b = speedBtns.add (new juce::TextButton (oxyde::speedName (i)));
        b->setColour (juce::TextButton::buttonOnColourId, rust.darker (0.4f));
        b->onClick = [this, i]
        {
            if (auto* prm = processor.apvts.getParameter ("speed"))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
                prm->endChangeGesture();
            }
            syncSpeed();
        };
        content.addAndMakeVisible (b);
    }
    syncSpeed();
    autoGain.setTooltip ("Turns the output down as you drive the tape, so DRIVE changes the sound and not the loudness");
    content.addAndMakeVisible (autoGain);
    autoAtt = std::make_unique<BA> (processor.apvts, "autogain", autoGain);

    {
        juce::StringArray factory;
        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
        presets = std::make_unique<ufx::PresetBar> (processor, "Oxyde", factory, [this] (int i) { processor.applyPreset (i); syncSpeed(); });
        content.addAndMakeVisible (*presets);
    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (30);
}

OxydeEditor::~OxydeEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void OxydeEditor::syncSpeed()
{
    const int s = (int) processor.apvts.getRawParameterValue ("speed")->load();
    for (int i = 0; i < speedBtns.size(); ++i) speedBtns[i]->setToggleState (i == s, juce::dontSendNotification);
}

void OxydeEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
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

void OxydeEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff141316)); }

void OxydeEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 12);
    auto top = r.removeFromTop (34);
    presets->setBounds (top.removeFromRight (340).withSizeKeepingCentre (340, 28));
    top.removeFromRight (10);
    machineBox.setBounds (top.removeFromRight (190));
    top.removeFromRight (10);
    autoGain.setBounds (top.removeFromLeft (110));
    r.removeFromTop (8);
    reels.setBounds (r.removeFromTop (220));
    r.removeFromTop (10);
    auto speeds = r.removeFromTop (30);
    const int bw = speeds.getWidth() / oxyde::kNumSpeeds - 8;
    for (auto* b : speedBtns) { b->setBounds (speeds.removeFromLeft (bw)); speeds.removeFromLeft (8); }
    r.removeFromTop (10);
    const int cw = r.getWidth() / 8;
    for (Knob* k : { &drive, &bias, &bump, &wow, &flutter, &hiss, &mix, &output })
    {
        auto c = r.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
}
