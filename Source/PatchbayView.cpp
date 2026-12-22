#include "PatchbayView.h"

namespace
{
    const juce::Colour accent { 0xfff0a030 };
    const juce::Colour laneColour[wslane::kNumLanes] = { juce::Colour (0xfff0a030), juce::Colour (0xff35c2c2), juce::Colour (0xffb07cf0), juce::Colour (0xff6fd36f) };
    constexpr int topBar = 40;

    juce::String panText (double v)
    {
        const int p = juce::roundToInt (v);
        return p == 0 ? juce::String ("C") : (p < 0 ? "L" : "R") + juce::String (std::abs (p));
    }

    void drawNode (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, const juce::String& sub, juce::Colour c, bool on = true)
    {
        g.setColour (juce::Colour (0xff15171c));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (c.withAlpha (on ? 0.8f : 0.25f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.4f);
        g.setColour (on ? juce::Colours::white : juce::Colours::grey);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawFittedText (title, r.reduced (4).toNearestInt().removeFromTop ((int) r.getHeight() / 2 + 6), juce::Justification::centredBottom, 2);
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (10.5f));
        g.drawFittedText (sub, r.reduced (4).toNearestInt().withTrimmedTop ((int) r.getHeight() / 2 + 8), juce::Justification::centredTop, 3);
    }

    void cable (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour c, bool live)
    {
        juce::Path p;
        p.startNewSubPath (a);
        const float dx = juce::jmax (30.0f, std::abs (b.x - a.x) * 0.5f);
        p.cubicTo (a.x + dx, a.y, b.x - dx, b.y, b.x, b.y);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.withAlpha (live ? 0.95f : 0.3f));
        g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (a));
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (b));
    }
}

