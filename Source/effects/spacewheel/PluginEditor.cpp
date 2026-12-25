#include "PluginEditor.h"

using namespace spacewheel;

namespace
{
    const juce::StringArray modeNames { "Rotate", "Ping-pong", "Random", "Sequence", "Manual" };
    const juce::StringArray lengthNames { "1/4", "1/2", "1", "1 1/2", "2", "3", "4" };

    // where the figures are in the panel picture (art/make-panel.py prints these)
    const juce::Rectangle<int> wheelArea { 28, 108, 344, 376 };
    const juce::Point<float> figures[] { { 197.6f, 182.6f }, { 299.1f, 256.8f }, { 260.6f, 376.8f }, { 134.3f, 376.8f }, { 95.1f, 256.8f } };
    constexpr float figureRadius = 31.0f;

    juce::Font caps (juce::Component& c, float h)
    {
        if (auto* l = dynamic_cast<spacewheel::Look*> (&c.getLookAndFeel())) return l->titleFont (h);
        return juce::Font (juce::FontOptions (h));
    }
    juce::Font typed (juce::Component& c, float h)
    {
        if (auto* l = dynamic_cast<spacewheel::Look*> (&c.getLookAndFeel())) return l->labelFont (h);
        return juce::Font (juce::FontOptions (h));
    }
    void frame (juce::Graphics& g, juce::Rectangle<float> r)      // a double rule, as round the panel
    {
        g.setColour (ink);
        g.drawRect (r, 1.8f);
        g.drawRect (r.reduced (3.5f), 0.7f);
    }
}

//==============================================================================
RingView::RingView (SpaceWheelProcessor& p) : proc (p)
{
    setInterceptsMouseClicks (false, false);
    setOpaque (false);
    startTimerHz (20);
}

juce::Point<float> RingView::nodePos (int slot) const { return figures[slot] - getPosition().toFloat(); }

void RingView::timerCallback()
{
    bool changed = false;
    if (++tick % 10 == 0 || modeText.isEmpty())
    {
        std::array<bool, SpaceWheelProcessor::numSlots> act {};
        for (int s = 0; s < SpaceWheelProcessor::numSlots; ++s)
            act[(size_t) s] = proc.hasIr (s) && proc.apvts.getRawParameterValue (SpaceWheelProcessor::slotId (s, "on"))->load() > 0.5f;
        const auto m = modeNames[juce::jlimit (0, 4, (int) proc.apvts.getRawParameterValue ("mode")->load())];
        if (act != active || m != modeText) { active = act; modeText = m; changed = true; }
    }
    const auto v = proc.getView();
    auto differs = [] (float a, float b) { return std::abs (a - b) > 0.004f; };
    if (v.fromL != view.fromL || v.toL != view.toL || v.fromR != view.fromR || v.toR != view.toR || v.step != view.step
        || differs (v.xL, view.xL) || differs (v.xR, view.xR)) changed = true;
    for (int s = 0; s < SpaceWheelProcessor::numSlots && ! changed; ++s)
        changed = differs (v.gL[(size_t) s], view.gL[(size_t) s]) || differs (v.gR[(size_t) s], view.gR[(size_t) s]);
    if (changed)
    {
        view = v;
        repaint();
        std::array<float, SpaceWheelProcessor::numSlots> gains {};
        for (size_t i = 0; i < gains.size(); ++i) gains[i] = active[i] ? juce::jmax (v.gL[i], v.gR[i]) : 0.0f;
        if (onGains) onGains (gains);
    }
}

