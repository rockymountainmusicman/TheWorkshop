#include "PluginEditor.h"

namespace
{
    const juce::Colour keeper { 0xff3fd08a };
    const juce::Colour panel  { 0xff101512 };
    const juce::Colour well   { 0xff080b09 };
    const juce::Colour redGr  { 0xfff85149 };
    constexpr int kShownFrames = 400;   // 4 s at one frame per 10 ms

    void setParam (juce::AudioProcessorValueTreeState& s, const char* id, float value)
    {
        if (auto* p = s.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value));
    }
}

//==============================================================================
juce::Rectangle<float> GateDisplay::historyArea() const { return getLocalBounds().toFloat().reduced (10.0f, 10.0f).withTrimmedLeft (30.0f); }
float GateDisplay::dbToY (float db, juce::Rectangle<float> a) const { return juce::jmap (juce::jlimit (kFloorDb, 0.0f, db), 0.0f, kFloorDb, a.getY(), a.getBottom()); }
float GateDisplay::yToDb (float y, juce::Rectangle<float> a) const { return juce::jmap (y, a.getY(), a.getBottom(), 0.0f, kFloorDb); }

void GateDisplay::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (b, 8.0f);
    const auto a = historyArea();
    g.setColour (well);
    g.fillRect (a);

    // grid
    g.setFont (juce::FontOptions (10.0f));
    for (int db = 0; db >= (int) kFloorDb; db -= 12)
    {
        const float y = dbToY ((float) db, a);
        g.setColour (juce::Colour (0x18ffffff));
        g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
        g.setColour (juce::Colours::grey);
        g.drawText (juce::String (db), juce::Rectangle<float> (b.getX() + 4.0f, y - 7.0f, 32.0f, 14.0f), juce::Justification::centredLeft);
    }

    // history: newest on the right
    const int written = proc.framesWritten.load (std::memory_order_acquire);
    const int count = juce::jmin (written, kShownFrames, GateKeeperProcessor::kFrames - 8);
    const float dx = a.getWidth() / (float) kShownFrames;
    juce::Path inP, outP, grP;
    inP.startNewSubPath (a.getRight(), a.getBottom());
    outP.startNewSubPath (a.getRight(), a.getBottom());
    for (int i = 0; i < count; ++i)
    {
        const auto& f = proc.frames[(size_t) ((written - 1 - i) % GateKeeperProcessor::kFrames)];
        const float x = a.getRight() - (float) i * dx;
        inP.lineTo (x, dbToY (f.inDb.load (std::memory_order_relaxed), a));
        outP.lineTo (x, dbToY (f.outDb.load (std::memory_order_relaxed), a));
        const float gr = juce::jmin (f.grDb.load (std::memory_order_relaxed), -kFloorDb);
        const float gy = a.getY() + gr / -kFloorDb * a.getHeight();
        if (i == 0) grP.startNewSubPath (x, gy); else grP.lineTo (x, gy);
    }
    const float xEnd = a.getRight() - (float) juce::jmax (0, count - 1) * dx;
    inP.lineTo (xEnd, a.getBottom()); inP.closeSubPath();
    outP.lineTo (xEnd, a.getBottom()); outP.closeSubPath();
    g.setColour (juce::Colour (0xff3a4240));
    g.fillPath (inP);
    g.setColour (keeper.withAlpha (0.75f));
    g.fillPath (outP);
    g.setColour (redGr);
    g.strokePath (grP, juce::PathStrokeType (1.6f));

    // threshold and close point
    const auto prm = proc.readParams();
    const float ty = dbToY ((float) prm.thresholdDb, a);
    g.setColour (juce::Colours::white.withAlpha (dragging ? 1.0f : 0.85f));
    g.drawHorizontalLine ((int) ty, a.getX(), a.getRight());
    if (prm.hysteresisDb > 0.05)
    {
        const float cy = dbToY ((float) (prm.thresholdDb - prm.hysteresisDb), a);
        juce::Path dash; dash.startNewSubPath (a.getX(), cy); dash.lineTo (a.getRight(), cy);
        const float pattern[] { 5.0f, 4.0f };
        juce::Path dashed; juce::PathStrokeType (1.0f).createDashedStroke (dashed, dash, pattern, 2);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillPath (dashed);
    }
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("THRESHOLD " + juce::String (prm.thresholdDb, 1) + " dB",
                juce::Rectangle<float> (a.getX() + 8.0f, ty - 16.0f, 200.0f, 14.0f), juce::Justification::centredLeft);

    // legend
    auto lg = a.reduced (8.0f).removeFromBottom (14.0f);
    auto item = [&g, &lg] (juce::Colour c, const juce::String& t)
    {
        auto r = lg.removeFromRight (90.0f);
        g.setColour (c); g.fillRect (r.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 4.0f));
        g.setColour (juce::Colours::lightgrey); g.setFont (juce::FontOptions (10.5f));
        g.drawText (t, r.withTrimmedLeft (5.0f), juce::Justification::centredLeft);
    };
    item (redGr, "Reduction");
    item (keeper, "Output");
    item (juce::Colour (0xff6a7470), "Input");
}