//==============================================================================
WorkshopPatchbayView::LaneBox::LaneBox (WorkshopPatchbayView& o, int l) : owner (o), lane (l)
{
    auto& ln = owner.processor.getLane (lane);

    patchBtn.setTooltip ("This lane's patch cables: where it is fed from (the input and / or earlier lanes, summed), which later "
                         "lanes it sends to, and whether it goes to the mix. Untick a cable to disconnect it. You can also click a cable.");
    patchBtn.onClick = [this] { showPatchMenu(); };

    post.setClickingTogglesState (true);
    post.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a7bd5));
    post.setTooltip ("Send point. Off (pre-fader): later lanes get this lane straight after its effects.  On (post-fader): they get it "
                     "after its LEVEL, PAN, polarity and mute, so a split panned L64 / R64 keeps its panning when both sides go into one lane. "
                     "An empty post-fader lane works as a level / pan stage.");
    post.onClick = [this, &ln] { ln.postFader = post.getToggleState(); owner.processor.laneSettingsChanged(); owner.refresh(); };

    for (int i = 0; i < wslane::kNumInputs; ++i) inputBox.addItem (wslane::inputName (i), i + 1);
    inputBox.setTooltip ("Which side of the source the lane hears: both, left only, right only, or the mono sum");
    inputBox.onChange = [this, &ln] { ln.input = inputBox.getSelectedId() - 1; owner.repaint(); };

    for (int i = 0; i < wslane::kNumOuts; ++i) outBox.addItem (juce::String ("Out: ") + wslane::outName (i), i + 1);
    outBox.setTooltip ("Auto: heard unless a later lane takes it as a cable.  Mix: always heard (an empty lane set to Mix is a dry path).  "
                       "Send only: only feeds other lanes.");
    outBox.onChange = [this, &ln] { ln.out = outBox.getSelectedId() - 1; owner.processor.laneSettingsChanged(); };

    level.setSliderStyle (juce::Slider::LinearHorizontal);
    level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 20);
    level.setRange (-60.0, 12.0, 0.1);
    level.setSkewFactorFromMidPoint (-12.0);
    level.setDoubleClickReturnValue (true, 0.0);
    level.textFromValueFunction = [] (double v) { return v <= -60.0 ? juce::String ("-inf") : juce::String (v, 1) + " dB"; };
    level.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("-0123456789.").getDoubleValue(); };
    level.onValueChange = [this, &ln] { ln.levelDb = (float) level.getValue(); };

    pan.setSliderStyle (juce::Slider::LinearHorizontal);
    pan.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 20);
    pan.setRange (-100.0, 100.0, 1.0);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.textFromValueFunction = panText;
    pan.valueFromTextFunction = [] (const juce::String& t)
    {
        const auto s = t.trim().toUpperCase();
        if (s.isEmpty() || s == "C") return 0.0;
        const double v = std::abs (s.retainCharacters ("0123456789.").getDoubleValue());
        return s.startsWithChar ('L') || s.startsWithChar ('-') ? -v : v;
    };
    pan.setTooltip ("Where the lane sits in the mix (a balance: hard left keeps only the lane's left side)");
    pan.onValueChange = [this, &ln] { ln.pan = (float) (pan.getValue() / 100.0); };

    align.setSliderStyle (juce::Slider::LinearHorizontal);
    align.setTextBoxStyle (juce::Slider::TextBoxRight, false, 112, 20);
    align.setRange (0.0, (double) wsroute::kMaxAlignMs, 0.001);
    align.setSkewFactorFromMidPoint (2.0);
    align.setDoubleClickReturnValue (true, 0.0);
    align.textFromValueFunction = [this] (double v)
    {
        const double fs = owner.processor.getSampleRate() > 0 ? owner.processor.getSampleRate() : 48000.0;
        return juce::String (v, 2) + " ms / " + juce::String (wsroute::alignSamples ((float) v, fs)) + " smp";
    };
    align.valueFromTextFunction = [this] (const juce::String& t)
    {
        const auto lower = t.toLowerCase();
        if (lower.contains ("ms")) return lower.upToFirstOccurrenceOf ("ms", false, false).retainCharacters ("0123456789.").getDoubleValue();
        const double v = lower.retainCharacters ("0123456789.").getDoubleValue();
        const double fs = owner.processor.getSampleRate() > 0 ? owner.processor.getSampleRate() : 48000.0;
        return lower.containsChar ('s') ? v * 1000.0 / fs : v;
    };
    align.setTooltip ("Manual time align of the whole lane: delays it 0 to 20 ms against the other lanes (not compensated). "
                      "Watch the PHASE bar: slide until it is as far right (green) as it goes. If it can only go left (red), press the polarity button.");
    align.onValueChange = [this, &ln] { ln.alignMs = (float) align.getValue(); };
    addAndMakeVisible (align);

    for (auto* lb : { &levelL, &panL, &alignL })
    {
        lb->setColour (juce::Label::textColourId, juce::Colours::grey);
        lb->setFont (juce::FontOptions (10.5f, juce::Font::bold));
        addAndMakeVisible (*lb);
    }
    levelL.setText ("LEVEL", juce::dontSendNotification);
    panL.setText ("PAN", juce::dontSendNotification);
    alignL.setText ("ALIGN", juce::dontSendNotification);

    mute.setTooltip ("Mute the lane (it keeps running, so unmuting is seamless)");
    solo.setTooltip ("Solo: hear only the soloed lanes");
    invert.setTooltip ("Flip the lane's polarity (for lining up parallel paths)");
    edit.setTooltip ("Show this lane's effects in the chain list");
    for (auto* b : { &mute, &solo, &invert }) b->setClickingTogglesState (true);
    mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffb8452f));
    solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc9a400));
    invert.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a7bd5));
    mute.onClick   = [this, &ln] { ln.mute = mute.getToggleState(); owner.repaint(); };
    solo.onClick   = [this, &ln] { ln.solo = solo.getToggleState(); owner.repaint(); };
    invert.onClick = [this, &ln] { ln.invert = invert.getToggleState(); };
    edit.onClick   = [this] { if (owner.onEditChain) owner.onEditChain (WorkshopProcessor::laneChain (lane)); };

    for (juce::Component* c : { (juce::Component*) &patchBtn, (juce::Component*) &post, (juce::Component*) &inputBox, (juce::Component*) &outBox, (juce::Component*) &level,
                                (juce::Component*) &pan, (juce::Component*) &mute, (juce::Component*) &solo, (juce::Component*) &invert, (juce::Component*) &edit })
        addAndMakeVisible (*c);
    sync();
}