void RingView::paint (juce::Graphics& g)
{
    for (int i = 0; i < SpaceWheelProcessor::numSlots; ++i)
    {
        const auto p = nodePos (i);
        const float gain = active[(size_t) i] ? juce::jmax (view.gL[(size_t) i], view.gR[(size_t) i]) : 0.0f;
        if (gain > 0.004f) drawFigure (g, i, p, figureRadius, gain);
        else if (! active[(size_t) i])                         // off or empty: the plate is greyed over
        {
            g.setColour (zinc.withAlpha (0.55f));
            g.fillEllipse (juce::Rectangle<float> (figureRadius * 2.0f, figureRadius * 2.0f).withCentre (p));
        }
    }

    // where the motion is
    auto dot = [&] (int from, int to, float x, juce::Colour col)
    {
        if (from < 0 || to < 0) return;
        const auto a = nodePos (from), b = nodePos (to), p = a + (b - a) * x;
        g.setColour (ink);  g.fillEllipse (juce::Rectangle<float> (17.0f, 17.0f).withCentre (p));
        g.setColour (col);  g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (p));
    };
    const bool split = view.fromR != view.fromL || view.toR != view.toL || std::abs (view.xR - view.xL) > 0.001f;
    if (split) dot (view.fromR, view.toR, view.xR, oxide);
    dot (view.fromL, view.toL, view.xL, ivory);

    juce::String text = modeText;
    if (view.step >= 0) text += ", step " + juce::String (view.step + 1);
    if (split) text += "   (left ivory, right red)";
    g.setColour (ink);
    g.setFont (typed (*this, 16.0f));
    g.drawText (text, getLocalBounds().removeFromBottom (18), juce::Justification::centred);
}

//==============================================================================
SequenceGrid::SequenceGrid (SpaceWheelProcessor& p) : proc (p)
{
    setTooltip ("Sequence mode plays these steps in order. Top row: the slot (click for the next, right-click for the previous). "
                "Middle: the step length in Rate steps (click / right-click). Bottom: the glide into the next step (drag up or down).");
    startTimerHz (15);
}

juce::Rectangle<float> SequenceGrid::cell (int step, int row) const
{
    const float w = (float) getWidth() / (float) SpaceWheelProcessor::maxSteps;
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

int SequenceGrid::stepAt (float x) const
{
    return juce::jlimit (0, SpaceWheelProcessor::maxSteps - 1, (int) (x / ((float) getWidth() / (float) SpaceWheelProcessor::maxSteps)));
}

void SequenceGrid::timerCallback()
{
    std::vector<float> now;
    now.reserve (SpaceWheelProcessor::maxSteps * 3 + 2);
    for (int i = 0; i < SpaceWheelProcessor::maxSteps; ++i)
    {
        now.push_back (get (SpaceWheelProcessor::stepId (i, "slot")));
        now.push_back (get (SpaceWheelProcessor::stepId (i, "len")));
        now.push_back (get (SpaceWheelProcessor::stepId (i, "glide")));
    }
    now.push_back (get ("steps"));
    now.push_back (get ("mode"));
    const int st = proc.getView().step;
    if (now != cache || st != playing) { cache = std::move (now); playing = st; repaint(); }
}

void SequenceGrid::paint (juce::Graphics& g)
{
    if (cache.empty()) timerCallback();
    if (cache.empty()) return;
    const int steps = (int) cache[(size_t) SpaceWheelProcessor::maxSteps * 3];
    const bool seqMode = (int) cache[(size_t) SpaceWheelProcessor::maxSteps * 3 + 1] == 3;

    for (int i = 0; i < SpaceWheelProcessor::maxSteps; ++i)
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

void SequenceGrid::setParam (const juce::String& id, float plainValue)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
        p->endChangeGesture();
    }
}

