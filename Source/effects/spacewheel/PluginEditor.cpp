#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xff4fc8e8 };
    const juce::Colour rightColour { 0xffff7ab8 };
    const juce::Colour panelFill { 0x10ffffff };
    const juce::StringArray modeNames { "Rotate", "Ping-pong", "Random", "Sequence", "Manual" };
    const juce::StringArray lengthNames { "1/4", "1/2", "1", "1 1/2", "2", "3", "4" };
}

juce::Colour spacewheel::slotColour (int slot)
{
    static const juce::Colour c[] { juce::Colour (0xff4fc8e8), juce::Colour (0xffa58bff), juce::Colour (0xffffb648),
                                    juce::Colour (0xff6ee39a), juce::Colour (0xffff7ab8) };
    return c[juce::jlimit (0, 4, slot)];
}

//==============================================================================
RingView::RingView (SpaceWheelProcessor& p) : proc (p)
{
    setInterceptsMouseClicks (false, false);
    setOpaque (false);
    startTimerHz (20);
}

juce::Point<float> RingView::nodePos (int slot) const
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float r = 0.33f * (float) juce::jmin (getWidth(), getHeight());
    const float a = -juce::MathConstants<float>::halfPi + (float) slot * juce::MathConstants<float>::twoPi / (float) SpaceWheelProcessor::numSlots;
    return { c.x + r * std::cos (a), c.y + r * std::sin (a) };
}

void RingView::timerCallback()
{
    bool changed = false;
    if (++tick % 10 == 0 || names.isEmpty())
    {
        juce::StringArray n;
        std::array<bool, SpaceWheelProcessor::numSlots> act {};
        for (int s = 0; s < SpaceWheelProcessor::numSlots; ++s)
        {
            n.add (proc.getSlotName (s));
            act[(size_t) s] = proc.hasIr (s) && proc.apvts.getRawParameterValue (SpaceWheelProcessor::slotId (s, "on"))->load() > 0.5f;
        }
        const auto m = modeNames[juce::jlimit (0, 4, (int) proc.apvts.getRawParameterValue ("mode")->load())];
        if (n != names || act != active || m != modeText) { names = n; active = act; modeText = m; changed = true; }
    }
    const auto v = proc.getView();
    auto differs = [] (float a, float b) { return std::abs (a - b) > 0.004f; };
    if (v.fromL != view.fromL || v.toL != view.toL || v.fromR != view.fromR || v.toR != view.toR || v.step != view.step
        || differs (v.xL, view.xL) || differs (v.xR, view.xR)) changed = true;
    for (int s = 0; s < SpaceWheelProcessor::numSlots && ! changed; ++s)
        changed = differs (v.gL[(size_t) s], view.gL[(size_t) s]) || differs (v.gR[(size_t) s], view.gR[(size_t) s]);
    if (changed) { view = v; repaint(); }
}

