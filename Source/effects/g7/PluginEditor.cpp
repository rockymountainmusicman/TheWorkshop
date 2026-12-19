#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xff6cc4ff };
    const double bandHz[g7::kNumBands] = { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6400.0 };
}

//==============================================================================
bool G7CurveView::refresh()
{
    const auto p = proc.readPositions();
    if (! first && p == shown) return false;
    first = false;
    shown = p;
    repaint();
    return true;
}

void G7CurveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b1012));
    g.fillRoundedRectangle (b, 6.0f);

    const double fLo = 20.0, fHi = 20000.0, dbRange = 20.0;
    auto xFor = [&] (double f) { return b.getX() + b.getWidth() * (float) (std::log (f / fLo) / std::log (fHi / fLo)); };
    auto yFor = [&] (double db) { return b.getCentreY() - b.getHeight() * 0.5f * (float) juce::jlimit (-1.0, 1.0, db / dbRange); };

    g.setFont (juce::FontOptions (10.0f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        g.setColour (juce::Colour (0x18ffffff));
        g.drawVerticalLine ((int) xFor (f), b.getY(), b.getBottom());
        g.setColour (juce::Colours::grey);
        g.drawText (f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f),
                    (int) xFor (f) + 2, (int) b.getBottom() - 14, 34, 12, juce::Justification::left);
    }
    for (double db : { -15.0, -10.0, -5.0, 0.0, 5.0, 10.0, 15.0 })
    {
        g.setColour (db == 0.0 ? juce::Colour (0x44ffffff) : juce::Colour (0x18ffffff));
        g.drawHorizontalLine ((int) yFor (db), b.getX(), b.getRight());
        if (db != 0.0) { g.setColour (juce::Colours::grey); g.drawText (juce::String ((int) db), (int) b.getX() + 3, (int) yFor (db) - 6, 26, 12, juce::Justification::left); }
    }

    juce::Path p;
    const int steps = juce::jmax (50, (int) b.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double f = fLo * std::pow (fHi / fLo, (double) i / steps);
        const float x = xFor (f), y = yFor (g7::responseDb (shown, f));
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

    // a marker on each band, at the level the curve has there
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    for (int k = 0; k < g7::kNumBands; ++k)
    {
        const float x = xFor (bandHz[k]), y = yFor (g7::responseDb (shown, bandHz[k]));
        const bool moved = std::abs (shown[(size_t) k] - 0.5) > 1.0e-3;
        g.setColour (moved ? accent : accent.withAlpha (0.45f));
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
        g.setColour (juce::Colours::lightgrey.withAlpha (0.8f));
        g.drawText (g7::kBandNames[k], (int) x - 20, (int) b.getY() + 4, 40, 12, juce::Justification::centred);
    }
}

//==============================================================================
void G7FaderLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearVertical) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s); return; }

    const float cx = (float) x + (float) w * 0.5f;
    const float top = (float) y, bottom = (float) (y + h);

    // +15 / 0 / -15 marks and the fine ticks in between
    for (int i = 0; i <= 6; ++i)
    {
        const float ty = top + (bottom - top) * (float) i / 6.0f;
        const bool major = (i % 3) == 0;
        g.setColour (juce::Colours::white.withAlpha (major ? 0.5f : 0.2f));
        g.drawHorizontalLine ((int) ty, cx - (major ? 20.0f : 14.0f), cx - 9.0f);
        g.drawHorizontalLine ((int) ty, cx + 9.0f, cx + (major ? 20.0f : 14.0f));
    }

    // the slot
    g.setColour (juce::Colour (0xff050608));
    g.fillRoundedRectangle (cx - 3.0f, top, 6.0f, bottom - top, 3.0f);
    const float mid = (top + bottom) * 0.5f;
    g.setColour (accentColour.withAlpha (0.55f));
    g.fillRect (cx - 1.5f, juce::jmin (mid, pos), 3.0f, std::abs (pos - mid));

    // the cap
    auto cap = juce::Rectangle<float> (cx - 15.0f, pos - 9.0f, 30.0f, 18.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8dce2), cap.getX(), cap.getY(),
                                             juce::Colour (0xff70767f), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (cap, 3.0f, 1.0f);
    g.setColour (juce::Colours::black);
    g.drawHorizontalLine ((int) pos, cap.getX() + 3.0f, cap.getRight() - 3.0f);
}