void SequenceGrid::mouseDown (const juce::MouseEvent& e)
{
    const int i = stepAt (e.position.x);
    const int dir = e.mods.isPopupMenu() ? -1 : 1;
    if (cell (i, 0).getBottom() >= e.position.y)
    {
        const int v = (int) get (SpaceWheelProcessor::stepId (i, "slot"));
        setParam (SpaceWheelProcessor::stepId (i, "slot"), (float) ((v + dir + SpaceWheelProcessor::numSlots) % SpaceWheelProcessor::numSlots));
    }
    else if (cell (i, 1).getBottom() >= e.position.y)
    {
        const int v = (int) get (SpaceWheelProcessor::stepId (i, "len"));
        setParam (SpaceWheelProcessor::stepId (i, "len"), (float) ((v + dir + 7) % 7));
    }
    else
    {
        dragParam = proc.apvts.getParameter (SpaceWheelProcessor::stepId (i, "glide"));
        if (dragParam != nullptr) { dragParam->beginChangeGesture(); mouseDrag (e); }
    }
}

void SequenceGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragParam == nullptr) return;
    const int i = stepAt ((float) e.getMouseDownX());
    const auto c = cell (i, 2);
    dragParam->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (c.getBottom() - e.position.y) / c.getHeight()));
}

void SequenceGrid::mouseUp (const juce::MouseEvent&)
{
    if (dragParam != nullptr) dragParam->endChangeGesture();
    dragParam = nullptr;
}

void SequenceGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = stepAt (e.position.x);
    const int dir = w.deltaY > 0 ? 1 : -1;
    if (cell (i, 0).getBottom() >= e.position.y)
        setParam (SpaceWheelProcessor::stepId (i, "slot"), (float) juce::jlimit (0, 4, (int) get (SpaceWheelProcessor::stepId (i, "slot")) + dir));
    else if (cell (i, 1).getBottom() >= e.position.y)
        setParam (SpaceWheelProcessor::stepId (i, "len"), (float) juce::jlimit (0, 6, (int) get (SpaceWheelProcessor::stepId (i, "len")) + dir));
    else
        setParam (SpaceWheelProcessor::stepId (i, "glide"), juce::jlimit (0.0f, 100.0f, get (SpaceWheelProcessor::stepId (i, "glide")) + 5.0f * (float) dir));
}

//==============================================================================
SlotStrip::SlotStrip (SpaceWheelProcessor& p, int s, std::function<void (const juce::String&)> r)
    : proc (p), slot (s), report (std::move (r))
{
    on.setButtonText (juce::String (slot + 1));
    on.setTooltip ("Switch this space in or out of the wheel");
    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, SpaceWheelProcessor::slotId (slot, "on"), on);
    addAndMakeVisible (on);

    name.setColour (juce::Label::textColourId, ink);
    name.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (name);

    const auto names = SpaceWheelProcessor::sourceNames();
    source.addSectionHeading ("Your impulse response");
    for (int i = 0; i < SpaceWheelProcessor::firstRoom; ++i) source.addItem (names[i], i + 1);
    source.addSectionHeading ("Coded rooms, no file needed");
    for (int i = SpaceWheelProcessor::firstRoom; i < names.size(); ++i) source.addItem (names[i], i + 1);
    source.setTooltip ("Real IR: the impulse response itself, the most work for the computer. Light IR: its real first part with a coded tail. "
                       "Coded copy: all code, tuned to the IR, the least work. Or one of the coded rooms.");
    sourceAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, SpaceWheelProcessor::slotId (slot, "source"), source);
    addAndMakeVisible (source);

    for (auto* b : { &loadBtn, &pairBtn, &prevBtn, &nextBtn, &clearBtn }) addAndMakeVisible (b);
    loadBtn.setTooltip ("Load a mono or stereo IR into this slot (a file named like Hall_L / Hall_R brings its partner). You can also drop files here.");
    pairBtn.setTooltip ("Pick two mono files, left and right, to use as one stereo IR");
    prevBtn.setTooltip ("Previous IR of the loaded folder");
    nextBtn.setTooltip ("Next IR of the loaded folder");
    clearBtn.setTooltip ("Empty this slot");
    loadBtn.onClick = [this] { chooseFile(); };
    pairBtn.onClick = [this] { choosePair(); };
    clearBtn.onClick = [this] { proc.clearIr (slot); };
    prevBtn.onClick = [this] { juce::String e; if (! proc.stepSlot (slot, -1, e)) report (e); };
    nextBtn.onClick = [this] { juce::String e; if (! proc.stepSlot (slot, 1, e)) report (e); };

    setupKnob (level,  "level",  "LEVEL");
    setupKnob (pan,    "pan",    "PAN");
    setupKnob (size,   "size",   "SIZE");
    setupKnob (start,  "start",  "START");
    setupKnob (length, "length", "LENGTH");
    start.s.setTooltip ("Trims the start of this space");
    length.s.setTooltip ("How long this space is. Full = all of it. A real IR is cut there with a short fade; a light or coded one rings for that long instead");
    size.s.setTooltip ("Stretches or squeezes this space in time: bigger or smaller");
    refresh();
}

