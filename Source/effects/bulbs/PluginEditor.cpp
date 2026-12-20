#include "PluginEditor.h"

namespace
{
    const juce::Colour amber { 0xffffa63d };
    const char* const tubeLabels[6] = { "12AU7", "KT66", "ECC83", "6V6", "KT88", "EL34" };
}

//==============================================================================
void BulbCurveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff120d08));
    g.fillRoundedRectangle (b, 6.0f);

    auto xFor = [&] (double x) { return b.getCentreX() + b.getWidth() * 0.5f * (float) (x / 1.5); };
    auto yFor = [&] (double y) { return b.getCentreY() - b.getHeight() * 0.5f * (float) (y / 1.5); };

    g.setColour (juce::Colour (0x22ffffff));
    for (double v : { -1.0, 0.0, 1.0 })
    {
        g.drawVerticalLine ((int) xFor (v), b.getY(), b.getBottom());
        g.drawHorizontalLine ((int) yFor (v), b.getX(), b.getRight());
    }

    const auto op = bulbs::makeOperating (proc.readTubeParams());
    juce::Path p;
    const int steps = juce::jmax (60, (int) b.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double x = -1.5 + 3.0 * i / steps;
        const float px = xFor (x), py = yFor (bulbs::transfer (x, op));
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.setColour (amber);
    g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
BulbSelector::BulbSelector (juce::RangedAudioParameter& param)
    : attachment (param, [this] (float v) { selected = juce::jlimit (0, 5, juce::roundToInt (v)); repaint(); })
{
    attachment.sendInitialUpdate();
}

juce::Rectangle<float> BulbSelector::cellFor (int i) const
{
    const float w = (float) getWidth() / 6.0f;
    return { w * (float) i, 0.0f, w, (float) getHeight() };
}

int BulbSelector::indexAt (juce::Point<float> pt) const
{
    return juce::jlimit (0, 5, (int) (pt.x / ((float) getWidth() / 6.0f)));
}

void BulbSelector::mouseDown (const juce::MouseEvent& e)
{
    const int i = indexAt (e.position);
    attachment.setValueAsCompleteGesture ((float) i);
}

void BulbSelector::paint (juce::Graphics& g)
{
    for (int i = 0; i < 6; ++i)
    {
        auto cell = cellFor (i).reduced (6.0f, 2.0f);
        const bool on = (i == selected);
        const float cx = cell.getCentreX();

        // socket base
        auto base = juce::Rectangle<float> (cx - 20.0f, cell.getBottom() - 50.0f, 40.0f, 22.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5148), base.getX(), 0.0f,
                                                 juce::Colour (0xff211d19), base.getRight(), 0.0f, false));
        g.fillRoundedRectangle (base, 4.0f);
        g.setColour (juce::Colour (0x66000000));
        for (int k = 0; k < 3; ++k) g.drawHorizontalLine ((int) base.getY() + 6 + k * 5, base.getX() + 3.0f, base.getRight() - 3.0f);

        // glass: pentodes and power tubes are tall "ST" shapes, small signal tubes are rounder
        const bool small = (i == 0 || i == 2);
        const float gh = small ? 92.0f : 112.0f, gw = small ? 54.0f : 60.0f;
        juce::Rectangle<float> glass (cx - gw * 0.5f, base.getY() - gh + 6.0f, gw, gh);

        juce::Path env;
        env.addRoundedRectangle (glass.getX(), glass.getY(), glass.getWidth(), glass.getHeight(), gw * 0.5f, gw * 0.5f, true, true, false, false);

        const float lit = on ? juce::jlimit (0.35f, 1.0f, 0.55f + glow * 1.6f) : 0.0f;
        if (on)
        {
            g.setColour (amber.withAlpha (0.18f * lit));
            g.fillEllipse (glass.expanded (16.0f));
            g.setColour (amber.withAlpha (0.12f * lit));
            g.fillEllipse (glass.expanded (30.0f));
        }
        g.setGradientFill (juce::ColourGradient (on ? amber.withAlpha (0.20f + 0.45f * lit) : juce::Colour (0x22ffffff), cx, glass.getBottom(),
                                                 on ? juce::Colour (0x55ffeccc) : juce::Colour (0x10ffffff), cx, glass.getY(), false));
        g.fillPath (env);
        g.setColour (juce::Colour (on ? 0xaaffd9a0 : 0x44ffffff));
        g.strokePath (env, juce::PathStrokeType (1.6f));

        // internals: plate, grid and a hot filament
        auto plate = juce::Rectangle<float> (cx - gw * 0.28f, glass.getY() + gh * 0.28f, gw * 0.56f, gh * 0.5f);
        g.setColour (juce::Colour (on ? 0xff6b5a46 : 0xff3b3a3c));
        g.fillRoundedRectangle (plate, 3.0f);
        g.setColour (juce::Colour (0x55000000));
        g.drawVerticalLine ((int) cx, plate.getY(), plate.getBottom());
        g.setColour (on ? amber.withAlpha (0.55f + 0.45f * lit) : juce::Colour (0xff55504a));
        g.fillRoundedRectangle (cx - 2.0f, plate.getY() + 6.0f, 4.0f, plate.getHeight() - 12.0f, 2.0f);

        // glass highlight
        g.setColour (juce::Colour (0x30ffffff));
        g.fillRoundedRectangle (glass.getX() + 6.0f, glass.getY() + 10.0f, 5.0f, glass.getHeight() * 0.45f, 2.5f);

        g.setColour (on ? juce::Colours::white : juce::Colours::lightgrey.withAlpha (0.7f));
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (tubeLabels[i], (int) cell.getX(), (int) base.getBottom() + 2, (int) cell.getWidth(), 18, juce::Justification::centred);
    }
}