void GateDisplay::mouseMove (const juce::MouseEvent& e)
{
    const auto a = historyArea();
    const float ty = dbToY ((float) proc.readParams().thresholdDb, a);
    setMouseCursor (std::abs (e.position.y - ty) < 8.0f ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void GateDisplay::mouseDown (const juce::MouseEvent& e)
{
    const auto a = historyArea();
    const float ty = dbToY ((float) proc.readParams().thresholdDb, a);
    dragging = std::abs (e.position.y - ty) < 8.0f;
    if (dragging)
        if (auto* p = proc.apvts.getParameter ("threshold")) p->beginChangeGesture();
}

void GateDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    setParam (proc.apvts, "threshold", juce::jlimit (-80.0f, 0.0f, yToDb (e.position.y, historyArea())));
}

void GateDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
        if (auto* p = proc.apvts.getParameter ("threshold")) p->endChangeGesture();
    dragging = false;
}

//==============================================================================
void GateCurve::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (b, 8.0f);
    auto a = b.reduced (12.0f);
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("CURVE", a.removeFromTop (14.0f), juce::Justification::centredLeft);
    a.removeFromTop (4.0f);
    a = a.withSizeKeepingCentre (juce::jmin (a.getWidth(), a.getHeight()), juce::jmin (a.getWidth(), a.getHeight()));
    g.setColour (well);
    g.fillRect (a);
    constexpr float lo = GateDisplay::kFloorDb;
    auto px = [&a] (float db) { return juce::jmap (db, lo, 0.0f, a.getX(), a.getRight()); };
    auto py = [&a] (float db) { return juce::jmap (juce::jlimit (lo, 0.0f, db), lo, 0.0f, a.getBottom(), a.getY()); };
    g.setColour (juce::Colour (0x18ffffff));
    for (int db = -12; db > (int) lo; db -= 12)
    {
        g.drawVerticalLine ((int) px ((float) db), a.getY(), a.getBottom());
        g.drawHorizontalLine ((int) py ((float) db), a.getX(), a.getRight());
    }
    g.drawLine (a.getX(), a.getBottom(), a.getRight(), a.getY(), 1.0f);

    gk::Gate gate;
    const auto prm = proc.readParams();
    gate.update (prm);
    auto curveFor = [&] (bool isOpen)
    {
        juce::Path p;
        for (int i = 0; i <= 200; ++i)
        {
            const float in = lo + (0.0f - lo) * (float) i / 200.0f;
            double red = gate.staticReduction (in, isOpen);
            if (prm.mode == gk::ducker) red = prm.rangeDb - red;
            const float out = red >= gk::kRangeInfinite - 1.0e-6 ? lo - 10.0f : in - (float) red;
            if (i == 0) p.startNewSubPath (px (in), py (out)); else p.lineTo (px (in), py (out));
        }
        return p;
    };
    if (prm.hysteresisDb > 0.05)
    {
        g.setColour (keeper.withAlpha (0.35f));
        g.strokePath (curveFor (true), juce::PathStrokeType (1.2f));
    }
    g.setColour (keeper);
    g.strokePath (curveFor (false), juce::PathStrokeType (2.0f));
}

