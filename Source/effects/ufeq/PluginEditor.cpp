#include "PluginEditor.h"

namespace
{
    const juce::Colour blue { 0xff4aa3ff }, sideCol { 0xffffa94a };
    constexpr double fMin = 10.0, fMax = 22000.0;
}

float UfeqCurve::xOf (double f) const { return (float) (std::log (f / fMin) / std::log (fMax / fMin)) * (float) getWidth(); }
double UfeqCurve::fOf (float x) const { return fMin * std::pow (fMax / fMin, juce::jlimit (0.0, 1.0, (double) x / (double) getWidth())); }
float UfeqCurve::yOf (double db) const { return (float) (0.5 - db / (2.0 * kRange)) * (float) getHeight(); }
double UfeqCurve::dbOf (float y) const { return (0.5 - (double) y / (double) getHeight()) * 2.0 * kRange; }

juce::Point<float> UfeqCurve::pointOf (int b) const
{
    const auto band = proc.readBand (b);
    const double y = ufeq::hasGain (band.type) ? band.gainDb : 0.0;
    return { xOf (band.freq), yOf (y) };
}

int UfeqCurve::hit (juce::Point<float> p) const
{
    int best = -1; float bestD = 10.0f;
    for (int b = 0; b < ufeq::kNumBands; ++b)
    {
        if (! proc.readBand (b).on) continue;
        const float d = pointOf (b).getDistanceFrom (p);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

void UfeqCurve::set (int b, const char* what, float value)
{
    if (auto* p = proc.apvts.getParameter (UfeqProcessor::pid (b, what))) p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void UfeqCurve::gesture (int b, bool begin)
{
    for (const char* w : { "freq", "gain" })
        if (auto* p = proc.apvts.getParameter (UfeqProcessor::pid (b, w))) { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); }
}

void UfeqCurve::mouseDown (const juce::MouseEvent& e)
{
    dragging = hit (e.position);
    if (dragging >= 0) { selected = dragging; if (onSelect) onSelect (dragging); gesture (dragging, true); }
}

void UfeqCurve::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    juce::Point<float> p = e.position;
    if (e.mods.isShiftDown())
    {
        const auto delta = e.getOffsetFromDragStart().toFloat() * 0.2f;
        p = e.mouseDownPosition + delta;
    }
    set (dragging, "freq", (float) fOf (p.x));
    if (ufeq::hasGain (proc.readBand (dragging).type)) set (dragging, "gain", (float) juce::jlimit (-kRange, kRange, dbOf (p.y)));
}

void UfeqCurve::mouseUp (const juce::MouseEvent&) { if (dragging >= 0) gesture (dragging, false); dragging = -1; }

void UfeqCurve::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = hit (e.position);
    if (h >= 0) { set (h, "on", 0.0f); return; }
    for (int b = 0; b < ufeq::kNumBands; ++b)
        if (! proc.readBand (b).on)
        {
            set (b, "type", (float) ufeq::bell);
            set (b, "freq", (float) fOf (e.position.x));
            set (b, "gain", (float) juce::jlimit (-kRange, kRange, dbOf (e.position.y)));
            set (b, "q", 1.0f);
            set (b, "on", 1.0f);
            selected = b;
            if (onSelect) onSelect (b);
            return;
        }
}

void UfeqCurve::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    int b = hit (e.position);
    if (b < 0) b = selected;
    if (! proc.readBand (b).on) return;
    const float qv = (float) proc.readBand (b).q * std::pow (1.15f, w.deltaY * 4.0f);
    set (b, "q", juce::jlimit (0.1f, 40.0f, qv));
}

