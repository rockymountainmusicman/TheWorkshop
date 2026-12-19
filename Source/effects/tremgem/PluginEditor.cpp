#include "PluginEditor.h"

static const juce::Colour kColA (0xff3fd0c9), kColB (0xffe05cc0), kAccent (0xffffc857);

// ===================== WaveView =====================
WaveView::WaveView (TremProcessor& p, int idx, juce::Colour c) : proc (p), lfo (idx), colour (c)
{
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

int WaveView::shapeIndex() const
{
    return (int) proc.apvts.getRawParameterValue ((lfo == 0 ? "a_" : "b_") + juce::String ("shape"))->load();
}

void WaveView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0d0f13));
    g.fillRoundedRectangle (r, 6.f);
    g.setColour (juce::Colour (0xff23262e));
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (r.getHeight() * i / 4.f), 0.f, r.getWidth());
    for (int i = 1; i < 8; ++i) g.drawVerticalLine ((int) (r.getWidth() * i / 8.f), 0.f, r.getHeight());

    float table[tg::kTable];
    for (int i = 0; i < tg::kTable; ++i) table[i] = proc.freeTable[(size_t) lfo][(size_t) i].load();
    const int shape = shapeIndex();

    juce::Path line;
    const int w = juce::jmax (2, getWidth());
    for (int x = 0; x <= w; ++x)
    {
        const float u = tg::evalShape (shape, (float) x / (float) w, table);
        const float y = 4.f + (1.0f - u) * (r.getHeight() - 8.f);
        if (x == 0) line.startNewSubPath (0.f, y); else line.lineTo ((float) x, y);
    }
    juce::Path fill (line);
    fill.lineTo (r.getWidth(), r.getHeight()); fill.lineTo (0.f, r.getHeight()); fill.closeSubPath();
    g.setColour (colour.withAlpha (0.15f)); g.fillPath (fill);
    g.setColour (colour);                   g.strokePath (line, juce::PathStrokeType (2.0f));

    // moving marker
    const float ph = proc.phaseDisp[lfo].load();
    const float mx = ph * r.getWidth();
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawVerticalLine ((int) mx, 0.f, r.getHeight());

    if (shape != tg::Free)
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("click and drag to draw your own wave", getLocalBounds().reduced (6), juce::Justification::bottomRight);
    }
}

void WaveView::snapshotToFree()
{
    if (shapeIndex() == tg::Free) return;
    float tab[tg::kTable];
    for (int i = 0; i < tg::kTable; ++i) tab[i] = proc.freeTable[(size_t) lfo][(size_t) i].load();
    const int s = shapeIndex();
    for (int i = 0; i < tg::kTable; ++i)
        proc.freeTable[(size_t) lfo][(size_t) i] = tg::evalShape (s, ((float) i + 0.5f) / (float) tg::kTable, tab);

    if (auto* prm = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter ((lfo == 0 ? "a_" : "b_") + juce::String ("shape"))))
        *prm = tg::Free;
}

void WaveView::paintAt (juce::Point<float> pt)
{
    const int idx = juce::jlimit (0, tg::kTable - 1, (int) (pt.x / (float) getWidth() * (float) tg::kTable));
    const float val = juce::jlimit (0.0f, 1.0f, 1.0f - (pt.y - 4.f) / ((float) getHeight() - 8.f));
    auto& t = proc.freeTable[(size_t) lfo];
    if (lastIdx >= 0 && lastIdx != idx)             // fill the gap if the mouse moved fast
    {
        const int a = juce::jmin (lastIdx, idx), b = juce::jmax (lastIdx, idx);
        for (int i = a; i <= b; ++i)
        {
            const float f = (float) (i - lastIdx) / (float) (idx - lastIdx);
            t[(size_t) i] = lastVal + (val - lastVal) * f;
        }
    }
    else t[(size_t) idx] = val;
    lastIdx = idx; lastVal = val;
    repaint();
}

void WaveView::mouseDown (const juce::MouseEvent& e) { snapshotToFree(); lastIdx = -1; paintAt (e.position); }
void WaveView::mouseDrag (const juce::MouseEvent& e) { paintAt (e.position); }

void WaveView::randomise()
{
    juce::Random rnd;
    for (auto& v : proc.freeTable[(size_t) lfo]) v = rnd.nextFloat();
    repaint();
}
void WaveView::smoothWave()
{
    auto& t = proc.freeTable[(size_t) lfo];
    float c[tg::kTable];
    for (int i = 0; i < tg::kTable; ++i) c[i] = t[(size_t) i].load();
    for (int i = 0; i < tg::kTable; ++i)
        t[(size_t) i] = 0.25f * c[(i + tg::kTable - 1) % tg::kTable] + 0.5f * c[i] + 0.25f * c[(i + 1) % tg::kTable];
    repaint();
}
void WaveView::flatten() { for (auto& v : proc.freeTable[(size_t) lfo]) v = 1.0f; repaint(); }

