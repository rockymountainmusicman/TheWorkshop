#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xff3fc1c9 };
    const juce::Colour panelFill { 0x10ffffff };
}

//==============================================================================
void PoolCurveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b1012));
    g.fillRoundedRectangle (b, 6.0f);

    const double fs = juce::jmax (44100.0, proc.getSampleRateForDisplay());
    const double fLo = 20.0, fHi = 20000.0, dbRange = 20.0;
    auto xFor = [&] (double f) { return b.getX() + b.getWidth() * (float) (std::log (f / fLo) / std::log (fHi / fLo)); };
    auto yFor = [&] (double db) { return b.getCentreY() - b.getHeight() * 0.5f * (float) juce::jlimit (-1.0, 1.0, db / dbRange); };

    g.setFont (juce::FontOptions (10.0f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        g.setColour (juce::Colour (0x18ffffff));
        g.drawVerticalLine ((int) xFor (f), b.getY(), b.getBottom());
        g.setColour (juce::Colours::grey);
        g.drawText (f >= 1000.0 ? juce::String (f / 1000.0, f == 1000.0 || f == 2000.0 || f == 5000.0 || f == 10000.0 ? 0 : 1) + "k"
                                : juce::String ((int) f),
                    (int) xFor (f) + 2, (int) b.getBottom() - 14, 34, 12, juce::Justification::left);
    }
    for (double db : { -15.0, -10.0, -5.0, 0.0, 5.0, 10.0, 15.0 })
    {
        g.setColour (db == 0.0 ? juce::Colour (0x44ffffff) : juce::Colour (0x18ffffff));
        g.drawHorizontalLine ((int) yFor (db), b.getX(), b.getRight());
        if (db != 0.0) { g.setColour (juce::Colours::grey); g.drawText (juce::String ((int) db), (int) b.getX() + 3, (int) yFor (db) - 6, 26, 12, juce::Justification::left); }
    }

    const auto s = proc.readSettings();
    juce::Path p;
    const int steps = juce::jmax (50, (int) b.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double f = fLo * std::pow (fHi / fLo, (double) i / steps);
        const float x = xFor (f), y = yFor (pooldeck::responseDb (s, fs, f));
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    juce::Path fill (p);
    fill.lineTo (b.getRight(), b.getCentreY());
    fill.lineTo (b.getX(), b.getCentreY());
    fill.closeSubPath();
    g.setColour (accent.withAlpha (0.16f));
    g.fillPath (fill);
    g.setColour (accent);
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
PoolDeckEditor::PoolDeckEditor (PoolDeckProcessor& p)
    : AudioProcessorEditor (&p), processor (p), curve (p)
{
    setLookAndFeel (&look);

    content.addAndMakeVisible (curve);
    content.addAndMakeVisible (passiveOn);
    content.addAndMakeVisible (midsOn);
    aPassive = std::make_unique<BA> (processor.apvts, "passive", passiveOn);
    aMids    = std::make_unique<BA> (processor.apvts, "mids", midsOn);

    setupKnob (lowBoost,  "lowboost",  "LOW BOOST", "");
    setupKnob (lowAtten,  "lowatten",  "LOW ATTEN", "");
    setupKnob (hiBoost,   "hiboost",   "HI BOOST",  "");
    setupKnob (bandwidth, "bw",        "BANDWIDTH", "");
    setupKnob (hiAtten,   "hiatten",   "HI ATTEN",  "");
    setupKnob (midLow,    "midlow",    "LOW PEAK",  "");
    setupKnob (dip,       "dip",       "DIP",       "");
    setupKnob (midHigh,   "midhigh",   "HIGH PEAK", "");
    setupKnob (input,     "input",     "INPUT",     " dB");
    setupKnob (tube,      "tube",      "TUBE",      " %");
    setupKnob (mix,       "mix",       "MIX",       " %");
    setupKnob (output,    "output",    "OUTPUT",    " dB");

    setupSelector (lowFreq,     "lowfreq",     "LOW FREQ",   { "20 Hz", "30 Hz", "60 Hz", "100 Hz" });
    setupSelector (hiFreq,      "hiboostfreq", "BOOST FREQ", { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" });
    setupSelector (hiAttenFreq, "hiattenfreq", "ATTEN FREQ", { "5 kHz", "10 kHz", "20 kHz" });
    setupSelector (midLowFreq,  "midlowfreq",  "PEAK FREQ",  { "200 Hz", "300 Hz", "500 Hz", "700 Hz", "1 kHz" });
    setupSelector (dipFreq,     "dipfreq",     "DIP FREQ",   { "200 Hz", "300 Hz", "500 Hz", "700 Hz", "1 kHz", "1.5 kHz", "2 kHz",
                                                               "3 kHz", "4 kHz", "5 kHz", "7 kHz" });
    setupSelector (midHighFreq, "midhighfreq", "PEAK FREQ",  { "1.5 kHz", "2 kHz", "3 kHz", "4 kHz", "5 kHz" });

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        presets = std::make_unique<ufx::PresetBar> (processor, "The Pool Deck EQ", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (15);
}

PoolDeckEditor::~PoolDeckEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PoolDeckEditor::timerCallback() { curve.repaint(); }

void PoolDeckEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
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

void PoolDeckEditor::setupSelector (Selector& sel, const juce::String& id, const juce::String& title, const juce::StringArray& items)
{
    sel.box.addItemList (items, 1);
    content.addAndMakeVisible (sel.box);
    sel.l.setText (title, juce::dontSendNotification);
    sel.l.setJustificationType (juce::Justification::centred);
    sel.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    sel.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (sel.l);
    sel.att = std::make_unique<CA> (processor.apvts, id, sel.box);
}

//==============================================================================
void PoolDeckEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0f1a1c), 0.0f, 0.0f,
                                             juce::Colour (0xff070b0c), 0.0f, (float) baseH, false));
    g.fillAll();

    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("THE POOL DECK EQ", juce::Rectangle<int> (20, 14, 420, 44), juce::Justification::centredLeft);

    auto panel = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (panelFill);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (accent.withAlpha (0.25f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        if (title.isNotEmpty())
        {
            g.setColour (accent.withAlpha (0.8f));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (title, r.getX() + 14, r.getY() + 4, 260, 14, juce::Justification::centredLeft);
        }
    };
    panel (curvePanel, {});
    panel (passivePanel, "PASSIVE-STYLE LOW / HIGH PROGRAM EQ");
    panel (midPanel, "TUBE MID-RANGE EQ");
    panel (levelPanel, "TUBE & LEVELS");
}

void PoolDeckEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void PoolDeckEditor::layout()
{
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    auto header = area.removeFromTop (44);
    presets->setBounds (header.removeFromRight (370).withSizeKeepingCentre (370, 28));
    header.removeFromRight (10);
    midsOn.setBounds (header.removeFromRight (120).withSizeKeepingCentre (120, 28));
    passiveOn.setBounds (header.removeFromRight (160).withSizeKeepingCentre (160, 28));
    area.removeFromTop (8);

    curvePanel = area.removeFromTop (170);
    curve.setBounds (curvePanel.reduced (8));
    area.removeFromTop (8);

    // passive section: 5 knobs + 3 selectors, 8 cells
    passivePanel = area.removeFromTop (158);
    {
        auto in = passivePanel.reduced (14, 8);
        in.removeFromTop (12);
        const int w = in.getWidth() / 8;
        auto knob = [&] (Knob& k) { auto c = in.removeFromLeft (w); k.l.setBounds (c.removeFromTop (16)); k.s.setBounds (c); };
        auto sel = [&] (Selector& x)
        {
            auto c = in.removeFromLeft (w).reduced (4, 0);
            x.l.setBounds (c.removeFromTop (16));
            x.box.setBounds (c.withTrimmedTop (38).withHeight (28));
        };
        knob (lowBoost); knob (lowAtten); sel (lowFreq);
        knob (hiBoost);  knob (bandwidth); sel (hiFreq);
        knob (hiAtten);  sel (hiAttenFreq);
    }
    area.removeFromTop (8);

    // mid section (left) and levels (right)
    auto bottom = area;
    midPanel = bottom.removeFromLeft (610);
    bottom.removeFromLeft (8);
    levelPanel = bottom;
    {
        auto in = midPanel.reduced (14, 8);
        in.removeFromTop (12);
        const int w = in.getWidth() / 6;
        auto knob = [&] (Knob& k) { auto c = in.removeFromLeft (w); k.l.setBounds (c.removeFromTop (16)); k.s.setBounds (c); };
        auto sel = [&] (Selector& x)
        {
            auto c = in.removeFromLeft (w).reduced (4, 0);
            x.l.setBounds (c.removeFromTop (16));
            x.box.setBounds (c.withTrimmedTop (38).withHeight (28));
        };
        knob (midLow); sel (midLowFreq); knob (dip); sel (dipFreq); knob (midHigh); sel (midHighFreq);
    }
    {
        auto in = levelPanel.reduced (10, 8);
        in.removeFromTop (12);
        const int w = in.getWidth() / 4;
        for (auto* k : { &input, &tube, &mix, &output })
        {
            auto c = in.removeFromLeft (w);
            k->l.setBounds (c.removeFromTop (16));
            k->s.setBounds (c);
        }
    }
}