void WorkshopPatchbayView::LaneBox::sync()
{
    const auto& ln = owner.processor.getLane (lane);
    patchBtn.setButtonText ("In: " + WorkshopPatchbayView::cablesText (ln.from.load() & ((2u << lane) - 1u)).replace ("the input", "input"));
    post.setToggleState (ln.postFader.load(), juce::dontSendNotification);
    inputBox.setSelectedId (ln.input.load() + 1, juce::dontSendNotification);
    outBox.setSelectedId (ln.out.load() + 1, juce::dontSendNotification);
    if (! level.isMouseButtonDown()) level.setValue (ln.levelDb.load(), juce::dontSendNotification);
    if (! pan.isMouseButtonDown()) pan.setValue (juce::roundToInt (ln.pan.load() * 100.0f), juce::dontSendNotification);
    if (! align.isMouseButtonDown()) align.setValue (ln.alignMs.load(), juce::dontSendNotification);
    mute.setToggleState (ln.mute.load(), juce::dontSendNotification);
    solo.setToggleState (ln.solo.load(), juce::dontSendNotification);
    invert.setToggleState (ln.invert.load(), juce::dontSendNotification);
    repaint();
}

void WorkshopPatchbayView::LaneBox::tick()
{
    auto& ln = owner.processor.getLane (lane);
    const float db = juce::Decibels::gainToDecibels (ln.peak.exchange (0.0f), -60.0f);
    meterDb = db > meterDb ? db : juce::jmax (db, meterDb - 1.5f);
    corrValid = ln.hasRest.load() && owner.plan.audible[lane];
    corr += (ln.correlation.load() - corr) * 0.25f;
    repaint (meterArea);
    repaint (phaseArea);
}

juce::Point<float> WorkshopPatchbayView::LaneBox::inJack() const   { return getBounds().toFloat().getRelativePoint (0.0f, 0.5f); }
juce::Point<float> WorkshopPatchbayView::LaneBox::mixJack() const  { return getBounds().toFloat().getRelativePoint (1.0f, 0.35f); }
juce::Point<float> WorkshopPatchbayView::LaneBox::thruJack() const { return getBounds().toFloat().getRelativePoint (1.0f, 0.75f); }