// ===================== LfoPanel =====================
LfoPanel::LfoPanel (TremProcessor& p, int idx, const juce::String& t, juce::Colour c)
    : proc (p), lfo (idx), title (t), prefix (idx == 0 ? "a_" : "b_"), colour (c), wave (p, idx, c)
{
    addAndMakeVisible (wave);

    shapeBox.addItemList ({ "Sine", "Triangle", "Square", "Saw Up", "Saw Down", "Free (draw)" }, 1);
    divBox.addItemList ({ "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" }, 1);
    feelBox.addItemList ({ "Straight", "Triplet", "Dotted" }, 1);
    for (auto* b : { &shapeBox, &divBox, &feelBox }) addAndMakeVisible (*b);
    shapeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, prefix + "shape", shapeBox);
    divAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, prefix + "div", divBox);
    feelAtt  = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, prefix + "feel", feelBox);

    syncBtn.setColour (juce::ToggleButton::textColourId, juce::Colours::lightgrey);
    syncBtn.setColour (juce::ToggleButton::tickColourId, colour);
    addAndMakeVisible (syncBtn);
    syncAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, prefix + "sync", syncBtn);

    for (auto* b : { &randBtn, &smoothBtn, &flatBtn }) addAndMakeVisible (*b);
    randBtn.onClick   = [this] { wave.randomise(); };
    smoothBtn.onClick = [this] { wave.smoothWave(); };
    flatBtn.onClick   = [this] { wave.flatten(); };

    divLabel.setText ("NOTE VALUE", juce::dontSendNotification);
    divLabel.setJustificationType (juce::Justification::centred);
    divLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    divLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    addAndMakeVisible (divLabel);

    setupKnob (rate,  "rate",  "RATE",  " Hz", 2);
    setupKnob (depth, "depth", "DEPTH", " %",  0);
    setupKnob (phase, "phase", "PHASE", " deg", 0);
    setupKnob (pan,   "pan",   "PAN",   "",    0);
    pan.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    pan.s.textFromValueFunction = [] (double v) { return v < -0.5 ? "L " + juce::String ((int) -v) : v > 0.5 ? "R " + juce::String ((int) v) : juce::String ("Center"); };
    pan.s.valueFromTextFunction = [] (const juce::String& s)
    {
        const double n = s.retainCharacters ("0123456789.").getDoubleValue();
        return s.containsIgnoreCase ("l") ? -n : s.containsIgnoreCase ("r") ? n : 0.0;
    };
    pan.s.updateText();
}

void LfoPanel::setupKnob (Knob& k, const juce::String& id, const juce::String& t, const juce::String& suffix, int decimals)
{
    k.s.setTextValueSuffix (suffix);
    k.s.setNumDecimalPlacesToDisplay (decimals);
    k.s.setColour (juce::Slider::rotarySliderFillColourId, colour);
    k.s.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    k.s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    k.s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    addAndMakeVisible (k.s);
    k.l.setText (t, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    addAndMakeVisible (k.l);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, prefix + id, k.s);
}

void LfoPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff1a1d24));
    g.fillRoundedRectangle (r, 10.f);
    g.setColour (colour.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10.f, 1.2f);
    g.setColour (colour);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (title, 14, 6, getWidth() - 28, 22, juce::Justification::centredLeft);
}

void LfoPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    r.removeFromTop (26);
    wave.setBounds (r.removeFromTop (juce::jmax (80, (int) (r.getHeight() * 0.42f))));
    r.removeFromTop (8);

    auto row = r.removeFromTop (28);
    shapeBox.setBounds (row.removeFromLeft (juce::jmax (110, row.getWidth() / 3)));
    row.removeFromLeft (6);
    syncBtn.setBounds (row.removeFromLeft (120));
    flatBtn.setBounds (row.removeFromRight (56));  row.removeFromRight (4);
    smoothBtn.setBounds (row.removeFromRight (66)); row.removeFromRight (4);
    randBtn.setBounds (row.removeFromRight (66));
    r.removeFromTop (8);

    const int w = r.getWidth() / 4;
    auto place = [&] (Knob& k, juce::Rectangle<int> cell)
    {
        k.l.setBounds (cell.removeFromTop (18));
        k.s.setBounds (cell);
    };
    auto c1 = r.removeFromLeft (w).reduced (4, 0);
    place (rate, c1);
    divLabel.setBounds (c1.removeFromTop (18));
    divBox.setBounds (c1.removeFromTop (28).reduced (4, 0));
    c1.removeFromTop (6);
    feelBox.setBounds (c1.removeFromTop (28).reduced (4, 0));
    place (depth, r.removeFromLeft (w).reduced (4, 0));
    place (phase, r.removeFromLeft (w).reduced (4, 0));
    place (pan,   r.removeFromLeft (w).reduced (4, 0));
}

void LfoPanel::tick()
{
    const bool sync = proc.apvts.getRawParameterValue (prefix + "sync")->load() > 0.5f;
    rate.s.setVisible (! sync); rate.l.setVisible (! sync);
    divBox.setVisible (sync); feelBox.setVisible (sync); divLabel.setVisible (sync);

    const bool isFree = (int) proc.apvts.getRawParameterValue (prefix + "shape")->load() == tg::Free;
    randBtn.setEnabled (isFree); smoothBtn.setEnabled (isFree); flatBtn.setEnabled (isFree);
    wave.repaint();
}

