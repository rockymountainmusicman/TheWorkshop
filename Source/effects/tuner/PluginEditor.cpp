#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xff4cc38a };
}

TunerFxEditor::TunerFxEditor (TunerFxProcessor& p)
    : AudioProcessorEditor (&p), processor (p), samples (8192, 0.0f)
{
    setLookAndFeel (&look);

    refSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    refSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, 22);
    refSlider.setTextValueSuffix (" Hz");
    refSlider.setDoubleClickReturnValue (true, 440.0);
    content.addAndMakeVisible (refSlider);
    refAtt = std::make_unique<SA> (processor.apvts, "ref", refSlider);

    refLabel.setText ("REFERENCE PITCH   (micro tune, A = 430 - 444 Hz)", juce::dontSendNotification);
    refLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    refLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (refLabel);

    minus.onClick = [this] { nudgeReference (-1.0f); };
    plus.onClick  = [this] { nudgeReference (1.0f); };
    reset.onClick = [this] { refSlider.setValue (440.0, juce::sendNotificationSync); };
    minus.setTooltip ("Lower the reference by 1 Hz");
    plus.setTooltip ("Raise the reference by 1 Hz");
    reset.setTooltip ("Back to A = 440 Hz");
    for (auto* b : { &minus, &plus, &reset }) content.addAndMakeVisible (*b);

    {
        static constexpr float refs[] = { 440.0f, 442.0f, 444.0f, 432.0f, 430.0f };
        presets = std::make_unique<ufx::PresetBar> (processor, "The U-Tuner",
            juce::StringArray { "Concert A 440", "Orchestra A 442", "Bright A 444", "Low A 432", "Low A 430" },
            [this] (int i) { if (i >= 0 && i < 5) refSlider.setValue (refs[i], juce::sendNotificationSync); });
        content.addAndMakeVisible (*presets);
    }

    outLabel.setText ("OUTPUT", juce::dontSendNotification);
    outLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    outLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (outLabel);
    thruBtn.setTooltip ("Keep hearing yourself while the tuner is on: the audio passes through untouched");
    muteBtn.setTooltip ("Mute the output while the tuner is on (silent tuning, like a tuner pedal)");
    for (auto* b : { &thruBtn, &muteBtn })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, accent.darker (0.3f));
        content.addAndMakeVisible (*b);
    }
    thruBtn.onClick = [this] { setMute (false); };
    muteBtn.onClick = [this] { setMute (true); };
    syncMute();

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 3, baseH * 3);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (25);
}

