#include "PluginEditor.h"

namespace
{
    const juce::Colour teal { 0xff35c8b4 }, amber { 0xffe8a33d }, slate { 0xff8a8f99 };
    constexpr float minDb = -110.0f, maxDb = -10.0f;
}

//==============================================================================
float QuietSpectrumView::xOf (double hz) const
{
    return (float) (std::log (juce::jlimit (20.0, 20000.0, hz) / 20.0) / std::log (1000.0)) * (float) getWidth();
}
double QuietSpectrumView::hzOf (float x) const { return 20.0 * std::pow (1000.0, juce::jlimit (0.0, 1.0, (double) x / (double) getWidth())); }
float QuietSpectrumView::yOf (float db) const
{
    return juce::jmap (juce::jlimit (minDb, maxDb, db), minDb, maxDb, (float) getHeight() - 4.0f, 4.0f);
}

void QuietSpectrumView::tick()
{
    const auto& d = proc.display();
    const int f = d.frames.load();
    if (f == lastFrames) return;
    lastFrames = f;
    for (int i = 0; i < quiet::kDisplay; ++i)
    {
        auto follow = [] (float& shown, float v, float up, float down) { shown += (v - shown) * (v > shown ? up : down); };
        follow (in[(size_t) i], d.in[(size_t) i].load(), 0.6f, 0.15f);
        follow (out[(size_t) i], d.out[(size_t) i].load(), 0.6f, 0.15f);
        noise[(size_t) i] = d.noise[(size_t) i].load();
        thresh[(size_t) i] = d.thresh[(size_t) i].load();
    }
    repaint();
}

void QuietSpectrumView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff17181c));
    g.fillRoundedRectangle (b, 8.0f);

    // grid
    g.setFont (juce::FontOptions (10.0f));
    for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        const float x = xOf (hz);
        g.setColour (juce::Colour (0x18ffffff));
        g.drawVerticalLine ((int) x, 0.0f, b.getBottom());
        g.setColour (juce::Colour (0x60ffffff));
        g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + "k" : juce::String ((int) hz), (int) x + 3, getHeight() - 16, 30, 14,
                    juce::Justification::left);
    }
    for (float db = -100.0f; db <= -20.0f; db += 20.0f)
    {
        g.setColour (juce::Colour (0x12ffffff));
        g.drawHorizontalLine ((int) yOf (db), 0.0f, b.getRight());
    }

    // the band that is processed
    const float lo = proc.apvts.getRawParameterValue ("low")->load(), hi = proc.apvts.getRawParameterValue ("high")->load();
    const float xl = lo <= 20.5f ? 0.0f : xOf (lo), xh = hi >= 19999.0f ? b.getRight() : xOf (hi);
    g.setColour (juce::Colour (0x0a35c8b4));
    g.fillRect (xl, 0.0f, xh - xl, b.getHeight());
    g.setColour (teal.withAlpha (0.55f));
    if (xl > 0.0f) g.drawVerticalLine ((int) xl, 0.0f, b.getBottom());
    if (xh < b.getRight()) g.drawVerticalLine ((int) xh, 0.0f, b.getBottom());

    auto curve = [this] (const std::array<float, quiet::kDisplay>& v, bool closed)
    {
        juce::Path p;
        for (int i = 0; i < quiet::kDisplay; ++i)
        {
            const float x = xOf (quiet::Display::freqOf (i)), y = yOf (v[(size_t) i]);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        if (closed) { p.lineTo ((float) getWidth(), (float) getHeight()); p.lineTo (0.0f, (float) getHeight()); p.closeSubPath(); }
        return p;
    };
    const bool any = lastFrames > 0;
    if (any)
    {
        g.setColour (slate.withAlpha (0.35f));
        g.fillPath (curve (in, true));
        g.setColour (slate.withAlpha (0.8f));
        g.strokePath (curve (in, false), juce::PathStrokeType (1.0f));
        g.setColour (teal.withAlpha (0.25f));
        g.fillPath (curve (out, true));
        g.setColour (teal);
        g.strokePath (curve (out, false), juce::PathStrokeType (1.6f));
        g.setColour (amber);
        g.strokePath (curve (noise, false), juce::PathStrokeType (1.4f));
        juce::Path dashed;
        const float dash[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, curve (thresh, false), dash, 2);
        g.setColour (amber.withAlpha (0.6f));
        g.fillPath (dashed);
    }

    // legend
    auto leg = b.reduced (10.0f).removeFromTop (14.0f);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    for (auto [c, t] : { std::pair { slate, juce::String ("INPUT") }, std::pair { teal, juce::String ("OUTPUT") },
                         std::pair { amber, juce::String ("NOISE") }, std::pair { amber.withAlpha (0.6f), juce::String ("THRESHOLD") } })
    {
        g.setColour (c);
        g.fillRect (leg.removeFromLeft (12.0f).withSizeKeepingCentre (12.0f, 3.0f));
        leg.removeFromLeft (4.0f);
        g.drawText (t, leg.removeFromLeft (80.0f), juce::Justification::left);
    }
    if (proc.isLearning())
    {
        g.setColour (amber);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("LEARNING THE NOISE...  play only the noise, then press LEARN again", b.reduced (12.0f), juce::Justification::centredTop);
    }
}