SlotStrip::~SlotStrip() = default;

void SlotStrip::setupKnob (Knob& k, const char* what, const juce::String& title)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 17);
    addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.l);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, SpaceWheelProcessor::slotId (slot, what), k.s);
}

void SlotStrip::refresh()
{
    const auto n = proc.getSlotName (slot);
    name.setText (n.isNotEmpty() ? n : juce::String ("empty"), juce::dontSendNotification);
    const auto info = proc.getSlotInfo (slot);
    name.setTooltip (info);
    const bool hasFolder = proc.getFolderSize() > 0;
    prevBtn.setEnabled (hasFolder);
    nextBtn.setEnabled (hasFolder);
    clearBtn.setEnabled (proc.hasIr (slot));
    repaint();
}

void SlotStrip::setLamp (float gain)
{
    if (std::abs (gain - lamp) < 0.02f && (gain > 0.004f) == (lamp > 0.004f)) return;
    lamp = gain;
    repaint (0, 0, 44, 46);
}

void SlotStrip::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (dragOver ? yellow.withAlpha (0.45f) : ivory.withAlpha (0.28f));
    g.fillRect (b);
    frame (g, b);
    drawFigure (g, slot, { 25.0f, 25.0f }, 16.0f, lamp);
}

void SlotStrip::resized()
{
    name.setFont (typed (*this, 16.0f));
    for (auto* k : { &level, &pan, &size, &start, &length }) k->l.setFont (caps (*this, 12.0f));
    auto in = getLocalBounds().reduced (9, 9);
    auto top = in.removeFromTop (32);
    top.removeFromLeft (34);
    on.setBounds (top.removeFromLeft (46));
    name.setBounds (top);
    in.removeFromTop (4);
    source.setBounds (in.removeFromTop (26));
    in.removeFromTop (5);
    auto row = in.removeFromTop (24);
    const int w = row.getWidth();
    loadBtn.setBounds (row.removeFromLeft (w * 26 / 100)); row.removeFromLeft (3);
    pairBtn.setBounds (row.removeFromLeft (w * 20 / 100)); row.removeFromLeft (3);
    prevBtn.setBounds (row.removeFromLeft (w * 12 / 100)); row.removeFromLeft (2);
    nextBtn.setBounds (row.removeFromLeft (w * 12 / 100)); row.removeFromLeft (3);
    clearBtn.setBounds (row);
    in.removeFromTop (7);

    auto knobRow = [] (juce::Rectangle<int> r, std::initializer_list<Knob*> ks, int cells)
    {
        const int cw = r.getWidth() / cells;
        r = r.withSizeKeepingCentre (cw * (int) ks.size(), r.getHeight());
        for (auto* k : ks)
        {
            auto c = r.removeFromLeft (cw);
            k->l.setBounds (c.removeFromTop (14));
            k->s.setBounds (c);
        }
    };
    const int h = in.getHeight() / 2;
    knobRow (in.removeFromTop (h), { &level, &pan, &size }, 3);
    knobRow (in, { &start, &length }, 3);
}

