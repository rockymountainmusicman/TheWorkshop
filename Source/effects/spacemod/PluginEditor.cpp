#include "PluginEditor.h"

using namespace spacemod;

namespace
{
    const juce::StringArray modeNames { "Rotate", "Ping-pong", "Random", "Sequence", "Manual" };
    const juce::StringArray lengthNames { "1/4", "1/2", "1", "1 1/2", "2", "3", "4" };

    // where the places are in the panel picture (art/make-panel.py prints these)
    const juce::Rectangle<int> wheelArea { 28, 104, 344, 390 };
    const juce::Point<float> figures[] { { 200.0f, 189.0f }, { 303.7f, 264.3f }, { 264.1f, 386.2f }, { 135.9f, 386.2f }, { 96.3f, 264.3f } };
    constexpr float figureRadius = 33.0f;

    juce::Font caps (juce::Component& c, float h)
    {
        if (auto* l = dynamic_cast<spacemod::Look*> (&c.getLookAndFeel())) return l->titleFont (h);
        return juce::Font (juce::FontOptions (h));
    }
    juce::Font typed (juce::Component& c, float h)
    {
        if (auto* l = dynamic_cast<spacemod::Look*> (&c.getLookAndFeel())) return l->labelFont (h);
        return juce::Font (juce::FontOptions (h));
    }
    void card (juce::Graphics& g, juce::Rectangle<float> r)       // a printed card with a double rule
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (r.translated (2.5f, 3.0f));
        g.setGradientFill (juce::ColourGradient (ivory, r.getTopLeft(), paper, r.getBottomRight(), false));
        g.fillRect (r);
        g.setColour (ink);
        g.drawRect (r.reduced (3.0f), 1.6f);
        g.drawRect (r.reduced (6.0f), 0.7f);
    }
}

//==============================================================================
SpacemodRingView::SpacemodRingView (SpaceModProcessor& p) : proc (p)
{
    setTooltip ("Click a movement to park the wheel on it, so it is all you hear. Click it again and the wheel turns.");
    startTimerHz (20);
}

juce::Point<float> SpacemodRingView::nodePos (int slot) const { return figures[slot] - getPosition().toFloat(); }

int SpacemodRingView::slotAt (juce::Point<float> p) const
{
    for (int i = 0; i < SpaceModProcessor::numSlots; ++i) if (p.getDistanceFrom (nodePos (i)) < figureRadius + 3.0f) return i;
    return -1;
}

void SpacemodRingView::mouseDown (const juce::MouseEvent& e)
{
    if (const int s = slotAt (e.position); s >= 0) proc.toggleHold (s);
}