void RingView::paint (juce::Graphics& g)
{
    constexpr int n = SpaceWheelProcessor::numSlots;
    const auto c = getLocalBounds().toFloat().getCentre();
    const float R = 0.33f * (float) juce::jmin (getWidth(), getHeight());

    // static parts, drawn once per size
    if (background.isNull() || background.getWidth() != getWidth() || background.getHeight() != getHeight())
    {
        background = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
        juce::Graphics bg (background);
        bg.setGradientFill (juce::ColourGradient (juce::Colour (0xff17202a), c.x, c.y, juce::Colour (0x000b0e12), c.x + R * 1.45f, c.y, true));
        bg.fillEllipse (c.x - R * 1.45f, c.y - R * 1.45f, R * 2.9f, R * 2.9f);
        bg.setColour (juce::Colour (0xff2a3542));
        bg.drawEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f, 1.5f);
        juce::Path star;
        for (int i = 0; i < n; ++i)
            for (int j = i + 1; j < n; ++j) { star.startNewSubPath (nodePos (i)); star.lineTo (nodePos (j)); }
        bg.setColour (juce::Colour (0x14ffffff));
        bg.strokePath (star, juce::PathStrokeType (1.0f));
    }
    g.drawImageAt (background, 0, 0);

    // the spaces
    for (int i = 0; i < n; ++i)
    {
        const auto p = nodePos (i);
        const float gain = juce::jmax (view.gL[(size_t) i], view.gR[(size_t) i]);
        const float r = 17.0f + 11.0f * gain;
        const auto col = spacewheel::slotColour (i);
        if (active[(size_t) i])
        {
            if (gain > 0.01f)
            {
                g.setColour (col.withAlpha (0.18f * gain));
                g.fillEllipse (p.x - r - 8.0f, p.y - r - 8.0f, (r + 8.0f) * 2.0f, (r + 8.0f) * 2.0f);
            }
            g.setColour (col.withAlpha (0.25f + 0.6f * gain));
            g.fillEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f);
            g.setColour (col);
            g.drawEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f, 1.5f);
        }
        else
        {
            g.setColour (juce::Colour (0xff3a424c));
            g.drawEllipse (p.x - 17.0f, p.y - 17.0f, 34.0f, 34.0f, 1.2f);
        }
        g.setColour (active[(size_t) i] ? juce::Colours::white : juce::Colours::grey);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (p.x - 15.0f, p.y - 10.0f, 30.0f, 20.0f), juce::Justification::centred);

        const auto label = names[i].isNotEmpty() ? names[i] : juce::String ("empty");
        g.setFont (juce::FontOptions (11.5f));
        g.setColour (active[(size_t) i] ? col.brighter (0.3f) : juce::Colours::grey);
        const float ly = p.y > c.y + 1.0f || i == 0 ? p.y + 31.0f : p.y + 31.0f;
        g.drawFittedText (label, juce::Rectangle<int> ((int) p.x - 62, (int) ly, 124, 16), juce::Justification::centred, 1, 0.8f);
    }

    // where the motion is
    auto dot = [&] (int from, int to, float x, juce::Colour col)
    {
        if (from < 0 || to < 0) return;
        const auto a = nodePos (from), b = nodePos (to);
        const auto p = a + (b - a) * x;
        g.setColour (col.withAlpha (0.35f));
        g.drawLine ({ a, p }, 2.0f);
        g.setColour (col);
        g.fillEllipse (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
    };
    const bool split = view.fromR != view.fromL || view.toR != view.toL || std::abs (view.xR - view.xL) > 0.001f;
    if (split) dot (view.fromR, view.toR, view.xR, rightColour);
    dot (view.fromL, view.toL, view.xL, juce::Colours::white);

    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    juce::String centre = modeText;
    if (view.step >= 0) centre += "\nstep " + juce::String (view.step + 1);
    if (split) centre += "\nL white, R pink";
    g.drawFittedText (centre, juce::Rectangle<int> ((int) c.x - 60, (int) c.y - 26, 120, 52), juce::Justification::centred, 3);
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
        const bool used = i < steps;
        const float alpha = used ? (seqMode ? 1.0f : 0.55f) : 0.18f;
        const auto col = spacewheel::slotColour (slot);

        auto num = cell (i, 0).withY (0.0f).withHeight (14.0f);
        g.setColour ((i == playing ? juce::Colours::white : juce::Colours::grey).withAlpha (alpha));
        g.setFont (juce::FontOptions (10.5f, i == playing ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String (i + 1), num, juce::Justification::centred);

        auto c0 = cell (i, 0);
        g.setColour (col.withAlpha ((i == playing ? 0.75f : 0.35f) * alpha));
        g.fillRoundedRectangle (c0, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (alpha));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (juce::String (slot + 1), c0, juce::Justification::centred);

        auto c1 = cell (i, 1);
        g.setColour (juce::Colour (0xff20262e).withAlpha (alpha));
        g.fillRoundedRectangle (c1, 3.0f);
        g.setColour (juce::Colours::lightgrey.withAlpha (alpha));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (lengthNames[juce::jlimit (0, 6, len)], c1, juce::Justification::centred);

        auto c2 = cell (i, 2);
        g.setColour (juce::Colour (0xff181d24).withAlpha (alpha));
        g.fillRoundedRectangle (c2, 3.0f);
        g.setColour (accent.withAlpha (0.7f * alpha));
        g.fillRoundedRectangle (c2.withTop (c2.getBottom() - c2.getHeight() * glide), 3.0f);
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
    const auto col = spacewheel::slotColour (slot);
    on.setButtonText ("Slot " + juce::String (slot + 1));
    on.setColour (juce::ToggleButton::tickColourId, col);
    on.setTooltip ("Switch this space in or out of the wheel");
    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, SpaceWheelProcessor::slotId (slot, "on"), on);
    addAndMakeVisible (on);

    name.setFont (juce::FontOptions (12.5f));
    name.setColour (juce::Label::textColourId, col.brighter (0.4f));
    name.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (name);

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
    start.s.setTooltip ("Trims the start of this IR");
    length.s.setTooltip ("How long this IR is (after the start trim), with a short fade at the end. Full = all of it");
    size.s.setTooltip ("Stretches or squeezes this IR in time: a bigger or smaller space");
    refresh();
}