void WorkshopPatchbayView::LaneBox::paint (juce::Graphics& g)
{
    const auto& p = owner.plan;
    const bool plays = p.plays[lane];
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (hover ? laneColour[lane].withAlpha (0.18f) : juce::Colour (plays ? 0xff1a1d23 : 0xff131418));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (laneColour[lane].withAlpha (plays ? 0.85f : 0.3f));
    g.drawRoundedRectangle (r, 8.0f, hover ? 2.4f : 1.4f);
    g.fillRoundedRectangle (r.withWidth (6.0f), 3.0f);

    auto head = getLocalBounds().reduced (14, 6).removeFromTop (22);
    g.setColour (laneColour[lane]);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (wslane::laneName (lane), head.removeFromLeft (70), juce::Justification::centredLeft);

    const int chain = WorkshopProcessor::laneChain (lane);
    auto summary = owner.processor.chainSummary (chain);
    juce::String state;
    if (! plays) state = "empty: drop an effect here (Ctrl copies), or set Out to Mix for a dry path";
    else if (p.source[lane] == -2) state = "disconnected: no cable in";
    else if (summary.isEmpty()) state = "dry (no effects)";
    else if (! p.heard[lane]) state = "feeds other lanes, not heard";
    else if (! p.audible[lane]) state = "muted";
    g.setColour (plays ? juce::Colours::lightgrey : juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (summary.isNotEmpty() ? summary : state, head, juce::Justification::centredLeft, true);
    if (summary.isNotEmpty() && state.isNotEmpty())
    {
        g.setColour (juce::Colour (0xffe8b84a));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (state.toUpperCase(), getLocalBounds().reduced (14, 6).removeFromTop (22).withTrimmedRight (16), juce::Justification::centredRight);
    }

    // level meter (the lane in the mix), on the right edge
    {
        auto m = meterArea.toFloat();
        g.setColour (juce::Colour (0xff0b0c0f));
        g.fillRoundedRectangle (m, 2.0f);
        const float f = juce::jlimit (0.0f, 1.0f, (meterDb + 60.0f) / 66.0f);
        const auto fill = m.withTrimmedTop (m.getHeight() * (1.0f - f));
        g.setColour (meterDb > -3.0f ? juce::Colour (0xfff85149) : meterDb > -12.0f ? juce::Colour (0xffd29922) : juce::Colour (0xff3fb950));
        g.fillRoundedRectangle (fill, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillRect (m.getX(), m.getY() + m.getHeight() * (6.0f / 66.0f), m.getWidth(), 1.0f);    // 0 dB
    }

    // phase match against the rest of the mix: -1 (cancelling) .. +1 (in phase)
    {
        auto r2 = phaseArea;
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("PHASE", r2.removeFromLeft (44), juce::Justification::centredLeft);
        auto bar = r2.withSizeKeepingCentre (r2.getWidth(), 10).toFloat();
        g.setColour (juce::Colour (0xff0b0c0f));
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.3f));
        g.fillRect (bar.getCentreX(), bar.getY() - 2, 1.0f, bar.getHeight() + 4);
        if (corrValid)
        {
            const float c = juce::jlimit (-1.0f, 1.0f, corr);
            const float x0 = bar.getCentreX(), x1 = x0 + c * bar.getWidth() * 0.5f;
            const auto col = c > 0.5f ? juce::Colour (0xff3fb950) : c > 0.0f ? juce::Colour (0xffd29922) : juce::Colour (0xfff85149);
            g.setColour (col);
            g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (x0, x1), bar.getY(), std::abs (x1 - x0), bar.getHeight()), 3.0f);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (juce::String (c, 2), juce::Rectangle<int> (phaseArea.getRight() + 4, phaseArea.getY(), 32, phaseArea.getHeight()),
                        juce::Justification::centredLeft);
        }
        else
        {
            g.setColour (juce::Colours::grey);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText ("with other lanes heard", bar.toNearestInt(), juce::Justification::centred);
        }
    }
}

void WorkshopPatchbayView::LaneBox::resized()
{
    auto r = getLocalBounds().reduced (14, 6);
    meterArea = juce::Rectangle<int> (getWidth() - 14, 8, 7, getHeight() - 16);
    r.removeFromRight (8);
    r.removeFromTop (26);
    auto row1 = r.removeFromTop (26);
    patchBtn.setBounds (row1.removeFromLeft (132));  row1.removeFromLeft (6);
    inputBox.setBounds (row1.removeFromLeft (100));  row1.removeFromLeft (6);
    outBox.setBounds (row1.removeFromLeft (112));    row1.removeFromLeft (8);
    edit.setBounds (row1.removeFromRight (50)); row1.removeFromRight (4);
    post.setBounds (row1.removeFromRight (46));
    r.removeFromTop (8);
    auto row2 = r.removeFromTop (26);
    invert.setBounds (row2.removeFromRight (30)); row2.removeFromRight (4);
    solo.setBounds (row2.removeFromRight (30));   row2.removeFromRight (4);
    mute.setBounds (row2.removeFromRight (30));   row2.removeFromRight (10);
    const int half = row2.getWidth() / 2;
    auto a = row2.removeFromLeft (half), b = row2;
    levelL.setBounds (a.removeFromLeft (40)); level.setBounds (a.reduced (2, 0));
    panL.setBounds (b.removeFromLeft (30));   pan.setBounds (b.reduced (2, 0));
    r.removeFromTop (8);
    auto row3 = r.removeFromTop (24);
    auto alignPart = row3.removeFromLeft (row3.getWidth() * 3 / 5);
    alignL.setBounds (alignPart.removeFromLeft (40)); align.setBounds (alignPart.reduced (2, 0));
    row3.removeFromLeft (10);
    phaseArea = row3.withTrimmedRight (36);
}