void SpacemodRingView::mouseMove (const juce::MouseEvent& e)
{
    const int s = slotAt (e.position);
    if (s == hover) return;
    hover = s;
    setMouseCursor (s >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void SpacemodRingView::timerCallback()
{
    bool changed = false;
    std::array<bool, SpaceModProcessor::numSlots> act {};
    std::array<int, SpaceModProcessor::numSlots> ty {};
    const int h = (int) proc.apvts.getRawParameterValue ("hold")->load();
    for (int s = 0; s < SpaceModProcessor::numSlots; ++s)
    {
        act[(size_t) s] = h > 0 ? h == s + 1 : proc.apvts.getRawParameterValue (SpaceModProcessor::slotId (s, "on"))->load() > 0.5f;
        ty[(size_t) s] = proc.getType (s);
    }
    const auto m = modeNames[juce::jlimit (0, 4, (int) proc.apvts.getRawParameterValue ("mode")->load())];
    if (act != active || ty != types || h != hold || m != modeText) { active = act; types = ty; hold = h; modeText = m; changed = true; }

    const auto v = proc.getView();
    auto differs = [] (float a, float b) { return std::abs (a - b) > 0.004f; };
    if (v.fromL != view.fromL || v.toL != view.toL || v.fromR != view.fromR || v.toR != view.toR || v.step != view.step
        || differs (v.xL, view.xL) || differs (v.xR, view.xR)) changed = true;
    for (size_t s = 0; s < active.size() && ! changed; ++s) changed = differs (v.gL[s], view.gL[s]) || differs (v.gR[s], view.gR[s]);
    if (changed) { view = v; repaint(); }
    std::array<float, SpaceModProcessor::numSlots> gains {};
    for (size_t i = 0; i < gains.size(); ++i) gains[i] = active[i] ? juce::jmax (v.gL[i], v.gR[i]) : 0.0f;
    if (onFrame) onFrame (gains, v.phase);
}

void SpacemodRingView::paint (juce::Graphics& g)
{
    for (int i = 0; i < SpaceModProcessor::numSlots; ++i)
    {
        const auto k = (size_t) i;
        const auto p = nodePos (i);
        drawFigure (g, types[k], p, figureRadius, active[k] ? juce::jmax (view.gL[k], view.gR[k]) : 0.0f);
        if (! active[k]) { g.setColour (ink.withAlpha (0.62f)); g.fillEllipse (juce::Rectangle<float> (figureRadius * 2.0f, figureRadius * 2.0f).withCentre (p)); }
        if (hold == i + 1 || hover == i)
        {
            g.setColour (hold == i + 1 ? yellow : ivory);
            g.drawEllipse (juce::Rectangle<float> (figureRadius * 2.0f, figureRadius * 2.0f).withCentre (p).expanded (3.5f), hold == i + 1 ? 3.0f : 1.6f);
        }
    }

    // where the motion is
    auto dot = [&] (int from, int to, float x, juce::Colour col)
    {
        if (from < 0 || to < 0) return;
        const auto hub = juce::Point<float> (200.0f, 298.0f) - getPosition().toFloat();
        const float reach = 146.0f;                                 // outside the places, along the rim
        const float a0 = juce::MathConstants<float>::twoPi * (float) from / 5.0f;
        float d = juce::MathConstants<float>::twoPi * (float) (to - from) / 5.0f;
        while (d > juce::MathConstants<float>::pi) d -= juce::MathConstants<float>::twoPi;
        while (d < -juce::MathConstants<float>::pi) d += juce::MathConstants<float>::twoPi;
        const auto p = spacemodprint::turned (hub, a0 + d * x, reach);
        g.setColour (ink);  g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (p));
        g.setColour (col);  g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (p));
    };
    const bool split = view.fromR != view.fromL || view.toR != view.toL || std::abs (view.xR - view.xL) > 0.001f;
    if (split) dot (view.fromR, view.toR, view.xR, rust);
    dot (view.fromL, view.toL, view.xL, yellow);

    juce::String text = modeText;
    if (hold > 0) text = juce::String (mods::info (types[(size_t) (hold - 1)]).name) + " only. Click it to let the wheel turn";
    else
    {
        if (view.step >= 0) text += ", step " + juce::String (view.step + 1);
        if (split) text += "   (left yellow, right red)";
    }
    auto line = getLocalBounds().removeFromBottom (20).toFloat();
    const auto font = typed (*this, 16.0f);
    const float w = juce::GlyphArrangement::getStringWidth (font, text) + 20.0f;
    g.setColour (ink); g.fillRect (line.withSizeKeepingCentre (w, 20.0f));
    g.setColour (ivory);
    g.setFont (font);
    g.drawText (text, line, juce::Justification::centred);
}

//==============================================================================
SpacemodSequenceGrid::SpacemodSequenceGrid (SpaceModProcessor& p) : proc (p)
{
    setTooltip ("Sequence mode plays these steps in order. Top row: the slot (click for the next, right-click for the previous). "
                "Middle: the step length in Rate steps (click / right-click). Bottom: the glide into the next step (drag up or down).");
    startTimerHz (15);
}