SlotStrip::~SlotStrip() = default;

void SlotStrip::setupKnob (Knob& k, const char* what, const juce::String& title)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
    k.s.setColour (juce::Slider::rotarySliderFillColourId, spacewheel::slotColour (slot));
    addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    addAndMakeVisible (k.l);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, SpaceWheelProcessor::slotId (slot, what), k.s);
}

void SlotStrip::refresh()
{
    const auto n = proc.getSlotName (slot);
    name.setText (n.isNotEmpty() ? n : juce::String ("empty: Load or drop a file"), juce::dontSendNotification);
    const auto info = proc.getSlotInfo (slot);
    name.setTooltip (info);
    const bool hasFolder = proc.getFolderSize() > 0;
    prevBtn.setEnabled (hasFolder);
    nextBtn.setEnabled (hasFolder);
    clearBtn.setEnabled (proc.hasIr (slot));
    repaint();
}

void SlotStrip::paint (juce::Graphics& g)
{
    const auto col = spacewheel::slotColour (slot);
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (dragOver ? col.withAlpha (0.18f) : panelFill);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (col.withAlpha (dragOver ? 0.9f : proc.hasIr (slot) ? 0.45f : 0.2f));
    g.drawRoundedRectangle (b, 8.0f, dragOver ? 2.0f : 1.0f);
}

void SlotStrip::resized()
{
    auto in = getLocalBounds().reduced (8, 6);
    auto top = in.removeFromTop (24);
    on.setBounds (top.removeFromLeft (76));
    name.setBounds (top);
    in.removeFromTop (3);
    auto row = in.removeFromTop (24);
    const int w = row.getWidth();
    loadBtn.setBounds (row.removeFromLeft (w * 26 / 100)); row.removeFromLeft (3);
    pairBtn.setBounds (row.removeFromLeft (w * 20 / 100)); row.removeFromLeft (3);
    prevBtn.setBounds (row.removeFromLeft (w * 12 / 100)); row.removeFromLeft (2);
    nextBtn.setBounds (row.removeFromLeft (w * 12 / 100)); row.removeFromLeft (3);
    clearBtn.setBounds (row);
    in.removeFromTop (6);

    auto knobRow = [] (juce::Rectangle<int> r, std::initializer_list<Knob*> ks, int cells)
    {
        const int cw = r.getWidth() / cells;
        r = r.withSizeKeepingCentre (cw * (int) ks.size(), r.getHeight());
        for (auto* k : ks)
        {
            auto c = r.removeFromLeft (cw);
            k->l.setBounds (c.removeFromTop (13));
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
    auto& s = processor.apvts;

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
    status.setFont (juce::FontOptions (12.5f));
    status.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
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
    stepsLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    stepsLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (stepsLabel);

    juce::StringArray factory;
    for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "SpaceWheel", factory, [this] (int i) { processor.applyPreset (i); });
    content.addAndMakeVisible (*presets);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);

    processor.addChangeListener (this);
    s.addParameterListener ("mode", this);
    s.addParameterListener ("sync", this);
    updateEnablement();
    changeListenerCallback (nullptr);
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
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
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
    sel.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    sel.l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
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
        status.setText ("Load a folder, or load or drop an IR on each slot", juce::dontSendNotification);
}