void WorkshopPatchbayView::LaneBox::itemDropped (const SourceDetails& d)
{
    hover = false;
    repaint();
    int c, i;
    if (wsdrag::parse (d.description, c, i) && owner.onSlotDropped)
        owner.onSlotDropped (c, i, WorkshopProcessor::laneChain (lane), wsdrag::copyModifier());
}

void WorkshopPatchbayView::LaneBox::showPatchMenu()
{
    auto& ln = owner.processor.getLane (lane);
    const unsigned from = ln.from.load();
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (wslane::laneName (lane)) + ": cables in (summed)");
    m.addItem (juce::PopupMenu::Item ("From the input").setID (1).setTicked ((from & wslane::kFromInput) != 0));
    for (int k = 0; k < lane; ++k)
        m.addItem (juce::PopupMenu::Item (juce::String ("From ") + wslane::laneName (k)).setID (10 + k).setTicked (wslane::feedsFrom (from, k)));
    if (lane < wslane::kNumLanes - 1)
    {
        m.addSectionHeader ("Sends out");
        for (int j = lane + 1; j < wslane::kNumLanes; ++j)
            m.addItem (juce::PopupMenu::Item (juce::String ("To ") + wslane::laneName (j))
                           .setID (20 + j).setTicked (wslane::feedsFrom (owner.processor.getLane (j).from.load(), lane)));
    }
    m.addItem (juce::PopupMenu::Item ("To the mix").setID (30).setTicked (owner.plan.heard[lane]));
    m.addSeparator();
    m.addItem (juce::PopupMenu::Item ("Disconnect all cables in").setID (40).setEnabled (from != 0));

    juce::Component::SafePointer<LaneBox> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patchBtn), [safe, from] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& o = safe->owner;
        const int me = safe->lane;
        if (r == 1) o.connect (me, -1, (from & wslane::kFromInput) == 0);
        else if (r >= 10 && r < 10 + wslane::kNumLanes) o.connect (me, r - 10, ! wslane::feedsFrom (from, r - 10));
        else if (r >= 20 && r < 20 + wslane::kNumLanes) o.connect (r - 20, me, ! wslane::feedsFrom (o.processor.getLane (r - 20).from.load(), me));
        else if (r == 30) o.setToMix (me, ! o.plan.heard[me]);
        else if (r == 40) { o.processor.getLane (me).from = 0u; o.processor.laneSettingsChanged(); o.refresh(); }
    });
}

juce::String WorkshopPatchbayView::cablesText (unsigned from)
{
    juce::StringArray parts;
    if ((from & wslane::kFromInput) != 0) parts.add ("the input");
    for (int k = 0; k < wslane::kNumLanes; ++k)
        if (wslane::feedsFrom (from, k)) parts.add (juce::String (wslane::laneName (k)).replace ("Lane ", ""));
    if (parts.isEmpty()) return "nothing (disconnected)";
    if ((from & wslane::kFromInput) == 0) return (parts.size() == 1 ? "lane " : "lanes ") + parts.joinIntoString (" + ");
    return parts.joinIntoString (" + ");
}