juce::Rectangle<float> SpacemodSequenceGrid::cell (int step, int row) const
{
    const float w = (float) getWidth() / (float) SpaceModProcessor::maxSteps;
    const float h = (float) getHeight();
    const float x = (float) step * w + 2.0f;
    const float top = 16.0f, slotH = (h - top) * 0.36f, lenH = (h - top) * 0.24f;
    switch (row)
    {
        case 0:  return { x, top, w - 4.0f, slotH - 3.0f };
        case 1:  return { x, top + slotH, w - 4.0f, lenH - 3.0f };
        default: return { x, top + slotH + lenH, w - 4.0f, h - top - slotH - lenH };
    }
}

int SpacemodSequenceGrid::stepAt (float x) const
{
    return juce::jlimit (0, SpaceModProcessor::maxSteps - 1, (int) (x / ((float) getWidth() / (float) SpaceModProcessor::maxSteps)));
}

void SpacemodSequenceGrid::timerCallback()
{
    std::vector<float> now;
    now.reserve (SpaceModProcessor::maxSteps * 3 + 2);
    for (int i = 0; i < SpaceModProcessor::maxSteps; ++i)
    {
        now.push_back (get (SpaceModProcessor::stepId (i, "slot")));
        now.push_back (get (SpaceModProcessor::stepId (i, "len")));
        now.push_back (get (SpaceModProcessor::stepId (i, "glide")));
    }
    now.push_back (get ("steps"));
    now.push_back (get ("mode"));
    const int st = proc.getView().step;
    if (now != cache || st != playing) { cache = std::move (now); playing = st; repaint(); }
}

void SpacemodSequenceGrid::paint (juce::Graphics& g)
{
    if (cache.empty()) timerCallback();
    if (cache.empty()) return;
    const int steps = (int) cache[(size_t) SpaceModProcessor::maxSteps * 3];
    const bool seqMode = (int) cache[(size_t) SpaceModProcessor::maxSteps * 3 + 1] == 3;

    for (int i = 0; i < SpaceModProcessor::maxSteps; ++i)
    {
        const int slot = (int) cache[(size_t) i * 3];
        const int len = (int) cache[(size_t) i * 3 + 1];
        const float glide = cache[(size_t) i * 3 + 2] * 0.01f;
        const bool used = i < steps, now = i == playing;
        const float alpha = used ? (seqMode ? 1.0f : 0.6f) : 0.25f;
        const auto line = ink.withAlpha (alpha);

        g.setColour (line);
        g.setFont (typed (*this, 13.0f));
        g.drawText (juce::String (i + 1), cell (i, 0).withY (0.0f).withHeight (15.0f), juce::Justification::centred);

        auto c0 = cell (i, 0);
        g.setColour (now ? yellow : ivory.withAlpha (alpha));
        g.fillRect (c0);
        g.setColour (line);
        g.drawRect (c0, 1.4f);
        g.setFont (caps (*this, 21.0f));
        g.drawText (juce::String (slot + 1), c0, juce::Justification::centred);

        auto c1 = cell (i, 1);
        g.drawRect (c1, 1.0f);
        g.setFont (typed (*this, 15.0f));
        g.drawText (lengthNames[juce::jlimit (0, 6, len)], c1, juce::Justification::centred);

        auto c2 = cell (i, 2);                                 // the glide, hatched like the rest of the drawing
        g.setColour (ivory.withAlpha (alpha * 0.7f));
        g.fillRect (c2);
        g.setColour (line);
        g.drawRect (c2, 1.0f);
        const float top = c2.getBottom() - c2.getHeight() * glide;
        for (float y = c2.getBottom() - 1.5f; y > top; y -= 3.0f) g.drawLine (c2.getX(), y, c2.getRight(), y, 1.5f);
    }
}

void SpacemodSequenceGrid::setParam (const juce::String& id, float plainValue)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
        p->endChangeGesture();
    }
}