void UfeqCurve::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0d1117));
    g.fillRoundedRectangle (r, 6.0f);

    // grid
    g.setFont (juce::FontOptions (10.0f));
    for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = xOf (f);
        g.setColour (juce::Colour (0x18ffffff));
        g.drawVerticalLine ((int) x, 0.0f, r.getBottom());
        g.setColour (juce::Colours::grey);
        g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) x + 3, getHeight() - 14, 30, 12, juce::Justification::left);
    }
    for (int db = -24; db <= 24; db += 6)
    {
        const float y = yOf (db);
        g.setColour (juce::Colour (db == 0 ? 0x40ffffff : 0x14ffffff));
        g.drawHorizontalLine ((int) y, 0.0f, r.getRight());
        g.setColour (juce::Colours::grey);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), 4, (int) y - 12, 30, 12, juce::Justification::left);
    }

    const double fs = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    ufeq::Design des[ufeq::kNumBands];
    ufeq::Band bands[ufeq::kNumBands];
    for (int b = 0; b < ufeq::kNumBands; ++b) { bands[b] = proc.readBand (b); des[b] = ufeq::design (bands[b], fs); }

    const int W = juce::jmax (2, getWidth());
    juce::Path sumMain, sumSide;
    for (int x = 0; x < W; x += 2)
    {
        const double f = fOf ((float) x);
        double m = 0.0, s = 0.0;
        for (int b = 0; b < ufeq::kNumBands; ++b)
        {
            if (des[b].n == 0) continue;
            const double d = ufeq::responseDb (des[b], fs, f);
            if (bands[b].channel == ufeq::side) s += d;
            else if (bands[b].channel == ufeq::mid) m += d;
            else { m += d; s += d; }
        }
        const float ym = yOf (juce::jlimit (-kRange * 1.5, kRange * 1.5, m)), ys = yOf (juce::jlimit (-kRange * 1.5, kRange * 1.5, s));
        if (x == 0) { sumMain.startNewSubPath ((float) x, ym); sumSide.startNewSubPath ((float) x, ys); }
        else { sumMain.lineTo ((float) x, ym); sumSide.lineTo ((float) x, ys); }
    }
    // the selected band's own curve
    if (des[selected].n > 0)
    {
        juce::Path one;
        for (int x = 0; x < W; x += 3)
        {
            const float y = yOf (juce::jlimit (-kRange * 1.5, kRange * 1.5, ufeq::responseDb (des[selected], fs, fOf ((float) x))));
            if (x == 0) one.startNewSubPath ((float) x, y); else one.lineTo ((float) x, y);
        }
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.strokePath (one, juce::PathStrokeType (1.2f));
    }
    bool anySide = false;
    for (int b = 0; b < ufeq::kNumBands; ++b) anySide = anySide || (des[b].n > 0 && (bands[b].channel == ufeq::side || bands[b].channel == ufeq::mid));
    if (anySide) { g.setColour (sideCol.withAlpha (0.85f)); g.strokePath (sumSide, juce::PathStrokeType (1.8f)); }
    g.setColour (blue);
    g.strokePath (sumMain, juce::PathStrokeType (2.2f));

    for (int b = 0; b < ufeq::kNumBands; ++b)
    {
        if (! bands[b].on) continue;
        const auto p = pointOf (b);
        const auto c = bands[b].channel == ufeq::side ? sideCol : blue;
        g.setColour (b == selected ? juce::Colours::white : c);
        g.fillEllipse (juce::Rectangle<float> (b == selected ? 14.0f : 11.0f, b == selected ? 14.0f : 11.0f).withCentre (p));
        g.setColour (juce::Colours::black);
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (16.0f, 12.0f).withCentre (p), juce::Justification::centred);
        if (bands[b].channel != ufeq::stereo)
        {
            g.setColour (c);
            g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
            g.drawText (juce::String (ufeq::channelName (bands[b].channel)).substring (0, 1), juce::Rectangle<float> (16.0f, 12.0f).withCentre (p.translated (0, -13)), juce::Justification::centred);
        }
    }
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (10.5f));
    g.drawText ("Double-click: new band / band off   Drag: freq + gain (Shift fine)   Wheel: width   Blue = stereo / mid / L / R, orange = side",
                getLocalBounds().reduced (8, 4).removeFromTop (14), juce::Justification::centredRight);
}