void WorkshopPatchbayView::connect (int lane, int src, bool on)
{
    if (! juce::isPositiveAndBelow (lane, wslane::kNumLanes) || src >= lane) return;
    auto& ln = processor.getLane (lane);
    const unsigned bit = wslane::fromSource (src);
    ln.from = on ? (ln.from.load() | bit) : (ln.from.load() & ~bit);
    processor.laneSettingsChanged();
    refresh();
}

void WorkshopPatchbayView::setToMix (int lane, bool on)
{
    processor.getLane (lane).out = on ? wslane::outMix : wslane::outSend;
    processor.laneSettingsChanged();
    refresh();
}

int WorkshopPatchbayView::hitCable (juce::Point<float> pt) const
{
    for (int i = (int) cables.size() - 1; i >= 0; --i)
    {
        juce::Point<float> nearest;
        cables[(size_t) i].path.getNearestPoint (pt, nearest);
        if (nearest.getDistanceFrom (pt) < 6.0f) return i;
    }
    return -1;
}

void WorkshopPatchbayView::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitCable (e.position);
    if (h != hoverCable) { hoverCable = h; setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); }
}

void WorkshopPatchbayView::mouseDown (const juce::MouseEvent& e)
{
    const int h = hitCable (e.position);
    if (h < 0) return;
    const auto c = cables[(size_t) h];
    const juce::String from = c.src == -3 ? juce::String (wslane::laneName (c.lane)) : c.src < 0 ? juce::String ("Input") : juce::String (wslane::laneName (c.src));
    const juce::String to = c.src == -3 ? juce::String ("the mix") : juce::String (wslane::laneName (c.lane));
    juce::PopupMenu m;
    m.addSectionHeader (from + " > " + to);
    m.addItem (1, "Disconnect this cable");
    juce::Component::SafePointer<WorkshopPatchbayView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (e.getScreenX(), e.getScreenY(), 1, 1)),
                     [safe, c] (int r)
                     {
                         if (safe == nullptr || r != 1) return;
                         if (c.src == -3) safe->setToMix (c.lane, false);
                         else safe->connect (c.lane, c.src, false);
                     });
}

//==============================================================================
WorkshopPatchbayView::WorkshopPatchbayView (WorkshopProcessor& p) : processor (p)
{
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        boxes[(size_t) i] = std::make_unique<LaneBox> (*this, i);
        addAndMakeVisible (*boxes[(size_t) i]);
    }
    configBtn.setTooltip ("Ready-made routings for the four lanes, and your own saved ones");
    configBtn.onClick = [this] { showConfigMenu(); };
    addAndMakeVisible (configBtn);
    busEdit.onClick = [this] { if (onEditChain) onEditChain (WorkshopProcessor::kBusChain); };
    busEdit.setTooltip ("Show the stereo bus's effects in the chain list");
    addAndMakeVisible (busEdit);
    addAndMakeVisible (busOn);
    busAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "buson", busOn);
    hint.setColour (juce::Label::textColourId, juce::Colours::grey);
    hint.setFont (juce::FontOptions (12.0f));
    hint.setText ("Drag effects from the list onto a lane (hold Ctrl to copy).", juce::dontSendNotification);
    addAndMakeVisible (hint);
    refresh();
    startTimerHz (24);
}

WorkshopPatchbayView::~WorkshopPatchbayView() { stopTimer(); }

void WorkshopPatchbayView::refresh()
{
    plan = processor.currentPlan();
    for (auto& b : boxes) b->sync();
    repaint();
}

void WorkshopPatchbayView::timerCallback()
{
    if (! isShowing()) return;
    for (auto& b : boxes) b->tick();
    if (++ticks % 6 != 0) return;
    const auto p = processor.currentPlan();
    if (std::memcmp (&p, &plan, sizeof (p)) != 0) { plan = p; for (auto& b : boxes) b->repaint(); }
    repaint();          // summaries and bypass states change from the chain list too
}