// ===================== TremEditor =====================
TremEditor::TremEditor (TremProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      panelA (p, 0, "LFO A", kColA), panelB (p, 1, "LFO B", kColB)
{
    addAndMakeVisible (panelA);
    addAndMakeVisible (panelB);
    setupKnob (mix,    "mix",    "DRY / WET",  " %",  0);
    setupKnob (xmod,   "xmod",   "CROSS MOD",  " %",  0);
    setupKnob (smooth, "smooth", "SMOOTH",     " ms", 1);
    setupKnob (output, "output", "OUTPUT",     " dB", 1);

    autoGain.setColour (juce::ToggleButton::textColourId, juce::Colours::lightgrey);
    autoGain.setColour (juce::ToggleButton::tickColourId, kAccent);
    addAndMakeVisible (autoGain);
    autoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "autogain", autoGain);

    for (int i = 0; i < proc.getNumPresets(); ++i)
        presetBox.addItem (proc.getPresetName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff22232a));
    presetBox.setColour (juce::ComboBox::textColourId, juce::Colours::white);
    presetBox.setColour (juce::ComboBox::outlineColourId, juce::Colour (0x55ffffff));
    presetBox.setColour (juce::ComboBox::arrowColourId, juce::Colours::lightgrey);
    presetBox.onChange = [this] { proc.applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    setResizable (true, true);
    setResizeLimits (860, 520, 1800, 1000);
    setSize (1000, 600);
    startTimerHz (30);
}

TremEditor::~TremEditor() { stopTimer(); }

void TremEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& t, const juce::String& suffix, int decimals)
{
    k.s.setTextValueSuffix (suffix);
    k.s.setNumDecimalPlacesToDisplay (decimals);
    k.s.setColour (juce::Slider::rotarySliderFillColourId, kAccent);
    k.s.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    k.s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    k.s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    addAndMakeVisible (k.s);
    k.l.setText (t, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    addAndMakeVisible (k.l);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
}

void TremEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23262e), 0.f, 0.f,
                                             juce::Colour (0xff101217), 0.f, (float) getHeight(), false));
    g.fillAll();

    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.setColour (kColA);  g.drawText ("TREM", 20, 8, 90, 36, juce::Justification::centredLeft);
    g.setColour (kAccent); g.drawText ("~", 100, 8, 24, 36, juce::Justification::centred);
    g.setColour (kColB);  g.drawText ("GEM", 122, 8, 100, 36, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("two overlapping, panned tremolos", 230, 20, 300, 16, juce::Justification::centredLeft);

    // left / right tremolo-gain meters (centre strip)
    auto m = meterArea.toFloat();
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("GAIN", meterArea.withHeight (16), juce::Justification::centred);
    const float barW = 14.f;
    const float top = m.getY() + 22.f, bot = m.getBottom() - 20.f;
    for (int c = 0; c < 2; ++c)
    {
        const float x = m.getCentreX() + (c == 0 ? -barW - 3.f : 3.f);
        const float gain = juce::jlimit (0.0f, 1.0f, proc.gainDisp[c].load());
        g.setColour (juce::Colour (0xff0d0f13));
        g.fillRoundedRectangle (x, top, barW, bot - top, 3.f);
        g.setColour (kAccent);
        g.fillRoundedRectangle (x, bot - (bot - top) * gain, barW, (bot - top) * gain, 3.f);
        g.setColour (juce::Colours::lightgrey);
        g.drawText (c == 0 ? "L" : "R", (int) x - 4, (int) bot + 2, (int) barW + 8, 16, juce::Justification::centred);
    }
}

void TremEditor::resized()
{
    presetBox.setBounds (getWidth() - 214, 10, 200, 28);
    auto r = getLocalBounds().reduced (14);
    r.removeFromTop (46);

    auto bottom = r.removeFromBottom (120);
    r.removeFromBottom (8);

    const int meterW = 64;
    auto left = r.removeFromLeft ((r.getWidth() - meterW) / 2);
    meterArea = r.removeFromLeft (meterW);
    panelA.setBounds (left);
    panelB.setBounds (r);

    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        k.l.setBounds (cell.removeFromTop (18));
        k.s.setBounds (cell);
    };
    const int cw = juce::jmin (150, bottom.getWidth() / 5);
    auto strip = bottom.withSizeKeepingCentre (cw * 5, bottom.getHeight());
    place (mix,    strip.removeFromLeft (cw));
    place (xmod,   strip.removeFromLeft (cw));
    place (smooth, strip.removeFromLeft (cw));
    place (output, strip.removeFromLeft (cw));
    autoGain.setBounds (strip.removeFromLeft (cw).withSizeKeepingCentre (130, 28));
}

void TremEditor::timerCallback()
{
    panelA.tick();
    panelB.tick();
    repaint (meterArea);
}
