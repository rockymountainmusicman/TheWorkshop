#include "PluginEditor.h"

namespace { const juce::Colour brass { 0xffe0b040 }; }

void CommanderMeter::tick()
{
    const float g = proc.grDb.load();
    gr = g < gr ? g : gr + (g - gr) * 0.25f;
    auto fall = [] (float& shown, float peak) { const float db = juce::Decibels::gainToDecibels (peak, -60.0f); shown = db > shown ? db : juce::jmax (db, shown - 1.5f); };
    fall (inDb, proc.inPeak.exchange (0.0f));
    fall (outDb, proc.outPeak.exchange (0.0f));
    repaint();
}

void CommanderMeter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff15130d));
    g.fillRoundedRectangle (b, 8.0f);
    auto r = b.reduced (16.0f, 12.0f);
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("GAIN REDUCTION", r.removeFromTop (16.0f), juce::Justification::centredLeft);
    auto bar = r.removeFromTop (26.0f);
    g.setColour (juce::Colour (0xff0b0a07));
    g.fillRoundedRectangle (bar, 4.0f);
    const float f = juce::jlimit (0.0f, 1.0f, -gr / 30.0f);
    g.setColour (brass);
    g.fillRoundedRectangle (bar.withTrimmedLeft (bar.getWidth() * (1.0f - f)), 4.0f);
    g.setFont (juce::FontOptions (10.5f));
    for (int db : { 0, -3, -6, -10, -15, -20, -30 })
    {
        const float x = bar.getRight() - bar.getWidth() * (float) -db / 30.0f;
        g.setColour (juce::Colours::grey);
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, bar.getBottom() + 2.0f, 28.0f, 14.0f), juce::Justification::centred);
    }
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (juce::String (gr, 1) + " dB", bar.reduced (8.0f, 0.0f), juce::Justification::centredLeft);

    r.removeFromTop (22.0f);
    auto io = r.removeFromTop (14.0f);
    auto drawIo = [&g] (juce::Rectangle<float> a, const juce::String& t, float db)
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (t, a.removeFromLeft (34.0f), juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff0b0a07));
        g.fillRoundedRectangle (a, 3.0f);
        const float ff = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (db > -1.0f ? juce::Colour (0xfff85149) : juce::Colour (0xff3fb950));
        g.fillRoundedRectangle (a.withWidth (a.getWidth() * ff), 3.0f);
    };
    drawIo (io.removeFromLeft (io.getWidth() / 2 - 10.0f), "IN", inDb);
    io.removeFromLeft (20.0f);
    drawIo (io, "OUT", outDb);
}

TheCommanderEditor::TheCommanderEditor (TheCommanderProcessor& p)
    : AudioProcessorEditor (&p), processor (p), meter (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (meter);

    setupKnob (input,     "input",     "INPUT",      " dB");
    setupKnob (threshold, "threshold", "THRESHOLD",  " dB");
    setupKnob (attack,    "attack",    "ATTACK",     " ms");
    setupKnob (release,   "release",   "RELEASE",    " ms");
    setupKnob (colour,    "colour",    "COLOUR",     " %");
    setupKnob (mix,       "mix",       "MIX",        " %");
    setupKnob (output,    "output",    "OUTPUT",     " dB");
    setupKnob (expthr,    "expthr",    "THRESHOLD",  " dB");
    setupKnob (expratio,  "expratio",  "RATIO 1:",   "");
    setupKnob (exprange,  "exprange",  "RANGE",      " dB");
    setupKnob (schpf,     "schpf",     "SC HPF",     " Hz");

    for (auto* t : { &compTitle, &expTitle })
    {
        t->setColour (juce::Label::textColourId, brass);
        t->setFont (juce::FontOptions (13.0f, juce::Font::bold));
        content.addAndMakeVisible (*t);
    }
    compTitle.setText ("FET COMPRESSOR", juce::dontSendNotification);
    expTitle.setText ("EXPANDER", juce::dontSendNotification);

    for (int i = 0; i < cmdr::kNumModes; ++i) modeBox.addItem (cmdr::modeName (i), i + 1);
    modeBox.setTooltip ("Compress: the FET compressor.  Expand: the downward expander.  Compand: both together.");
    content.addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<CA> (processor.apvts, "mode", modeBox);

    for (int i = 0; i < cmdr::kNumRatios; ++i)
    {
        auto* b = ratioBtns.add (new juce::TextButton (cmdr::ratioName (i)));
        b->setColour (juce::TextButton::buttonOnColourId, brass.darker (0.4f));
        b->setTooltip (i == cmdr::kNumRatios - 1 ? "All ratio buttons in: a hard, slamming ratio with extra drive and grit" : "Compression ratio");
        b->onClick = [this, i]
        {
            if (auto* prm = processor.apvts.getParameter ("ratio"))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
                prm->endChangeGesture();
            }
            syncRatio();
        };
        content.addAndMakeVisible (b);
    }
    syncRatio();

    content.addAndMakeVisible (link);
    linkAtt = std::make_unique<BA> (processor.apvts, "link", link);

    {
        juce::StringArray factory;
        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
        presets = std::make_unique<ufx::PresetBar> (processor, "TheCommander", factory, [this] (int i) { processor.applyPreset (i); syncRatio(); });
        content.addAndMakeVisible (*presets);
    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (30);
}

TheCommanderEditor::~TheCommanderEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TheCommanderEditor::timerCallback() { meter.tick(); syncRatio(); }

void TheCommanderEditor::syncRatio()
{
    const int r = (int) processor.apvts.getRawParameterValue ("ratio")->load();
    for (int i = 0; i < ratioBtns.size(); ++i) ratioBtns[i]->setToggleState (i == r, juce::dontSendNotification);
}

void TheCommanderEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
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

void TheCommanderEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1a1710));
    g.setColour (brass);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("TheCommander", juce::Rectangle<int> (24, 12, 300, 34).transformedBy (content.getTransform()), juce::Justification::centredLeft);
}

void TheCommanderEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 12);
    auto top = r.removeFromTop (34);
    presets->setBounds (top.removeFromRight (340).withSizeKeepingCentre (340, 28));
    top.removeFromRight (10);
    modeBox.setBounds (top.removeFromRight (140));
    r.removeFromTop (8);
    meter.setBounds (r.removeFromTop (110));
    r.removeFromTop (10);

    auto ratios = r.removeFromTop (30);
    compTitle.setBounds (ratios.removeFromLeft (150));
    link.setBounds (ratios.removeFromRight (120));
    const int bw = juce::jmin (70, ratios.getWidth() / cmdr::kNumRatios - 6);
    for (auto* b : ratioBtns) { b->setBounds (ratios.removeFromLeft (bw)); ratios.removeFromLeft (6); }
    r.removeFromTop (6);

    auto row1 = r.removeFromTop (150);
    const int cw = row1.getWidth() / 7;
    for (Knob* k : { &input, &threshold, &attack, &release, &colour, &mix, &output })
    {
        auto c = row1.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
    r.removeFromTop (6);
    expTitle.setBounds (r.removeFromTop (20));
    auto row2 = r;
    for (Knob* k : { &expthr, &expratio, &exprange, &schpf })
    {
        auto c = row2.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
}