void SlotStrip::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load an impulse response into slot " + juce::String (slot + 1),
                                                   proc.getLastIrFolder(), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              juce::String err;
                              if (f != juce::File() && ! proc.loadIrFile (slot, f, err)) report (err);
                          });
}

void SlotStrip::choosePair()
{
    chooser = std::make_unique<juce::FileChooser> ("Pick the left and the right IR (two files)", proc.getLastIrFolder(),
                                                   "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto files = fc.getResults();
                              if (files.size() != 2) { if (! files.isEmpty()) report ("Pick exactly two files: the left and the right IR"); return; }
                              std::string base;
                              if (irlib::sideOf (files[0].getFileNameWithoutExtension().toStdString(), base) == 1) files.swap (0, 1);
                              juce::String err;
                              if (! proc.loadIrPair (slot, files[0], files[1], err)) report (err);
                          });
}

bool SlotStrip::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac") || juce::File (f).isDirectory()) return true;
    return false;
}

void SlotStrip::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    repaint();
    // a folder fills all the slots; two files dropped on a slot become its left / right pair; one file loads here;
    // more files fill this slot and the ones after it
    juce::StringArray irs;
    for (const auto& f : files)
    {
        const juce::File file (f);
        if (file.isDirectory()) { juce::String m; proc.loadFolder (file, m); report (m); return; }
        if (file.hasFileExtension ("wav;aif;aiff;flac")) irs.add (f);
    }
    juce::String err;
    if (irs.size() == 2)
    {
        juce::File a (irs[0]), b (irs[1]);
        std::string base;
        if (irlib::sideOf (a.getFileNameWithoutExtension().toStdString(), base) == 1) std::swap (a, b);
        if (! proc.loadIrPair (slot, a, b, err)) report (err);
    }
    else if (irs.size() == 1) { if (! proc.loadIrFile (slot, juce::File (irs[0]), err)) report (err); }
    else if (irs.size() > 2) { juce::String m; proc.loadFiles (irs, slot, m); report (m); }
}