TunerFxEditor::~TunerFxEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TunerFxEditor::setMute (bool m)
{
    if (auto* p = processor.apvts.getParameter ("mute"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (m ? 1.0f : 0.0f);
        p->endChangeGesture();
    }
    syncMute();
}

void TunerFxEditor::syncMute()
{
    const bool m = processor.apvts.getRawParameterValue ("mute")->load() > 0.5f;
    thruBtn.setToggleState (! m, juce::dontSendNotification);
    muteBtn.setToggleState (m, juce::dontSendNotification);
}

void TunerFxEditor::nudgeReference (float delta)
{
    refSlider.setValue (juce::jlimit (tunefx::kRefMin, tunefx::kRefMax, (float) refSlider.getValue() + delta),
                        juce::sendNotificationSync);
}

void TunerFxEditor::timerCallback()
{
    syncMute();             // the host or a rig can change it too
    processor.copyLatest (samples.data(), (int) samples.size());
    const auto p = tunefx::detectPitch (samples.data(), (int) samples.size(), processor.getSampleRate());

    if (p.valid && p.clarity > 0.7f)
    {
        const auto n = tunefx::noteFromFrequency (p.freq, (float) refSlider.getValue());
        const bool sameNote = hasPitch && n.midi == noteIndex + 12 * (octave + 1);
        noteIndex = n.index; octave = n.octave; freq = p.freq; cents = n.cents;
        shownCents = sameNote ? shownCents + 0.45f * (cents - shownCents) : cents;
        hasPitch = true;
        missCount = 0;
    }
    else if (hasPitch && ++missCount > 8)
        hasPitch = false;

    repaint();
}

void TunerFxEditor::paint (juce::Graphics& g)
{
    const float s = (float) getWidth() / (float) baseW;
    g.addTransform (juce::AffineTransform::scale (s));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141a17), 0.0f, 0.0f,
                                             juce::Colour (0xff090c0a), 0.0f, (float) baseH, false));
    g.fillAll();

    g.setColour (accent);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("TUNER", 20, 12, 200, 34, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("A = " + juce::String (refSlider.getValue(), 1) + " Hz", 130, 12, 120, 34, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0x10ffffff));
    g.fillRoundedRectangle (display.toFloat(), 10.0f);
    g.setColour (accent.withAlpha (0.25f));
    g.drawRoundedRectangle (display.toFloat().reduced (0.5f), 10.0f, 1.0f);

    const bool inTune = hasPitch && std::abs (shownCents) <= 3.0f;
    const auto lit = inTune ? juce::Colour (0xff3fe07a) : (hasPitch ? juce::Colour (0xffe8b84a) : juce::Colour (0xff4a4f4c));

    // note name
    auto d = display.reduced (14, 8);
    auto top = d.removeFromTop (120);
    g.setColour (lit);
    g.setFont (juce::FontOptions (96.0f, juce::Font::bold));
    g.drawText (hasPitch ? juce::String (tunefx::noteName (noteIndex)) : juce::String ("--"), top.withTrimmedRight (110),
                juce::Justification::centred);
    if (hasPitch)
    {
        g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
        g.drawText (juce::String (octave), top.removeFromRight (130).withTrimmedBottom (50), juce::Justification::centredLeft);
        g.setColour (juce::Colours::lightgrey);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (juce::String (freq, 1) + " Hz", top, juce::Justification::centredBottom);
    }

    // cents scale
    auto bar = d.removeFromTop (56).reduced (10, 8);
    const float cx = (float) bar.getCentreX(), halfW = (float) bar.getWidth() * 0.5f;
    auto xFor = [&] (float c) { return cx + halfW * juce::jlimit (-50.0f, 50.0f, c) / 50.0f; };
    g.setColour (juce::Colour (0xff23282a));
    g.fillRoundedRectangle (bar.toFloat(), 6.0f);
    g.setColour (juce::Colour (0xff2f6f47).withAlpha (0.5f));
    g.fillRect (xFor (-3.0f), (float) bar.getY(), xFor (3.0f) - xFor (-3.0f), (float) bar.getHeight());
    for (int c = -50; c <= 50; c += 10)
    {
        g.setColour (juce::Colours::white.withAlpha (c == 0 ? 0.7f : 0.3f));
        const float h = c == 0 ? (float) bar.getHeight() : (float) bar.getHeight() * 0.4f;
        g.fillRect (xFor ((float) c) - 0.75f, (float) bar.getCentreY() - h * 0.5f, 1.5f, h);
    }
    if (hasPitch)
    {
        g.setColour (lit);
        g.fillRoundedRectangle (xFor (shownCents) - 4.0f, (float) bar.getY() - 4.0f, 8.0f, (float) bar.getHeight() + 8.0f, 3.0f);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText ((shownCents >= 0 ? "+" : "") + juce::String (shownCents, 1) + " cents", d.removeFromTop (30), juce::Justification::centred);
    }
    else
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText ("Play a single note...", d.removeFromTop (30), juce::Justification::centred);
    }
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("flat", bar.withTrimmedTop (bar.getHeight()).translated (0, 2).withHeight (14), juce::Justification::centredLeft);
    g.drawText ("sharp", bar.withTrimmedTop (bar.getHeight()).translated (0, 2).withHeight (14), juce::Justification::centredRight);
}

void TunerFxEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);

    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    presets->setBounds (baseW - 20 - 340, 15, 340, 28);
    area.removeFromTop (44);
    display = area.removeFromTop (226);
    area.removeFromTop (10);
    refLabel.setBounds (area.removeFromTop (18));
    auto row = area.removeFromTop (30);
    reset.setBounds (row.removeFromRight (52)); row.removeFromRight (6);
    plus.setBounds (row.removeFromRight (36));  row.removeFromRight (6);
    minus.setBounds (row.removeFromRight (36)); row.removeFromRight (10);
    refSlider.setBounds (row);
    area.removeFromTop (4);
    auto outRow = area.removeFromTop (26);
    outLabel.setBounds (outRow.removeFromLeft (64));
    const int w = outRow.getWidth() / 2 - 3;
    thruBtn.setBounds (outRow.removeFromLeft (w)); outRow.removeFromLeft (6);
    muteBtn.setBounds (outRow);
}