//==============================================================================
TheG7Editor::TheG7Editor (TheG7Processor& p)
    : AudioProcessorEditor (&p), processor (p), curve (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (curve);

    const char* titles[g7::kNumSliders] = { "100", "200", "400", "800", "1.6k", "3.2k", "6.4k", "LEVEL" };
    for (int i = 0; i < g7::kNumSliders; ++i)
    {
        auto& f = faders[(size_t) i];
        f.s.setSliderStyle (juce::Slider::LinearVertical);
        f.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
        f.s.setDoubleClickReturnValue (true, 0.0);
        f.s.setMouseDragSensitivity (300);
        content.addAndMakeVisible (f.s);
        f.l.setText (titles[i], juce::dontSendNotification);
        f.l.setJustificationType (juce::Justification::centred);
        f.l.setColour (juce::Label::textColourId, i == g7::kNumSliders - 1 ? accent : juce::Colours::lightgrey);
        f.l.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        content.addAndMakeVisible (f.l);
        f.att = std::make_unique<SA> (processor.apvts, TheG7Processor::sliderIds[i], f.s);
    }

    for (int i = 0; i < processor.getNumPresets(); ++i)
        presetBox.addItem (processor.getPresetName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this] { processor.applyPreset (presetBox.getSelectedId() - 1); };
    content.addAndMakeVisible (presetBox);
    flatBtn.setTooltip ("Set every slider to 0");
    flatBtn.onClick = [this] { processor.applyPreset (0); presetBox.setSelectedId (0, juce::dontSendNotification); };
    content.addAndMakeVisible (flatBtn);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    curve.refresh();
    startTimerHz (30);
}

TheG7Editor::~TheG7Editor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TheG7Editor::timerCallback()
{
    curve.refresh();
    const float d = processor.drive.exchange (0.0f);
    const float shown = d > driveShown ? d : juce::jmax (d, driveShown * 0.85f);
    if (std::abs (shown - driveShown) > 0.01f) { driveShown = shown; repaint (getLocalArea (&content, ledArea)); }
}

void TheG7Editor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff111419));
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setColour (accent);
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawText ("TheG7", 24, 14, 140, 38, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("7-band graphic EQ, vintage guitar layout", 150, 14, 320, 38, juce::Justification::centredLeft);

    // panel behind the faders
    g.setColour (juce::Colour (0x10ffffff));
    g.fillRoundedRectangle (faderArea.toFloat().expanded (6.0f), 10.0f);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    const auto scale = faderArea.withWidth (30).translated (-34, 0);
    const int top = faderArea.getY() + 22, bottom = faderArea.getBottom() - 26;
    g.drawText ("+15", scale.getX(), top - 6, 30, 12, juce::Justification::centredRight);
    g.drawText ("0",   scale.getX(), (top + bottom) / 2 - 6, 30, 12, juce::Justification::centredRight);
    g.drawText ("-15", scale.getX(), bottom - 6, 30, 12, juce::Justification::centredRight);

    // the "check" light: red as on the pedal, brighter as the op-amps near their clip point
    const float d = juce::jlimit (0.0f, 1.2f, driveShown);
    auto led = ledArea.toFloat().removeFromLeft (16.0f).withSizeKeepingCentre (14.0f, 14.0f);
    const auto glow = juce::Colour (0xffff3b30).withAlpha (0.35f + 0.65f * juce::jlimit (0.0f, 1.0f, (d - 0.5f) / 0.4f));
    g.setColour (glow.withAlpha (0.25f * glow.getFloatAlpha()));
    g.fillEllipse (led.expanded (6.0f));
    g.setColour (glow);
    g.fillEllipse (led);
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (d > 0.82f ? "CLIP" : "CHECK", ledArea.withTrimmedLeft (22), juce::Justification::centredLeft);
}

void TheG7Editor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    auto r = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (24, 14);
    auto head = r.removeFromTop (38);
    presetBox.setBounds (head.removeFromRight (210).withSizeKeepingCentre (210, 28));
    head.removeFromRight (8);
    flatBtn.setBounds (head.removeFromRight (60).withSizeKeepingCentre (60, 28));
    head.removeFromRight (16);
    ledArea = head.removeFromRight (80);
    r.removeFromTop (10);
    curve.setBounds (r.removeFromTop (200));
    r.removeFromTop (18);

    faderArea = r.reduced (40, 0).withTrimmedLeft (0);
    auto f = faderArea;
    const int cellW = f.getWidth() / g7::kNumSliders;
    for (int i = 0; i < g7::kNumSliders; ++i)
    {
        auto c = f.removeFromLeft (cellW);
        if (i == g7::kNumSliders - 1) c.translate (8, 0);          // Level sits a little apart, as on the panel
        faders[(size_t) i].l.setBounds (c.removeFromTop (20));
        faders[(size_t) i].s.setBounds (c);
    }
    repaint();
}