//==============================================================================
SpaceWheelEditor::SpaceWheelEditor (SpaceWheelProcessor& p)
    : AudioProcessorEditor (&p), processor (p), ring (p), grid (p)
{
    setLookAndFeel (&look);
    setOpaque (true);
    panel = juce::ImageCache::getFromMemory (SpaceWheelArt::panel_jpg, SpaceWheelArt::panel_jpgSize);
    auto& s = processor.apvts;
    addAndMakeVisible (content);      // first, so every control gets the look as it is made

    content.addAndMakeVisible (ring);
    content.addAndMakeVisible (grid);
    for (int i = 0; i < SpaceWheelProcessor::numSlots; ++i)
    {
        strips.push_back (std::make_unique<SlotStrip> (processor, i, [this] (const juce::String& m) { showStatus (m); }));
        content.addAndMakeVisible (*strips.back());
    }

    folderBtn.setTooltip ("Pick a folder of IRs (sub-folders included): left / right files are joined into pairs and the first five "
                          "go into the slots. Each slot can then step through the folder with < and >. You can also drop a folder anywhere.");
    folderBtn.onClick = [this] { chooseFolder(); };
    content.addAndMakeVisible (folderBtn);
    storeToggle.setTooltip ("Keep the impulse responses themselves in the session and in presets, so they work without the files "
                            "(on another computer, or after the files have moved)");
    storeToggle.setToggleState (processor.getStoreIrInState(), juce::dontSendNotification);
    storeToggle.onClick = [this] { processor.setStoreIrInState (storeToggle.getToggleState()); };
    content.addAndMakeVisible (storeToggle);
    status.setFont (look.labelFont (16.0f));
    status.setMinimumHorizontalScale (0.7f);
    content.addAndMakeVisible (status);

    setupSelector (mode, "mode", "MODE");
    setupSelector (curve, "curve", "FADE CURVE");
    setupSelector (tails, "tails", "TAILS");
    setupSelector (division, "division", "DIVISION");
    mode.box.setTooltip ("Rotate: 1, 2, 3, 4, 5 and round. Ping-pong: there and back. Random: a different space each step. "
                         "Sequence: the steps below. Manual: the Morph knob.");
    curve.box.setTooltip ("How one space fades into the next");
    tails.box.setTooltip ("Ring out: the motion feeds the spaces and each one's tail rings on after it moves on. "
                          "Follow: the motion switches the spaces' outputs, tails included.");
    content.addAndMakeVisible (syncToggle);
    syncToggle.setTooltip ("Follow the host's tempo (steps of the Division). Off: steps of the Rate time.");
    syncAtt = std::make_unique<BA> (s, "sync", syncToggle);

    setupKnob (rate,   "rate",   "RATE");
    setupKnob (glide,  "glide",  "GLIDE");
    setupKnob (spread, "spread", "SPREAD");
    setupKnob (morph,  "morph",  "MORPH");
    setupKnob (mix,    "mix",    "MIX");
    setupKnob (output, "output", "OUTPUT");
    rate.s.setTooltip ("Time of one step when Tempo sync is off");
    glide.s.setTooltip ("How much of each step is spent moving to the next space: 0 % jumps, 100 % is always moving");
    spread.s.setTooltip ("Puts the right channel ahead of the left on the wheel: at 100 % each ear hears the next space");
    morph.s.setTooltip ("Manual mode: once around the wheel. Automate it or ride it live.");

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
    presets = std::make_unique<ufx::PresetBar> (processor, "SpaceWheel", factory, [this] (int i) { processor.applyPreset (i); });
    content.addAndMakeVisible (*presets);
    ring.onGains = [this] (const auto& gains) { for (size_t i = 0; i < strips.size(); ++i) strips[i]->setLamp (gains[i]); };

    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);

    processor.addChangeListener (this);
    s.addParameterListener ("mode", this);
    s.addParameterListener ("sync", this);
    updateEnablement();
    changeListenerCallback (nullptr);
    sendLookAndFeelChange();          // the value boxes were made before the look reached them
}

SpaceWheelEditor::~SpaceWheelEditor()
{
    processor.apvts.removeParameterListener ("mode", this);
    processor.apvts.removeParameterListener ("sync", this);
    cancelPendingUpdate();
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void SpaceWheelEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title)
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

void SpaceWheelEditor::setupSelector (Selector& sel, const juce::String& id, const juce::String& title)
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

void SpaceWheelEditor::updateEnablement()
{
    const int m = (int) processor.apvts.getRawParameterValue ("mode")->load();
    const bool sync = processor.apvts.getRawParameterValue ("sync")->load() > 0.5f;
    rate.s.setEnabled (! sync && m != 4);
    division.box.setEnabled (sync && m != 4);
    syncToggle.setEnabled (m != 4);
    glide.s.setEnabled (m <= 2);
    morph.s.setEnabled (m == 4);
    stepsSlider.setEnabled (m == 3);
    for (auto* c : { (juce::Component*) &rate.l, (juce::Component*) &glide.l, (juce::Component*) &morph.l })
        c->setAlpha (c == &rate.l ? (rate.s.isEnabled() ? 1.0f : 0.4f) : c == &glide.l ? (glide.s.isEnabled() ? 1.0f : 0.4f) : (morph.s.isEnabled() ? 1.0f : 0.4f));
}

void SpaceWheelEditor::showStatus (const juce::String& m)
{
    if (m.isNotEmpty()) status.setText (m, juce::dontSendNotification);
}

void SpaceWheelEditor::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Pick a folder of impulse responses", processor.getLastIrFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto dir = fc.getResult();
                              if (! dir.isDirectory()) return;
                              juce::String m;
                              processor.loadFolder (dir, m);
                              showStatus (m);
                          });
}