juce::Rectangle<float> WorkshopPatchbayView::inputNode() const { return juce::Rectangle<float> ((float) diagram.getX(), (float) diagram.getCentreY() - 50.0f, 84.0f, 100.0f); }
juce::Rectangle<float> WorkshopPatchbayView::outNode() const   { return juce::Rectangle<float> ((float) diagram.getRight() - 70.0f, (float) diagram.getCentreY() - 40.0f, 70.0f, 80.0f); }
juce::Rectangle<float> WorkshopPatchbayView::busNode() const   { return outNode().withWidth (100.0f).withHeight (120.0f).withCentre ({ outNode().getX() - 90.0f, (float) diagram.getCentreY() }); }
juce::Rectangle<float> WorkshopPatchbayView::mixNode() const   { return juce::Rectangle<float> (busNode().getX() - 96.0f, (float) diagram.getCentreY() - 60.0f, 64.0f, 120.0f); }

void WorkshopPatchbayView::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (topBar);
    configBtn.setBounds (top.removeFromLeft (150).withSizeKeepingCentre (150, 28));
    top.removeFromLeft (12);
    hint.setBounds (top.removeFromLeft (440));
    busOn.setBounds (top.removeFromRight (80));
    busEdit.setBounds (top.removeFromRight (80).withSizeKeepingCentre (76, 28));
    diagram = r.reduced (0, 4);

    const float boxX = inputNode().getRight() + 74.0f;
    const float boxR = mixNode().getX() - 46.0f;
    const int gap = 16;
    const int rowH = (diagram.getHeight() - gap * (wslane::kNumLanes - 1)) / wslane::kNumLanes;
    for (int i = 0; i < wslane::kNumLanes; ++i)
        boxes[(size_t) i]->setBounds ((int) boxX, diagram.getY() + i * (rowH + gap), (int) (boxR - boxX), rowH);
}

void WorkshopPatchbayView::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff0f1114));
    g.fillRoundedRectangle (diagram.toFloat(), 10.0f);
    g.setColour (accent);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("TheVirtualPatchbay", juce::Rectangle<int> (getWidth() - 420, 0, 250, topBar), juce::Justification::centredRight);

    const bool busIsOn = processor.apvts.getRawParameterValue ("buson")->load() > 0.5f;
    drawNode (g, inputNode(), "INPUT", "after input select and gate", juce::Colours::lightgrey);
    drawNode (g, mixNode(), "MIX", juce::String (plan.latency) + " smp", accent);
    const auto busSummary = processor.chainSummary (WorkshopProcessor::kBusChain);
    drawNode (g, busNode(), "STEREO BUS", busIsOn ? (busSummary.isNotEmpty() ? busSummary : "empty") : "off", accent, busIsOn);
    drawNode (g, outNode(), "OUT", "master", juce::Colours::lightgrey);

    // cables: input -> lanes, lane -> lane (orthogonal, through the gaps between lanes), lanes -> mix
    const auto inJackPt = inputNode().getRelativePoint (1.0f, 0.5f);
    const auto mixIn = mixNode().getRelativePoint (0.0f, 0.5f);
    int thruCount = 0;
    cables.clear();
    auto curve = [] (juce::Point<float> a, juce::Point<float> b)
    {
        juce::Path p;
        p.startNewSubPath (a);
        const float dx = juce::jmax (30.0f, std::abs (b.x - a.x) * 0.5f);
        p.cubicTo (a.x + dx, a.y, b.x - dx, b.y, b.x, b.y);
        return p;
    };
    auto stroke = [&g, this] (const juce::Path& p, juce::Point<float> a, juce::Point<float> z, juce::Colour col, bool live)
    {
        const bool hot = hoverCable == (int) cables.size();
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (p, juce::PathStrokeType (hot ? 7.0f : 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (hot ? juce::Colours::white : col.withAlpha (live ? 0.95f : 0.3f));
        g.strokePath (p, juce::PathStrokeType (hot ? 3.4f : 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (a));
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (z));
    };
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        if (! plan.plays[i]) continue;
        auto& b = *boxes[(size_t) i];
        int nIn = 0;
        for (int k = -1; k < i; ++k)
        {
            if ((plan.from[i] & wslane::fromSource (k)) == 0) continue;
            const auto z = b.inJack().translated (0.0f, 7.0f * (float) nIn++ - 0.0f);
            if (k < 0)
            {
                const auto p = curve (inJackPt, z);
                stroke (p, inJackPt, z, laneColour[i], true);
                cables.push_back ({ p, i, -1 });
                continue;
            }
            auto& s = *boxes[(size_t) k];
            const float off = 6.0f * (float) thruCount++;
            const auto a = s.thruJack();
            const float rightX = (float) s.getRight() + 16.0f + off, leftX = (float) b.getX() - 18.0f - off;
            const float gapY = (float) b.getY() - 8.0f + off * 0.3f;
            juce::Path p;
            p.startNewSubPath (a);
            p.lineTo (rightX, a.y); p.lineTo (rightX, gapY); p.lineTo (leftX, gapY); p.lineTo (leftX, z.y); p.lineTo (z);
            p = p.createPathWithRoundedCorners (10.0f);
            stroke (p, a, z, laneColour[k], true);
            cables.push_back ({ p, i, k });
        }
        if (plan.heard[i])
        {
            const auto p = curve (b.mixJack(), mixIn);
            stroke (p, b.mixJack(), mixIn, laneColour[i], plan.audible[i]);
            cables.push_back ({ p, i, -3 });
        }
    }
    cable (g, mixNode().getRelativePoint (1.0f, 0.5f), busNode().getRelativePoint (0.0f, 0.5f), accent, true);
    cable (g, busNode().getRelativePoint (1.0f, 0.5f), outNode().getRelativePoint (0.0f, 0.5f), accent, true);
}