void SpacemodSequenceGrid::mouseDown (const juce::MouseEvent& e)
{
    const int i = stepAt (e.position.x);
    const int dir = e.mods.isPopupMenu() ? -1 : 1;
    if (cell (i, 0).getBottom() >= e.position.y)
    {
        const int v = (int) get (SpaceModProcessor::stepId (i, "slot"));
        setParam (SpaceModProcessor::stepId (i, "slot"), (float) ((v + dir + SpaceModProcessor::numSlots) % SpaceModProcessor::numSlots));
    }
    else if (cell (i, 1).getBottom() >= e.position.y)
    {
        const int v = (int) get (SpaceModProcessor::stepId (i, "len"));
        setParam (SpaceModProcessor::stepId (i, "len"), (float) ((v + dir + 7) % 7));
    }
    else
    {
        dragParam = proc.apvts.getParameter (SpaceModProcessor::stepId (i, "glide"));
        if (dragParam != nullptr) { dragParam->beginChangeGesture(); mouseDrag (e); }
    }
}

void SpacemodSequenceGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragParam == nullptr) return;
    const int i = stepAt ((float) e.getMouseDownX());
    const auto c = cell (i, 2);
    dragParam->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (c.getBottom() - e.position.y) / c.getHeight()));
}

void SpacemodSequenceGrid::mouseUp (const juce::MouseEvent&)
{
    if (dragParam != nullptr) dragParam->endChangeGesture();
    dragParam = nullptr;
}

void SpacemodSequenceGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = stepAt (e.position.x);
    const int dir = w.deltaY > 0 ? 1 : -1;
    if (cell (i, 0).getBottom() >= e.position.y)
        setParam (SpaceModProcessor::stepId (i, "slot"), (float) juce::jlimit (0, 4, (int) get (SpaceModProcessor::stepId (i, "slot")) + dir));
    else if (cell (i, 1).getBottom() >= e.position.y)
        setParam (SpaceModProcessor::stepId (i, "len"), (float) juce::jlimit (0, 6, (int) get (SpaceModProcessor::stepId (i, "len")) + dir));
    else
        setParam (SpaceModProcessor::stepId (i, "glide"), juce::jlimit (0.0f, 100.0f, get (SpaceModProcessor::stepId (i, "glide")) + 5.0f * (float) dir));
}

//==============================================================================
SpacemodSlotStrip::SpacemodSlotStrip (SpaceModProcessor& p, int s) : proc (p), slot (s)
{
    on.setButtonText (juce::String (slot + 1));
    on.setTooltip ("Switch this place in or out of the wheel");
    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, SpaceModProcessor::slotId (slot, "on"), on);
    addAndMakeVisible (on);

    movement.addItemList (SpaceModProcessor::typeNames(), 1);
    movement.setTooltip ("What turns here. A new movement starts with settings of its own.");
    movement.onChange = [this] { proc.chooseType (slot, movement.getSelectedId() - 1); };
    addAndMakeVisible (movement);

    setupKnob (speed, "speed", "SPEED");
    setupKnob (depth, "depth", "DEPTH");
    setupKnob (color, "color", "COLOR");
    setupKnob (level, "level", "LEVEL");
    setupKnob (pan,   "pan",   "PAN");
    speed.s.setTooltip ("How fast this movement goes. The rotary speaker speeds up and slows down like the real thing.");
    depth.s.setTooltip ("How far this movement goes");
    showType (proc.getType (slot));
}

void SpacemodSlotStrip::setupKnob (Knob& k, const char* what, const juce::String& title)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 17);
    addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setMinimumHorizontalScale (0.7f);
    k.l.setBorderSize ({});
    addAndMakeVisible (k.l);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, SpaceModProcessor::slotId (slot, what), k.s);
}

void SpacemodSlotStrip::showType (int type)
{
    if (type == shown) return;
    shown = type;
    movement.setSelectedId (type + 1, juce::dontSendNotification);
    color.l.setText (mods::info (type).color, juce::dontSendNotification);
    color.s.setTooltip (mods::info (type).colorHelp);
    repaint();
}