void QuietSpectrumView::mouseMove (const juce::MouseEvent& e)
{
    const float lo = proc.apvts.getRawParameterValue ("low")->load(), hi = proc.apvts.getRawParameterValue ("high")->load();
    const bool near = std::abs (e.position.x - xOf (lo)) < 6.0f || std::abs (e.position.x - xOf (hi)) < 6.0f;
    setMouseCursor (near ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void QuietSpectrumView::mouseDown (const juce::MouseEvent& e)
{
    const float lo = proc.apvts.getRawParameterValue ("low")->load(), hi = proc.apvts.getRawParameterValue ("high")->load();
    const float dl = std::abs (e.position.x - xOf (lo)), dh = std::abs (e.position.x - xOf (hi));
    dragging = nullptr;
    if (juce::jmin (dl, dh) < 10.0f) dragging = proc.apvts.getParameter (dl < dh ? "low" : "high");
    if (dragging != nullptr) dragging->beginChangeGesture();
}

void QuietSpectrumView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging != nullptr) dragging->setValueNotifyingHost (dragging->convertTo0to1 ((float) hzOf (e.position.x)));
}

void QuietSpectrumView::mouseUp (const juce::MouseEvent&)
{
    if (dragging != nullptr) dragging->endChangeGesture();
    dragging = nullptr;
}

//==============================================================================
QuietEditor::QuietEditor (QuietProcessor& p)
    : AudioProcessorEditor (&p), processor (p), spectrum (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (spectrum);

    setupKnob (reduction,   "reduction",   "REDUCTION",   " dB");
    setupKnob (sensitivity, "sensitivity", "SENSITIVITY", " dB");
    setupKnob (release,     "release",     "RELEASE",     " ms");
    setupKnob (smoothing,   "smoothing",   "SMOOTHING",   " %");
    setupKnob (low,         "low",         "LOW",         "");
    setupKnob (high,        "high",        "HIGH",        "");
    setupKnob (mix,         "mix",         "MIX",         " %");
    setupKnob (output,      "output",      "OUTPUT",      " dB");
    reduction.s.setTooltip ("How far the noise is turned down");
    sensitivity.s.setTooltip ("How far above the noise a sound must be to pass untouched. Higher removes more (and risks the quiet parts of the source)");
    release.s.setTooltip ("How fast a frequency closes again after a sound stops: longer keeps tails and reverb, shorter is tighter");
    smoothing.s.setTooltip ("Smooths the reduction to avoid watery, twittering artefacts. Lower reacts faster");
    low.s.setTooltip ("Only frequencies above this are processed (20 Hz = no limit). You can also drag the edge on the spectrum");
    high.s.setTooltip ("Only frequencies below this are processed (20 kHz = no limit). You can also drag the edge on the spectrum");

    learnBtn.setClickingTogglesState (true);
    learnBtn.setColour (juce::TextButton::buttonOnColourId, amber.darker (0.3f));
    learnBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2b31));
    learnBtn.setTooltip ("Press, play a few seconds of only the noise (hum, hiss, room tone), press again. The print is saved with the session");
    learnBtn.onClick = [this] { processor.setLearning (learnBtn.getToggleState()); };
    content.addAndMakeVisible (learnBtn);
    clearBtn.setTooltip ("Forget the noise print (Adaptive keeps working)");
    clearBtn.onClick = [this] { learnBtn.setToggleState (false, juce::dontSendNotification); processor.setLearning (false); processor.clearPrint(); };
    content.addAndMakeVisible (clearBtn);
    printLabel.setFont (juce::FontOptions (12.0f));
    printLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (printLabel);
    meterLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    meterLabel.setJustificationType (juce::Justification::centredRight);
    meterLabel.setColour (juce::Label::textColourId, teal);
    meterLabel.setTooltip ("Average reduction across the band right now");
    content.addAndMakeVisible (meterLabel);

    for (int i = 0; i < quiet::kNumModes; ++i) modeBox.addItem (quiet::modeName (i), i + 1);
    modeBox.setTooltip ("Noise print: what you learned.  Adaptive: follows the quietest level in each band by itself (good for "
                        "changing noise; very long held notes can slowly be taken for noise).  Print + adaptive: the louder of the two");
    content.addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<CA> (processor.apvts, "mode", modeBox);

    linkBtn.setTooltip ("Both sides get the same reduction, so the stereo image does not move");
    listenBtn.setTooltip ("Hear only what is being removed: if you hear the source in it, lower Sensitivity or Reduction");
    content.addAndMakeVisible (linkBtn);
    content.addAndMakeVisible (listenBtn);
    linkAtt = std::make_unique<BA> (processor.apvts, "link", linkBtn);
    listenAtt = std::make_unique<BA> (processor.apvts, "listen", listenBtn);

    {
        juce::StringArray factory;
        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
        presets = std::make_unique<ufx::PresetBar> (processor, "Quiet On The Set", factory, [this] (int i) { processor.applyPreset (i); });
        content.addAndMakeVisible (*presets);
    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    timerCallback();
    startTimerHz (30);
}