//==============================================================================
void SpaceWheelEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141a21), 0.0f, 0.0f, juce::Colour (0xff090b0e), 0.0f, (float) baseH, false));
    g.fillAll();

    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("SPACEWHEEL", juce::Rectangle<int> (20, 16, 260, 40), juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("five spaces, one wheel", juce::Rectangle<int> (232, 28, 200, 20), juce::Justification::centredLeft);

    auto panel = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (panelFill);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (accent.withAlpha (0.22f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (accent.withAlpha (0.8f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, r.getX() + 14, r.getY() + 4, 300, 14, juce::Justification::centredLeft);
    };
    panel (ringPanel, "THE WHEEL");
    panel (motionPanel, "MOTION");
    panel (seqPanel, "SEQUENCE (used in Sequence mode)");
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
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (16);
    auto header = area.removeFromTop (44);
    presets->setBounds (header.removeFromRight (470).withSizeKeepingCentre (470, 28));
    area.removeFromTop (6);

    auto bar = area.removeFromTop (28);
    folderBtn.setBounds (bar.removeFromLeft (130)); bar.removeFromLeft (12);
    storeToggle.setBounds (bar.removeFromLeft (180)); bar.removeFromLeft (8);
    status.setBounds (bar);
    area.removeFromTop (8);

    auto top = area.removeFromTop (350);
    ringPanel = top.removeFromLeft (350);
    ring.setBounds (ringPanel.reduced (6).withTrimmedTop (12));
    top.removeFromLeft (10);

    motionPanel = top.removeFromTop (190);
    {
        auto in = motionPanel.reduced (14, 8);
        in.removeFromTop (14);
        auto row = in.removeFromTop (46);
        auto sel = [&] (Selector& s, int w)
        {
            auto c = row.removeFromLeft (w);
            s.l.setBounds (c.removeFromTop (16));
            s.box.setBounds (c.withHeight (26));
            row.removeFromLeft (12);
        };
        sel (mode, 140); sel (curve, 140); sel (tails, 120);
        syncToggle.setBounds (row.removeFromLeft (120).withTrimmedTop (16).withHeight (26));
        sel (division, 110);
        in.removeFromTop (4);
        const int w = in.getWidth() / 6;
        for (auto* k : { &rate, &glide, &spread, &morph, &mix, &output })
        {
            auto c = in.removeFromLeft (w);
            k->l.setBounds (c.removeFromTop (16));
            k->s.setBounds (c);
        }
    }
    top.removeFromTop (10);
    seqPanel = top;
    {
        auto in = seqPanel.reduced (14, 8);
        auto head = in.removeFromTop (16);
        auto stepsArea = head.removeFromRight (150);
        stepsLabel.setBounds (stepsArea.removeFromLeft (50).withHeight (16));
        stepsSlider.setBounds (stepsArea.withY (seqPanel.getY() + 4).withHeight (22));
        in.removeFromTop (8);
        grid.setBounds (in);
    }
    area.removeFromTop (10);

    slotPanel = area;
    const int gap = 8;
    const int w = (area.getWidth() - gap * (SpaceWheelProcessor::numSlots - 1)) / SpaceWheelProcessor::numSlots;
    for (auto& s : strips)
    {
        s->setBounds (area.removeFromLeft (w));
        area.removeFromLeft (gap);
    }
}