//==============================================================================
GateKeeperEditor::GateKeeperEditor (GateKeeperProcessor& p)
    : AudioProcessorEditor (&p), processor (p), display (p), curve (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (display);
    content.addAndMakeVisible (curve);

    setupKnob (threshold,  "threshold",  "THRESHOLD",  " dB", "The gate opens when the key goes over this level (you can also drag the line in the display)");
    setupKnob (hysteresis, "hysteresis", "HYSTERESIS", " dB", "Once open, the gate only closes this far under the threshold: stops chatter on notes that hover around it");
    setupKnob (range,      "range",      "RANGE",      " dB", "How far a closed gate turns the signal down (-inf = silence). In Ducker mode, how far the key ducks it");
    setupKnob (ratio,      "ratio",      "RATIO 1:",   "",    "Expander mode: 1:2 turns a signal 10 dB under the threshold down by another 10 dB");
    setupKnob (knee,       "knee",       "KNEE",       " dB", "Softens the threshold over this many dB");
    setupKnob (attack,     "attack",     "ATTACK",     " ms", "How fast the gate opens");
    setupKnob (hold,       "hold",       "HOLD",       " ms", "How long the gate stays open after the key drops under the close point");
    setupKnob (release,    "release",    "RELEASE",    " ms", "How fast the gate closes");
    setupKnob (lookahead,  "lookahead",  "LOOKAHEAD",  " ms", "Delays the audio so the gate is already open when a transient arrives (adds this much latency)");
    setupKnob (scgain,     "scgain",     "SC GAIN",    " dB", "Gain on the key only: lifts a quiet external key, or pulls a hot one down");
    setupKnob (schpf,      "schpf",      "SC HPF",     " Hz", "High-pass on the key: stops bass and bleed from opening the gate (20 = off)");
    setupKnob (sclpf,      "sclpf",      "SC LPF",     " Hz", "Low-pass on the key: stops cymbals and hiss from opening the gate (20000 = off)");
    setupKnob (link,       "link",       "LINK",       " %",  "Stereo link: 100% opens both sides together, 0% gates each side on its own");
    setupKnob (mix,        "mix",        "MIX",        " %",  "Gated against dry (parallel gating)");
    setupKnob (output,     "output",     "OUTPUT",     " dB", "Output level");

    for (auto* t : { &gateTitle, &timeTitle, &scTitle, &outTitle })
    {
        t->setColour (juce::Label::textColourId, keeper);
        t->setFont (juce::FontOptions (12.5f, juce::Font::bold));
        content.addAndMakeVisible (*t);
    }
    gateTitle.setText ("GATE", juce::dontSendNotification);
    timeTitle.setText ("ENVELOPE", juce::dontSendNotification);
    scTitle.setText ("SIDECHAIN", juce::dontSendNotification);
    outTitle.setText ("OUTPUT", juce::dontSendNotification);

    for (int i = 0; i < gk::kNumModes; ++i) modeBox.addItem (gk::modeName (i), i + 1);
    modeBox.setTooltip ("Classic: hard gate with straight ramps.  Smooth: the same gate with soft curves.  "
                        "Expander: downward expansion with a ratio.  Ducker: turns the signal down while the key is loud.");
    content.addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<CA> (processor.apvts, "mode", modeBox);

    keyBox.addItem ("Key: Internal", 1);
    keyBox.addItem ("Key: External", 2);
    keyBox.setTooltip ("What opens the gate: the input itself, or the sidechain input (switch the sidechain on in your host)");
    content.addAndMakeVisible (keyBox);
    keyAtt = std::make_unique<CA> (processor.apvts, "key", keyBox);

    listen.setClickingTogglesState (true);
    listen.setColour (juce::TextButton::buttonOnColourId, keeper.darker (0.4f));
    listen.setTooltip ("Hear the filtered key, to set the sidechain filters");
    content.addAndMakeVisible (listen);
    listenAtt = std::make_unique<BA> (processor.apvts, "listen", listen);

    keyStatus.setFont (juce::FontOptions (11.0f));
    keyStatus.setColour (juce::Label::textColourId, juce::Colours::grey);
    content.addAndMakeVisible (keyStatus);

    {
        juce::StringArray factory;
        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
        presets = std::make_unique<ufx::PresetBar> (processor, "GateKeeper", factory, [this] (int i) { processor.applyPreset (i); });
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

GateKeeperEditor::~GateKeeperEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void GateKeeperEditor::timerCallback()
{
    display.tick();
    curve.tick();
    const int mode = (int) processor.apvts.getRawParameterValue ("mode")->load();
    ratio.s.setEnabled (mode == gk::expander);
    ratio.s.setAlpha (mode == gk::expander ? 1.0f : 0.4f);
    range.l.setText (mode == gk::ducker ? "DUCK" : "RANGE", juce::dontSendNotification);

    const bool wantExt = processor.apvts.getRawParameterValue ("key")->load() > 0.5f;
    const bool extOn = processor.externalKeyActive.load();
    keyStatus.setText (! wantExt ? "Keyed by the input"
                                 : extOn ? "Keyed by the sidechain input"
                                         : "No sidechain from the host: keyed by the input",
                       juce::dontSendNotification);
    keyStatus.setColour (juce::Label::textColourId, wantExt && ! extOn ? juce::Colour (0xffe3b341) : juce::Colours::grey);

    const bool on = processor.gateOpen.load();
    if (on != lightOn) { lightOn = on; repaint(); }
}

void GateKeeperEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix, const juce::String& tip)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    k.s.setTextValueSuffix (suffix);
    k.s.setTooltip (tip);
    content.addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    content.addAndMakeVisible (k.l);
    k.att = std::make_unique<SA> (processor.apvts, id, k.s);
    k.s.setDoubleClickReturnValue (true, (double) processor.apvts.getParameterRange (id).convertFrom0to1 (
                                              processor.apvts.getParameter (id)->getDefaultValue()));
}

void GateKeeperEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff141a17));
    const auto t = content.getTransform();
    g.setColour (keeper);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("GateKeeper", juce::Rectangle<int> (24, 12, 200, 34).transformedBy (t), juce::Justification::centredLeft);

    // the gate light: green while open (Ducker: amber while ducking)
    const auto mode = (int) processor.apvts.getRawParameterValue ("mode")->load();
    const auto lit = mode == gk::ducker ? juce::Colour (0xffe3b341) : keeper;
    auto light = juce::Rectangle<float> (180.0f, 21.0f, 16.0f, 16.0f).transformedBy (t);
    g.setColour (lightOn ? lit : juce::Colour (0xff2a302d));
    g.fillEllipse (light);
    if (lightOn) { g.setColour (lit.withAlpha (0.3f)); g.fillEllipse (light.expanded (4.0f * (float) getWidth() / (float) baseW)); }
}

void GateKeeperEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 12);
    auto top = r.removeFromTop (34);
    top.removeFromLeft (190);
    presets->setBounds (top.removeFromRight (340).withSizeKeepingCentre (340, 28));
    top.removeFromRight (10);
    keyBox.setBounds (top.removeFromRight (140).withSizeKeepingCentre (140, 28));
    top.removeFromRight (10);
    modeBox.setBounds (top.removeFromRight (120).withSizeKeepingCentre (120, 28));
    r.removeFromTop (10);

    auto disp = r.removeFromTop (250);
    curve.setBounds (disp.removeFromRight (250));
    disp.removeFromRight (10);
    display.setBounds (disp);
    r.removeFromTop (8);

    const int cw = r.getWidth() / 9;
    auto titles1 = r.removeFromTop (18);
    gateTitle.setBounds (titles1.withWidth (cw * 5));
    timeTitle.setBounds (titles1.withTrimmedLeft (cw * 5));
    auto row1 = r.removeFromTop (130);
    for (Knob* k : { &threshold, &hysteresis, &range, &ratio, &knee, &attack, &hold, &release, &lookahead })
    {
        auto c = row1.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (16));
        k->s.setBounds (c);
    }
    r.removeFromTop (6);
    auto titles2 = r.removeFromTop (18);
    scTitle.setBounds (titles2.withWidth (cw * 4));
    outTitle.setBounds (titles2.withTrimmedLeft (cw * 5));
    auto row2 = r.removeFromTop (130);
    for (Knob* k : { &scgain, &schpf, &sclpf, &link })
    {
        auto c = row2.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (16));
        k->s.setBounds (c);
    }
    {
        auto c = row2.removeFromLeft (cw).reduced (6, 0);
        c.removeFromTop (34);
        listen.setBounds (c.removeFromTop (28));
        c.removeFromTop (6);
        keyStatus.setBounds (c.removeFromTop (44));
        keyStatus.setJustificationType (juce::Justification::centredTop);
        keyStatus.setMinimumHorizontalScale (0.8f);
    }
    for (Knob* k : { &mix, &output })
    {
        auto c = row2.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (16));
        k->s.setBounds (c);
    }
}