void SpacemodSlotStrip::frame (float gain, float phase)
{
    showType (proc.getType (slot));
    if (std::abs (gain - lamp) > 0.02f || (gain > 0.004f) != (lamp > 0.004f)) { lamp = gain; repaint (0, 0, 46, 48); repaint (scope); }
    if (gain > 0.004f && std::abs (phase - turn) > 0.004f) { turn = phase; repaint (scope); }
}

void SpacemodSlotStrip::paint (juce::Graphics& g)
{
    card (g, getLocalBounds().toFloat().reduced (1.0f, 1.0f).withTrimmedBottom (3.0f).withTrimmedRight (2.0f));
    drawFigure (g, shown, { 27.0f, 27.0f }, 16.0f, lamp);

    // the little oscillograph: one turn of this movement, and where it is now
    const auto r = scope.toFloat();
    g.setColour (ink); g.fillRect (r);
    {
        juce::Graphics::ScopedSaveState st (g);
        g.reduceClipRegion (scope);
        g.setColour (ivory.withAlpha (0.16f));
        for (int i = 1; i < 12; ++i) g.drawVerticalLine (juce::roundToInt (r.getX() + r.getWidth() * (float) i / 12.0f), r.getY(), r.getBottom());
        for (int i = 1; i < 3; ++i) g.drawHorizontalLine (juce::roundToInt (r.getY() + r.getHeight() * (float) i / 3.0f), r.getX(), r.getRight());
        const float col = (float) color.s.getValue() * 0.01f, tall = (0.25f + 0.75f * (float) depth.s.getValue() * 0.01f) * (r.getHeight() - 8.0f);
        auto at = [&] (float x) { return juce::Point<float> (r.getX() + x * r.getWidth(), r.getCentreY() + tall * (0.5f - mods::Engine::shape (shown, x, col))); };
        juce::Path p;
        const int points = juce::jmax (40, (int) r.getWidth());
        for (int i = 0; i <= points; ++i) { const auto q = at ((float) i / (float) points); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
        g.setColour (ivory.withAlpha (lamp > 0.004f ? 0.95f : 0.45f));
        g.strokePath (p, juce::PathStrokeType (1.5f));
        if (lamp > 0.004f)
        {
            const auto q = at (turn);
            g.setColour (yellow.withAlpha (0.35f * lamp)); g.fillEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre (q));
            g.setColour (yellow.withAlpha (0.3f + 0.7f * lamp)); g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (q));
        }
    }
}

void SpacemodSlotStrip::resized()
{
    for (auto* k : { &speed, &depth, &color, &level, &pan }) k->l.setFont (caps (*this, 11.5f));
    auto in = getLocalBounds().reduced (11, 11).withTrimmedRight (2);
    auto top = in.removeFromTop (32);
    top.removeFromLeft (35);
    on.setBounds (top.removeFromLeft (44));
    movement.setBounds (top.withSizeKeepingCentre (top.getWidth(), 26));
    in.removeFromTop (5);
    scope = in.removeFromTop (30);
    in.removeFromTop (5);
    auto knobRow = [] (juce::Rectangle<int> r, std::initializer_list<Knob*> ks, int cells)
    {
        const int cw = r.getWidth() / cells;
        r = r.withSizeKeepingCentre (cw * (int) ks.size(), r.getHeight());
        for (auto* k : ks)
        {
            auto c = r.removeFromLeft (cw);
            k->l.setBounds (c.removeFromTop (14).expanded (3, 0));
            k->s.setBounds (c);
        }
    };
    const int h = (in.getHeight() - 5) / 2;
    knobRow (in.removeFromTop (h), { &speed, &depth, &color }, 3);
    in.removeFromTop (5);
    knobRow (in, { &level, &pan }, 3);
}