void WorkshopPatchbayView::showConfigMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Routings");
    for (int i = 0; i < wspatch::kNumConfigs; ++i)
    {
        const auto& c = wspatch::config (i);
        m.addItem (juce::PopupMenu::Item (c.name).setID (i + 1));
    }
    const auto saved = WorkshopProcessor::getPatchFolder().findChildFiles (juce::File::findFiles, false, "*.wpatch");
    if (! saved.isEmpty())
    {
        m.addSectionHeader ("Saved");
        for (int i = 0; i < saved.size() && i < 200; ++i) m.addItem (100 + i, saved[i].getFileNameWithoutExtension());
    }
    m.addSeparator();
    m.addItem (1000, "Save this routing...");
    m.addItem (1001, "Open the routings folder");

    juce::Component::SafePointer<WorkshopPatchbayView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&configBtn),
                     [safe, saved] (int r)
                     {
                         if (safe == nullptr || r <= 0) return;
                         auto& pr = safe->processor;
                         if (r <= wspatch::kNumConfigs)
                         {
                             pr.applyConfig (r - 1);
                             safe->hint.setText (wspatch::config (r - 1).description, juce::dontSendNotification);
                         }
                         else if (r >= 100 && r < 100 + saved.size()) pr.loadPatchFile (saved[r - 100]);
                         else if (r == 1001) WorkshopProcessor::getPatchFolder().startAsProcess();
                         else if (r == 1000)
                         {
                             safe->chooser = std::make_unique<juce::FileChooser> ("Save routing", WorkshopProcessor::getPatchFolder().getChildFile ("My Routing.wpatch"), "*.wpatch");
                             safe->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                 [safe] (const juce::FileChooser& fc)
                                 {
                                     const auto f = fc.getResult();
                                     if (safe != nullptr && f != juce::File()) safe->processor.savePatchFile (f.withFileExtension ("wpatch"));
                                 });
                         }
                         safe->refresh();
                     });
}