//==============================================================================
TheBulbsEditor::TheBulbsEditor (TheBulbsProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      selector (*p.apvts.getParameter ("tube")), curve (p)
{
    setLookAndFeel (&look);

    content.addAndMakeVisible (selector);
    content.addAndMakeVisible (curve);

    setupKnob (drive,  "drive",  "DRIVE",     "");
    setupKnob (bias,   "bias",   "BIAS",      "");
    setupKnob (mix,    "mix",    "MIX",       " %");
    setupKnob (hp,     "hp",     "HIGH-PASS", " Hz");
    setupKnob (lp,     "lp",     "LOW-PASS",  " Hz");
    setupKnob (output, "output", "OUTPUT",    " dB");

    modeBox.addItemList ({ "Triode", "Pentode" }, 1);
    content.addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<CA> (processor.apvts, "mode", modeBox);
    modeLabel.setText ("WIRING", juce::dontSendNotification);
    modeLabel.setJustificationType (juce::Justification::centred);
    modeLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    modeLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (modeLabel);

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        presets = std::make_unique<ufx::PresetBar> (processor, "TheBulbs", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (20);
}

TheBulbsEditor::~TheBulbsEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TheBulbsEditor::timerCallback()
{
    const float pk = processor.outPeak.load();
    selector.setGlow (juce::jlimit (0.0f, 1.0f, pk));
    curve.repaint();
}

void TheBulbsEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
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

void TheBulbsEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff17120d));
}

void TheBulbsEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 18);
    auto top = r.removeFromTop (34);
    presets->setBounds (top.removeFromRight (440));

    r.removeFromTop (6);
    selector.setBounds (r.removeFromTop (190));
    r.removeFromTop (12);

    // lower half: curve on the left, knobs on the right
    auto curveArea = r.removeFromLeft (250);
    curve.setBounds (curveArea.removeFromTop (190));
    r.removeFromLeft (16);

    auto row = r;
    const int cellW = row.getWidth() / 4;
    auto place = [&] (Knob& k, juce::Rectangle<int> c)
    {
        k.l.setBounds (c.removeFromTop (18));
        k.s.setBounds (c);
    };
    auto top4 = row.removeFromTop (row.getHeight() / 2);
    place (drive, top4.removeFromLeft (cellW));
    place (bias,  top4.removeFromLeft (cellW));
    place (mix,   top4.removeFromLeft (cellW));
    place (output, top4);
    place (hp, row.removeFromLeft (cellW));
    place (lp, row.removeFromLeft (cellW));
    auto wiring = row.removeFromLeft (cellW).reduced (10, 0);
    modeLabel.setBounds (wiring.removeFromTop (18));
    modeBox.setBounds (wiring.removeFromTop (30).withTrimmedTop (4));
}