//==============================================================================
UfeqEditor::UfeqEditor (UfeqProcessor& p)
    : AudioProcessorEditor (&p), processor (p), curve (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (curve);
    curve.onSelect = [this] (int b) { selectBand (b); };

    for (int i = 0; i < ufeq::kNumBands; ++i) bandBox.addItem ("Band " + juce::String (i + 1), i + 1);
    bandBox.onChange = [this] { selectBand (bandBox.getSelectedId() - 1); };
    prevBtn.onClick = [this] { selectBand ((band + ufeq::kNumBands - 1) % ufeq::kNumBands); };
    nextBtn.onClick = [this] { selectBand ((band + 1) % ufeq::kNumBands); };
    for (int i = 0; i < ufeq::kNumTypes; ++i) typeBox.addItem (ufeq::typeName (i), i + 1);
    for (int i = 0; i < ufeq::kNumChannels; ++i) chanBox.addItem (ufeq::channelName (i), i + 1);
    for (int i = 0; i < ufeq::kNumSlopes; ++i) slopeBox.addItem (juce::String (ufeq::slopeDb (i)) + " dB/oct", i + 1);
    chanBox.setTooltip ("Stereo: both sides.  Mid: (L + R) / 2.  Side: (L - R) / 2, never touches the mono sum.  Left or Right only.");
    for (juce::Component* c : { (juce::Component*) &bandBox, (juce::Component*) &typeBox, (juce::Component*) &chanBox, (juce::Component*) &slopeBox,
                                (juce::Component*) &onBtn, (juce::Component*) &prevBtn, (juce::Component*) &nextBtn })
        content.addAndMakeVisible (*c);
    for (auto* l : { &typeL, &chanL, &slopeL })
    {
        l->setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        l->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        content.addAndMakeVisible (*l);
    }
    typeL.setText ("TYPE", juce::dontSendNotification);
    chanL.setText ("CHANNEL", juce::dontSendNotification);
    slopeL.setText ("SLOPE", juce::dontSendNotification);

    setupKnob (freq, "FREQ");
    setupKnob (gain, "GAIN");
    setupKnob (q, "WIDTH (Q)");
    setupKnob (output, "OUTPUT");
    output.att = std::make_unique<SA> (processor.apvts, "output", output.s);

    {
        juce::StringArray factory;
        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
        presets = std::make_unique<ufx::PresetBar> (processor, "LevelTheField", factory, [this] (int i) { processor.applyPreset (i); });
        content.addAndMakeVisible (*presets);
    }

    // start on the first band in use
    int first = 0;
    for (int b = 0; b < ufeq::kNumBands; ++b) if (processor.readBand (b).on) { first = b; break; }
    selectBand (first);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (20);
}

UfeqEditor::~UfeqEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void UfeqEditor::setupKnob (Knob& k, const juce::String& title)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    content.addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (k.l);
}

void UfeqEditor::selectBand (int b)
{
    band = juce::jlimit (0, ufeq::kNumBands - 1, b);
    curve.selected = band;
    bandBox.setSelectedId (band + 1, juce::dontSendNotification);
    // detach first, then attach the controls to this band's parameters
    freq.att.reset(); gain.att.reset(); q.att.reset(); typeAtt.reset(); chanAtt.reset(); slopeAtt.reset(); onAtt.reset();
    auto& s = processor.apvts;
    freq.att = std::make_unique<SA> (s, UfeqProcessor::pid (band, "freq"), freq.s);
    gain.att = std::make_unique<SA> (s, UfeqProcessor::pid (band, "gain"), gain.s);
    q.att    = std::make_unique<SA> (s, UfeqProcessor::pid (band, "q"), q.s);
    typeAtt  = std::make_unique<CA> (s, UfeqProcessor::pid (band, "type"), typeBox);
    chanAtt  = std::make_unique<CA> (s, UfeqProcessor::pid (band, "chan"), chanBox);
    slopeAtt = std::make_unique<CA> (s, UfeqProcessor::pid (band, "slope"), slopeBox);
    onAtt    = std::make_unique<BA> (s, UfeqProcessor::pid (band, "on"), onBtn);
    freq.s.setTextValueSuffix (" Hz");
    gain.s.setTextValueSuffix (" dB");
    syncEnables();
    curve.repaint();
}

void UfeqEditor::syncEnables()
{
    const auto b = processor.readBand (band);
    gain.s.setEnabled (ufeq::hasGain (b.type));
    slopeBox.setEnabled (ufeq::hasSlope (b.type));
}

void UfeqEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff10141b)); }

void UfeqEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (18, 12);
    auto top = r.removeFromTop (30);
    presets->setBounds (top.removeFromRight (340).withSizeKeepingCentre (340, 28));
    r.removeFromTop (8);
    curve.setBounds (r.removeFromTop (330));
    r.removeFromTop (12);

    auto left = r.removeFromLeft (300);
    auto row = left.removeFromTop (30);
    prevBtn.setBounds (row.removeFromLeft (30)); row.removeFromLeft (4);
    bandBox.setBounds (row.removeFromLeft (120)); row.removeFromLeft (4);
    nextBtn.setBounds (row.removeFromLeft (30)); row.removeFromLeft (10);
    onBtn.setBounds (row);
    left.removeFromTop (10);
    for (auto pr : { std::pair<juce::Label*, juce::ComboBox*> { &typeL, &typeBox }, { &chanL, &chanBox }, { &slopeL, &slopeBox } })
    {
        auto rr = left.removeFromTop (28);
        pr.first->setBounds (rr.removeFromLeft (80));
        pr.second->setBounds (rr);
        left.removeFromTop (6);
    }
    r.removeFromLeft (20);
    const int cw = r.getWidth() / 4;
    for (Knob* k : { &freq, &gain, &q, &output })
    {
        auto c = r.removeFromLeft (cw);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
}