//==============================================================================
SpaceModEditor::SpaceModEditor (SpaceModProcessor& p)
    : AudioProcessorEditor (&p), processor (p), ring (p), grid (p)
{
    setLookAndFeel (&look);
    setOpaque (true);
    panel = juce::ImageCache::getFromMemory (SpaceModArt::panel_jpg, SpaceModArt::panel_jpgSize);
    auto& s = processor.apvts;
    addAndMakeVisible (content);      // first, so every control gets the look as it is made

    content.addAndMakeVisible (ring);
    content.addAndMakeVisible (grid);
    for (int i = 0; i < SpaceModProcessor::numSlots; ++i)
    {
        strips.push_back (std::make_unique<SpacemodSlotStrip> (processor, i));
        content.addAndMakeVisible (*strips.back());
    }

    setupSelector (mode, "mode", "MODE");
    setupSelector (curve, "curve", "FADE CURVE");
    setupSelector (speeds, "speeds", "EFFECT SPEEDS");
    setupSelector (division, "division", "DIVISION");
    mode.box.setTooltip ("Rotate: 1, 2, 3, 4, 5 and round. Ping-pong: there and back. Random: a different movement each step. "
                         "Sequence: the steps below. Manual: the Morph knob.");
    curve.box.setTooltip ("How one movement fades into the next. Even loudness and S-curve listen to the two, so the level does not swell on the way.");
    speeds.box.setTooltip ("As set: the Speed knobs. On the beat: each movement takes the note length nearest to its Speed, in time with the song.");
    content.addAndMakeVisible (syncToggle);
    syncToggle.setTooltip ("The wheel follows the song's tempo (steps of the Division). Off: steps of the Rate time.");
    syncAtt = std::make_unique<BA> (s, "sync", syncToggle);

    setupKnob (rate,   "rate",   "RATE");
    setupKnob (glide,  "glide",  "GLIDE");
    setupKnob (spread, "spread", "SPREAD");
    setupKnob (morph,  "morph",  "MORPH");
    setupKnob (breeze, "breeze", "BREEZE");
    setupKnob (mix,    "mix",    "MIX");
    setupKnob (output, "output", "OUTPUT");
    rate.s.setTooltip ("Time of one step when Tempo sync is off");
    glide.s.setTooltip ("How much of each step is spent moving to the next movement: 0 % jumps, 100 % is always on the move");
    spread.s.setTooltip ("Puts the right channel ahead of the left on the wheel: at 100 % each ear hears the next movement");
    morph.s.setTooltip ("Manual mode: once around the wheel. Automate it or ride it live.");
    breeze.s.setTooltip ("A slow wandering of every movement's speed and depth that never repeats, so nothing sounds like a machine");
    mix.s.setTooltip ("100 %: the movements as they are, each with its own share of the straight sound. Lower adds more straight sound.");

    stepsSlider.setSliderStyle (juce::Slider::IncDecButtons);
    stepsSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 36, 22);
    stepsSlider.setTooltip ("How many steps the sequence plays");
    stepsAtt = std::make_unique<SA> (s, "steps", stepsSlider);
    content.addAndMakeVisible (stepsSlider);
    stepsLabel.setText ("STEPS", juce::dontSendNotification);
    stepsLabel.setFont (look.titleFont (12.0f));
    content.addAndMakeVisible (stepsLabel);

    juce::StringArray factory;
    for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "Space Mod", factory, [this] (int i) { processor.applyPreset (i); });
    content.addAndMakeVisible (*presets);
    ring.onFrame = [this] (const auto& gains, const auto& phase) { for (size_t i = 0; i < strips.size(); ++i) strips[i]->frame (gains[i], phase[i]); };

    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);

    for (auto* id : { "mode", "sync", "hold" }) s.addParameterListener (id, this);
    updateEnablement();
    sendLookAndFeelChange();          // the value boxes were made before the look reached them
}

SpaceModEditor::~SpaceModEditor()
{
    for (auto* id : { "mode", "sync", "hold" }) processor.apvts.removeParameterListener (id, this);
    cancelPendingUpdate();
    setLookAndFeel (nullptr);
}

void SpaceModEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    content.addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setFont (look.titleFont (13.5f));
    content.addAndMakeVisible (k.l);
    k.att = std::make_unique<SA> (processor.apvts, id, k.s);
}

void SpaceModEditor::setupSelector (Selector& sel, const juce::String& id, const juce::String& title)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id)))
        sel.box.addItemList (c->choices, 1);
    content.addAndMakeVisible (sel.box);
    sel.l.setText (title, juce::dontSendNotification);
    sel.l.setJustificationType (juce::Justification::centredLeft);
    sel.l.setFont (look.titleFont (12.0f));
    content.addAndMakeVisible (sel.l);
    sel.att = std::make_unique<CA> (processor.apvts, id, sel.box);
}

void SpaceModEditor::updateEnablement()
{
    const int m = (int) processor.apvts.getRawParameterValue ("mode")->load();
    const bool sync = processor.apvts.getRawParameterValue ("sync")->load() > 0.5f;
    const bool turning = processor.apvts.getRawParameterValue ("hold")->load() < 0.5f;
    rate.s.setEnabled (turning && ! sync && m != 4);
    division.box.setEnabled (turning && sync && m != 4);
    syncToggle.setEnabled (turning && m != 4);
    glide.s.setEnabled (turning && m <= 2);
    spread.s.setEnabled (turning);
    morph.s.setEnabled (turning && m == 4);
    stepsSlider.setEnabled (turning && m == 3);
    for (auto* k : { &rate, &glide, &spread, &morph }) k->l.setAlpha (k->s.isEnabled() ? 1.0f : 0.4f);
}

//==============================================================================
void SpaceModEditor::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (panel, getLocalBounds().toFloat());
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    auto box = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        card (g, r.toFloat().reduced (1.0f));
        g.setColour (ink);
        g.setFont (look.titleFont (15.0f));
        g.drawText (title, r.getX() + 15, r.getY() + 11, 300, 16, juce::Justification::centredLeft);
    };
    box (motionPanel, "Motion");
    box (seqPanel, "Sequence");
}

void SpaceModEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void SpaceModEditor::layout()
{
    presets->setBounds (604, 34, 434, 28);
    ring.setBounds (wheelArea);

    motionPanel = { 392, 84, 652, 214 };
    {
        auto in = motionPanel.reduced (15, 11);
        in.removeFromTop (18);
        auto row = in.removeFromTop (44);
        auto sel = [&] (Selector& s, int w)
        {
            auto c = row.removeFromLeft (w);
            s.l.setBounds (c.removeFromTop (16));
            s.box.setBounds (c.withHeight (26));
            row.removeFromLeft (10);
        };
        sel (mode, 122); sel (curve, 130); sel (speeds, 114);
        syncToggle.setBounds (row.removeFromLeft (108).withTrimmedTop (16).withHeight (26));
        sel (division, 98);
        in.removeFromTop (8);
        const int w = in.getWidth() / 7;
        for (auto* k : { &rate, &glide, &spread, &morph, &breeze, &mix, &output })
        {
            auto c = in.removeFromLeft (w);
            k->l.setBounds (c.removeFromTop (16));
            k->s.setBounds (c);
        }
    }
    seqPanel = { 392, 306, 652, 178 };
    {
        auto in = seqPanel.reduced (15, 12);
        auto head = in.removeFromTop (22).removeFromRight (150);
        stepsLabel.setBounds (head.removeFromLeft (50));
        stepsSlider.setBounds (head);
        in.removeFromTop (3);
        grid.setBounds (in);
    }

    juce::Rectangle<int> area (32, 494, 1016, 268);
    const int gap = 6, w = (area.getWidth() - gap * (SpaceModProcessor::numSlots - 1)) / SpaceModProcessor::numSlots;
    for (auto& s : strips)
    {
        s->setBounds (area.removeFromLeft (w));
        area.removeFromLeft (gap);
    }
}