QuietEditor::~QuietEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void QuietEditor::timerCallback()
{
    // The first time the window is really on screen, bring it to the front: in the standalone app the whole window, inside
    // The Workshop the effect panel above its neighbours. In a plugin host the host owns the window, so it is left alone.
    if (! broughtToFront && isShowing())
    {
        broughtToFront = true;
        toFront (false);
        if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
            if (auto* top = getTopLevelComponent())
            {
                top->toFront (true);
                if (auto* peer = top->getPeer()) peer->grabFocus();
            }
    }

    spectrum.tick();
    const bool learning = processor.isLearning();
    if (learnBtn.getToggleState() != learning) learnBtn.setToggleState (learning, juce::dontSendNotification);
    learnBtn.setButtonText (learning ? ((++blink / 15) % 2 ? "STOP" : "LEARNING") : "LEARN");
    printLabel.setText (learning ? "Listening to the noise..."
                                 : (processor.hasPrint() ? "Noise print stored" : "No noise print (Adaptive in use)"),
                        juce::dontSendNotification);
    const float r = processor.display().reductionDb.load();
    shownReduction += (r - shownReduction) * 0.2f;
    meterLabel.setText ("-" + juce::String (shownReduction, 1) + " dB", juce::dontSendNotification);
}

void QuietEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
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

void QuietEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff121316));
    const float scale = (float) getWidth() / (float) baseW;
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setColour (teal);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("QUIET ON THE SET", 24, 12, 260, 34, juce::Justification::centredLeft);
}

void QuietEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 12);
    auto top = r.removeFromTop (34);
    top.removeFromLeft (230);
    presets->setBounds (top.removeFromRight (340).withSizeKeepingCentre (340, 28));
    top.removeFromRight (10);
    modeBox.setBounds (top.removeFromRight (170).withSizeKeepingCentre (170, 28));
    r.removeFromTop (8);

    auto bar = r.removeFromTop (34);
    learnBtn.setBounds (bar.removeFromLeft (120));
    bar.removeFromLeft (8);
    clearBtn.setBounds (bar.removeFromLeft (96));
    bar.removeFromLeft (10);
    meterLabel.setBounds (bar.removeFromRight (110));
    listenBtn.setBounds (bar.removeFromRight (140));
    linkBtn.setBounds (bar.removeFromRight (110));
    printLabel.setBounds (bar);
    r.removeFromTop (8);

    spectrum.setBounds (r.removeFromTop (290));
    r.removeFromTop (10);
    const int cw = r.getWidth() / 8;
    for (Knob* k : { &reduction, &sensitivity, &release, &smoothing, &low, &high, &mix, &output })
    {
        auto c = r.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
}