bool SpaceWheelEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac") || juce::File (f).isDirectory()) return true;
    return false;
}

void SpaceWheelEditor::filesDropped (const juce::StringArray& files, int, int)
{
    // dropped outside a slot: a folder fills the slots, files fill them from slot 1
    juce::StringArray irs;
    for (const auto& f : files)
    {
        const juce::File file (f);
        if (file.isDirectory()) { juce::String m; processor.loadFolder (file, m); showStatus (m); return; }
        if (file.hasFileExtension ("wav;aif;aiff;flac")) irs.add (f);
    }
    if (! irs.isEmpty()) { juce::String m; processor.loadFiles (irs, 0, m); showStatus (m); }
}

void SpaceWheelEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    for (auto& s : strips) s->refresh();
    storeToggle.setToggleState (processor.getStoreIrInState(), juce::dontSendNotification);
    const auto st = processor.getStatus();
    if (st.isNotEmpty()) status.setText (st, juce::dontSendNotification);
    else if (status.getText().isEmpty())
        status.setText ("Load a folder, drop an IR on a slot, or choose a coded room for it", juce::dontSendNotification);
}

//==============================================================================
void SpaceWheelEditor::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (panel, getLocalBounds().toFloat());
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    auto box = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (ivory.withAlpha (0.28f));
        g.fillRect (r.toFloat().reduced (1.0f));
        frame (g, r.toFloat().reduced (1.0f));
        g.setColour (ink);
        g.setFont (look.titleFont (14.0f));
        g.drawText (title, r.getX() + 14, r.getY() + 7, 300, 16, juce::Justification::centredLeft);
    };
    box (motionPanel, "Motion");
    box (seqPanel, "Sequence");
}

void SpaceWheelEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void SpaceWheelEditor::layout()
{
    presets->setBounds (600, 30, 436, 28);
    auto bar = juce::Rectangle<int> (392, 74, 652, 28);
    folderBtn.setBounds (bar.removeFromLeft (110)); bar.removeFromLeft (10);
    storeToggle.setBounds (bar.removeFromLeft (170)); bar.removeFromLeft (6);
    status.setBounds (bar);
    ring.setBounds (wheelArea);

    motionPanel = { 392, 110, 652, 200 };
    {
        auto in = motionPanel.reduced (14, 9);
        in.removeFromTop (17);
        auto row = in.removeFromTop (44);
        auto sel = [&] (Selector& s, int w)
        {
            auto c = row.removeFromLeft (w);
            s.l.setBounds (c.removeFromTop (16));
            s.box.setBounds (c.withHeight (26));
            row.removeFromLeft (10);
        };
        sel (mode, 122); sel (curve, 126); sel (tails, 106);
        syncToggle.setBounds (row.removeFromLeft (114).withTrimmedTop (16).withHeight (26));
        sel (division, 104);
        in.removeFromTop (6);
        const int w = in.getWidth() / 6;
        for (auto* k : { &rate, &glide, &spread, &morph, &mix, &output })
        {
            auto c = in.removeFromLeft (w);
            k->l.setBounds (c.removeFromTop (16));
            k->s.setBounds (c);
        }
    }
    seqPanel = { 392, 318, 652, 166 };
    {
        auto in = seqPanel.reduced (14, 9);
        auto head = in.removeFromTop (20).removeFromRight (150);
        stepsLabel.setBounds (head.removeFromLeft (50));
        stepsSlider.setBounds (head);
        in.removeFromTop (3);
        grid.setBounds (in);
    }

    juce::Rectangle<int> area (32, 492, 1016, 270);
    const int gap = 8, w = (area.getWidth() - gap * (SpaceWheelProcessor::numSlots - 1)) / SpaceWheelProcessor::numSlots;
    for (auto& s : strips)
    {
        s->setBounds (area.removeFromLeft (w));
        area.removeFromLeft (gap);
    }
}
