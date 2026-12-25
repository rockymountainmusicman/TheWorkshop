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

    double panValue (const juce::String& t)
    {
        const auto s = t.trim().toUpperCase();
        if (s.isEmpty() || s == "C") return 0.0;
        const double v = std::abs (s.retainCharacters ("0123456789.").getDoubleValue());
        return s.startsWithChar ('L') || s.startsWithChar ('-') ? -v : v;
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

    post.setClickingTogglesState (true);
    post.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a7bd5));
    post.setTooltip ("Send point. Off (pre-fader): later lanes get this lane straight after its effects.  On (post-fader): they get it "
                     "after its LEVEL, PAN, polarity and mute, so a split panned L64 / R64 keeps its panning when both sides go into one lane. "
                     "An empty post-fader lane works as a level / pan stage.");
    post.onClick = [this, &ln] { ln.postFader = post.getToggleState(); owner.processor.laneSettingsChanged(); owner.refresh(); };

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
    pan.valueFromTextFunction = panValue;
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

    for (juce::Component* c : { (juce::Component*) &post, (juce::Component*) &level,
                                (juce::Component*) &pan, (juce::Component*) &mute, (juce::Component*) &solo, (juce::Component*) &invert, (juce::Component*) &edit })
        addAndMakeVisible (*c);
    for (auto* sl : { &level, &pan, &align }) sl->updateText();
    sync();
}

void WorkshopPatchbayView::LaneBox::sync()
{
    const auto& ln = owner.processor.getLane (lane);
    post.setToggleState (ln.postFader.load(), juce::dontSendNotification);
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
juce::Point<float> WorkshopPatchbayView::LaneBox::outJack() const  { return getBounds().toFloat().getRelativePoint (1.0f, 0.5f); }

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
    if (! plays) state = "empty: drop an effect here (Ctrl copies)";
    else if (p.source[lane] == -2) state = "disconnected: no cable in";
    else if (summary.isEmpty()) state = "dry (no effects)";
    else if (! p.heard[lane]) state = "feeds other lanes only";
    else if (! p.audible[lane]) state = "muted";
    g.setColour (plays ? juce::Colours::lightgrey : juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (summary.isNotEmpty() ? summary : state, head, juce::Justification::centredLeft, true);
    if (summary.isNotEmpty() && state.isNotEmpty())
    {
        g.setColour (juce::Colour (0xffe8b84a));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (state.toUpperCase(), getLocalBounds().reduced (14, 6).removeFromTop (22).withTrimmedRight (28), juce::Justification::centredRight);
    }

    // its cables in
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Hears " + WorkshopPatchbayView::cablesText (owner.processor.getLane (lane).from.load() & ((2u << lane) - 1u)),
                getLocalBounds().reduced (14, 6).withTrimmedTop (26).removeFromTop (26).withWidth (juce::jmax (60, phaseArea.getX() - 20)), juce::Justification::centredLeft, true);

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
            g.drawText ("-", bar.toNearestInt(), juce::Justification::centred);
        }
    }
}

void WorkshopPatchbayView::LaneBox::resized()
{
    auto r = getLocalBounds().reduced (14, 6);
    meterArea = juce::Rectangle<int> (getWidth() - 26, 8, 7, getHeight() - 16);
    r.removeFromRight (20);
    r.removeFromTop (26);
    auto row1 = r.removeFromTop (26);
    edit.setBounds (row1.removeFromRight (50)); row1.removeFromRight (4);
    post.setBounds (row1.removeFromRight (46)); row1.removeFromRight (36);     // the phase number goes in the gap
    phaseArea = row1.removeFromRight (130);
    r.removeFromTop (8);
    auto row2 = r.removeFromTop (26);
    invert.setBounds (row2.removeFromRight (30)); row2.removeFromRight (4);
    solo.setBounds (row2.removeFromRight (30));   row2.removeFromRight (4);
    mute.setBounds (row2.removeFromRight (30));   row2.removeFromRight (10);
    levelL.setBounds (row2.removeFromLeft (42)); level.setBounds (row2);
    r.removeFromTop (8);
    auto row3 = r.removeFromTop (24);
    auto panPart = row3.removeFromLeft (row3.getWidth() * 2 / 5);
    panL.setBounds (panPart.removeFromLeft (42)); pan.setBounds (panPart);
    row3.removeFromLeft (10);
    alignL.setBounds (row3.removeFromLeft (42)); align.setBounds (row3);
}

void WorkshopPatchbayView::LaneBox::itemDropped (const SourceDetails& d)
{
    hover = false;
    repaint();
    int c, i;
    if (wsdrag::parse (d.description, c, i) && owner.onSlotDropped)
        owner.onSlotDropped (c, i, WorkshopProcessor::laneChain (lane), wsdrag::copyModifier());
}

juce::String WorkshopPatchbayView::cablesText (unsigned from)
{
    juce::StringArray parts;
    if ((from & wslane::kFromInput) != 0) parts.add ("the input");
    for (int k = 0; k < wslane::kNumLanes; ++k)
        if (wslane::feedsFrom (from, k)) parts.add (juce::String (wslane::laneName (k)).replace ("Lane ", ""));
    if (parts.isEmpty()) return "nothing yet";
    if ((from & wslane::kFromInput) == 0) return (parts.size() == 1 ? "lane " : "lanes ") + parts.joinIntoString (" + ");
    return parts.joinIntoString (" + ");
}

//==============================================================================
// cables

bool WorkshopPatchbayView::canConnect (int src, int to) const { return to == kMix ? src >= 0 : to >= 0 && to < kMix && src < to; }

bool WorkshopPatchbayView::isConnected (int src, int to) const
{
    if (! canConnect (src, to)) return false;
    if (to < kMix) return (processor.getLane (to).from.load() & wslane::fromSource (src)) != 0;
    const auto& ln = processor.getLane (src);
    if (plan.plays[src]) return plan.heard[src];
    if (ln.out.load() != wslane::outAuto) return ln.out.load() == wslane::outMix;
    // nothing plays in it yet: show where it will go once something does
    for (int j = src + 1; j < wslane::kNumLanes; ++j) if (wslane::feedsFrom (processor.getLane (j).from.load(), src)) return false;
    return (ln.from.load() & ((2u << src) - 1u)) != 0;
}

void WorkshopPatchbayView::connect (int src, int to, bool on)
{
    if (! canConnect (src, to) || isConnected (src, to) == on) return;
    if (to == kMix) processor.getLane (src).out = on ? wslane::outMix : wslane::outSend;
    else
    {
        // A new cable leaves the others alone, so a lane that went to the mix by itself keeps doing so. (Not an empty one: that
        // would put a second dry copy in the mix.)
        if (on && src >= 0 && plan.plays[src] && isConnected (src, kMix)) processor.getLane (src).out = wslane::outMix;
        auto& from = processor.getLane (to).from;
        from = on ? (from.load() | wslane::fromSource (src)) : (from.load() & ~wslane::fromSource (src));
    }
    processor.laneSettingsChanged();
    refresh();
}

std::atomic<int>& WorkshopPatchbayView::cableMode (int src, int to) const
{
    return to == kMix ? processor.getLane (src).mixMode : processor.getLane (to).cableMode[src + 1];
}

namespace
{
    const char* modeName (int m)
    {
        return m == wslane::monoSum ? "Mono (left and right together)" : m == wslane::leftIn ? "Left side only, on both sides"
             : m == wslane::rightIn ? "Right side only, on both sides" : "Stereo";
    }
    const char* modeTag (int m) { return m == wslane::monoSum ? "MONO" : m == wslane::leftIn ? "LEFT" : m == wslane::rightIn ? "RIGHT" : "ST"; }
}

void WorkshopPatchbayView::showCableMenu (int src, int to, juce::Point<int> screen)
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (src < 0 ? "Input" : wslane::laneName (src)) + " > " + (to == kMix ? "Mix" : wslane::laneName (to)));
    for (int mode : { (int) wslane::both, (int) wslane::monoSum, (int) wslane::leftIn, (int) wslane::rightIn })
        m.addItem (1 + mode, modeName (mode), true, cableMode (src, to).load() == mode);
    m.addSeparator();
    m.addItem (100, "Take this cable out");
    juce::Component::SafePointer<WorkshopPatchbayView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea ({ screen.x, screen.y, 1, 1 }), [safe, src, to] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 100) { safe->connect (src, to, false); return; }
        safe->cableMode (src, to) = r - 1;
        safe->processor.laneSettingsChanged();
        safe->refresh();
    });
}

juce::Point<float> WorkshopPatchbayView::jackPoint (int src) const
{
    return src < 0 ? inputNode().getRelativePoint (1.0f, 0.5f) : boxes[(size_t) src]->outJack();
}

int WorkshopPatchbayView::targetAt (juce::Point<float> pt) const
{
    if (mixNode().expanded (24.0f, 40.0f).contains (pt)) return kMix;
    for (int i = 0; i < wslane::kNumLanes; ++i)
        if (boxes[(size_t) i]->getBounds().toFloat().expanded (20.0f, 4.0f).contains (pt)) return i;
    return -1;
}

void WorkshopPatchbayView::dragCable (int src, juce::Point<float> pt)
{
    dragSrc = src;
    dragAt = pt;
    const int t = targetAt (pt);
    dragTo = canConnect (src, t) ? t : -1;
    repaint();
}

void WorkshopPatchbayView::dropCable (int src, juce::Point<float> pt)
{
    if (dragSrc == -2) return;
    dragSrc = -2; dragTo = -1;
    const int t = targetAt (pt);
    if (canConnect (src, t)) connect (src, t, true);
    else if (t >= 0 && t != src) hint.setText (t == kMix ? "The input reaches the mix through a lane." : "Cables run down the lanes: A can feed B, C and D, but not the other way round.", juce::dontSendNotification);
    repaint();
}

void WorkshopPatchbayView::Jack::paint (juce::Graphics& g)
{
    const auto c = src < 0 ? juce::Colours::lightgrey : laneColour[src];
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (16.0f, 16.0f);
    g.setColour (juce::Colour (0xff0b0c0f));
    g.fillEllipse (r);
    g.setColour (isMouseOverOrDragging() ? juce::Colours::white : c);
    g.drawEllipse (r.reduced (1.2f), isMouseOverOrDragging() ? 3.0f : 2.2f);
    g.fillEllipse (r.reduced (5.5f));
}

void WorkshopPatchbayView::Jack::mouseDrag (const juce::MouseEvent& e) { owner.dragCable (src, e.getEventRelativeTo (&owner).position); }
void WorkshopPatchbayView::Jack::mouseUp (const juce::MouseEvent& e)   { owner.dropCable (src, e.getEventRelativeTo (&owner).position); }

int WorkshopPatchbayView::hitCable (juce::Point<float> pt) const
{
    for (int i = (int) cables.size() - 1; i >= 0; --i)
        if (cables[(size_t) i].tag.expanded (2.0f).contains (pt)) return i;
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
    setMouseCursor (h >= 0 || mixNode().contains (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (h != hoverCable) { hoverCable = h; repaint(); }
}

void WorkshopPatchbayView::mouseDown (const juce::MouseEvent& e)
{
    if (mixNode().contains (e.position)) { setMixerShown (true); return; }
    const int h = hitCable (e.position);
    if (h < 0) return;
    const auto c = cables[(size_t) h];
    if (e.mods.isPopupMenu() || c.tag.expanded (2.0f).contains (e.position)) { showCableMenu (c.src, c.to, e.getScreenPosition()); return; }
    hoverCable = -1;
    connect (c.src, c.to, false);
}

//==============================================================================
// the mixer

WorkshopPatchbayView::Mixer::Mixer (WorkshopPatchbayView& o) : owner (o)
{
    setOpaque (false);
    back.onClick = [this] { owner.setMixerShown (false); };
    addAndMakeVisible (back);
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        auto& s = strips[(size_t) i];
        auto& ln = owner.processor.getLane (i);
        s.on.onClick = [this, i, &s] { owner.connect (i, kMix, s.on.getToggleState()); };
        for (int m : { (int) wslane::both, (int) wslane::monoSum, (int) wslane::leftIn, (int) wslane::rightIn })
            s.mode.addItem (m == wslane::both ? "Stereo" : m == wslane::monoSum ? "Mono" : m == wslane::leftIn ? "Left only" : "Right only", m + 1);
        s.mode.onChange = [this, &ln, &s] { ln.mixMode = s.mode.getSelectedId() - 1; owner.repaint(); };

        s.level.setSliderStyle (juce::Slider::LinearVertical);
        s.level.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 22);
        s.level.setRange (-60.0, 12.0, 0.1);
        s.level.setSkewFactorFromMidPoint (-12.0);
        s.level.setDoubleClickReturnValue (true, 0.0);
        s.level.textFromValueFunction = [] (double v) { return v <= -60.0 ? juce::String ("-inf") : juce::String (v, 1) + " dB"; };
        s.level.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("-0123456789.").getDoubleValue(); };
        s.level.setTooltip ("How loud this lane is in the mix. What it sends to other lanes stays as it is.");
        s.level.onValueChange = [&ln, &s] { ln.mixLevelDb = (float) s.level.getValue(); };

        s.pan.setSliderStyle (juce::Slider::LinearHorizontal);
        s.pan.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
        s.pan.setRange (-100.0, 100.0, 1.0);
        s.pan.setDoubleClickReturnValue (true, 0.0);
        s.pan.textFromValueFunction = panText;
        s.pan.valueFromTextFunction = panValue;
        s.pan.setTooltip ("Where this lane sits in the mix (double-click for the centre)");
        s.pan.onValueChange = [&ln, &s] { ln.mixPan = (float) (s.pan.getValue() / 100.0); };

        s.level.updateText(); s.pan.updateText();
        for (auto* b : { &s.mute, &s.solo }) b->setClickingTogglesState (true);
        s.mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffb8452f));
        s.solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc9a400));
        s.mute.setTooltip ("Mute this lane in the mix; lanes it feeds still hear it");
        s.solo.setTooltip ("Hear only the soloed lanes");
        s.mute.onClick = [this, &ln, &s] { ln.mixMute = s.mute.getToggleState(); owner.repaint(); };
        s.solo.onClick = [this, &ln, &s] { ln.solo = s.solo.getToggleState(); owner.refresh(); };
        for (juce::Component* c : { (juce::Component*) &s.on, (juce::Component*) &s.mode, (juce::Component*) &s.level, (juce::Component*) &s.pan,
                                    (juce::Component*) &s.mute, (juce::Component*) &s.solo })
            addAndMakeVisible (*c);
    }
}

void WorkshopPatchbayView::Mixer::sync()
{
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        auto& s = strips[(size_t) i];
        auto& ln = owner.processor.getLane (i);
        const bool in = owner.isConnected (i, kMix);
        s.on.setToggleState (in, juce::dontSendNotification);
        s.mode.setSelectedId (ln.mixMode.load() + 1, juce::dontSendNotification);
        if (! s.level.isMouseButtonDown()) s.level.setValue (ln.mixLevelDb.load(), juce::dontSendNotification);
        if (! s.pan.isMouseButtonDown()) s.pan.setValue (juce::roundToInt (ln.mixPan.load() * 100.0f), juce::dontSendNotification);
        s.mute.setToggleState (ln.mixMute.load(), juce::dontSendNotification);
        s.solo.setToggleState (ln.solo.load(), juce::dontSendNotification);
        for (juce::Component* c : { (juce::Component*) &s.mode, (juce::Component*) &s.level, (juce::Component*) &s.pan, (juce::Component*) &s.mute, (juce::Component*) &s.solo })
            c->setAlpha (in ? 1.0f : 0.35f);
    }
    repaint();
}

void WorkshopPatchbayView::Mixer::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    auto top = r.removeFromTop (34);
    back.setBounds (top.removeFromRight (170).withSizeKeepingCentre (170, 28));
    r.removeFromTop (10);
    const int gap = 14, w = (r.getWidth() - gap * (wslane::kNumLanes - 1)) / wslane::kNumLanes;
    for (auto& s : strips)
    {
        s.area = r.removeFromLeft (w);
        r.removeFromLeft (gap);
        auto a = s.area.reduced (14, 12);
        a.removeFromTop (48);                                   // the lane's name and what is in it
        s.on.setBounds (a.removeFromTop (26));
        a.removeFromTop (6);
        s.mode.setBounds (a.removeFromTop (26));
        a.removeFromTop (12);
        s.pan.setBounds (a.removeFromTop (24));
        auto bottom = a.removeFromBottom (30);
        const int half = (bottom.getWidth() - 6) / 2;
        s.mute.setBounds (bottom.removeFromLeft (half));
        s.solo.setBounds (bottom.removeFromRight (half));
        a.removeFromTop (10); a.removeFromBottom (10);
        s.meter = a.removeFromRight (12).withTrimmedBottom (26);
        s.level.setBounds (a.withTrimmedLeft (12));
    }
}

void WorkshopPatchbayView::Mixer::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff0f1114));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
    g.setColour (accent);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("Mix: how each lane comes in", getLocalBounds().reduced (18, 12).removeFromTop (34), juce::Justification::centredLeft);
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        const auto& s = strips[(size_t) i];
        const bool in = owner.isConnected (i, kMix);
        g.setColour (juce::Colour (in ? 0xff1a1d23 : 0xff131418));
        g.fillRoundedRectangle (s.area.toFloat(), 8.0f);
        g.setColour (laneColour[i].withAlpha (in ? 0.85f : 0.3f));
        g.drawRoundedRectangle (s.area.toFloat().reduced (0.7f), 8.0f, 1.4f);
        auto head = s.area.reduced (14, 10);
        g.setColour (laneColour[i]);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText (wslane::laneName (i), head.removeFromTop (22), juce::Justification::centredLeft);
        const auto what = owner.processor.chainSummary (WorkshopProcessor::laneChain (i));
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (what.isEmpty() ? juce::String ("no effects") : what, head.removeFromTop (20), juce::Justification::centredLeft, true);

        const auto m = s.meter.toFloat();
        const float db = in ? owner.boxes[(size_t) i]->meterDb : -60.0f;
        g.setColour (juce::Colour (0xff0b0c0f));
        g.fillRoundedRectangle (m, 2.0f);
        g.setColour (db > -3.0f ? juce::Colour (0xfff85149) : db > -12.0f ? juce::Colour (0xffd29922) : juce::Colour (0xff3fb950));
        g.fillRoundedRectangle (m.withTrimmedTop (m.getHeight() * (1.0f - juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f))), 2.0f);
    }
}

void WorkshopPatchbayView::setMixerShown (bool show)
{
    mixer->sync();
    mixer->setVisible (show);
    if (show) mixer->toFront (false);
}

//==============================================================================
WorkshopPatchbayView::WorkshopPatchbayView (WorkshopProcessor& p) : processor (p)
{
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        boxes[(size_t) i] = std::make_unique<LaneBox> (*this, i);
        addAndMakeVisible (*boxes[(size_t) i]);
    }
    for (int k = 0; k <= wslane::kNumLanes; ++k)
    {
        jacks[(size_t) k] = std::make_unique<Jack> (*this, k - 1);
        addAndMakeVisible (*jacks[(size_t) k]);
    }
    mixer = std::make_unique<Mixer> (*this);
    addChildComponent (*mixer);
    configBtn.setTooltip ("Ready-made routings for the four lanes, and your own saved ones");
    configBtn.onClick = [this] { showConfigMenu(); };
    addAndMakeVisible (configBtn);
    busEdit.onClick = [this] { if (onEditChain) onEditChain (WorkshopProcessor::kBusChain); };
    busEdit.setTooltip ("Show the stereo bus's effects in the chain list");
    addAndMakeVisible (busEdit);
    addAndMakeVisible (busOn);
    busAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "buson", busOn);
    hint.setColour (juce::Label::textColourId, juce::Colours::grey);
    hint.setFont (juce::FontOptions (13.0f));
    hint.setMinimumHorizontalScale (1.0f);          // two lines rather than squeezed
    hint.setText ("Drag from a round jack to a lane or the Mix to add a cable. Click a cable to take it out, its tag for stereo or mono.", juce::dontSendNotification);
    addAndMakeVisible (hint);
    refresh();
    startTimerHz (24);
}

WorkshopPatchbayView::~WorkshopPatchbayView() { stopTimer(); }

void WorkshopPatchbayView::refresh()
{
    plan = processor.currentPlan();
    for (auto& b : boxes) b->sync();
    mixer->sync();
    repaint();
}

void WorkshopPatchbayView::timerCallback()
{
    if (! isShowing()) return;
    for (auto& b : boxes) b->tick();
    if (mixer->isVisible()) mixer->repaint();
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
    hint.setBounds (top.removeFromLeft (450));
    busOn.setBounds (top.removeFromRight (80));
    busEdit.setBounds (top.removeFromRight (80).withSizeKeepingCentre (76, 28));
    diagram = r.reduced (0, 4);

    const float boxX = inputNode().getRight() + 92.0f;
    const float boxR = mixNode().getX() - 84.0f;
    const int gap = 16;
    const int rowH = (diagram.getHeight() - gap * (wslane::kNumLanes - 1)) / wslane::kNumLanes;
    for (int i = 0; i < wslane::kNumLanes; ++i)
        boxes[(size_t) i]->setBounds ((int) boxX, diagram.getY() + i * (rowH + gap), (int) (boxR - boxX), rowH);
    for (int k = 0; k <= wslane::kNumLanes; ++k)
        jacks[(size_t) k]->setBounds (juce::Rectangle<int> (26, 26).withCentre (jackPoint (k - 1).toInt()));
    mixer->setBounds (diagram);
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
    drawNode (g, mixNode(), "MIX", "click for the mixer", accent);
    const auto busSummary = processor.chainSummary (WorkshopProcessor::kBusChain);
    drawNode (g, busNode(), "STEREO BUS", busIsOn ? (busSummary.isNotEmpty() ? busSummary : "empty") : "off", accent, busIsOn);
    drawNode (g, outNode(), "OUT", "master", juce::Colours::lightgrey);

    // cables: input -> lanes, lane -> lane (orthogonal, through the gaps between lanes), lanes -> mix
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
    auto add = [&g, this] (const juce::Path& p, juce::Point<float> z, juce::Colour col, bool live, int src, int to, float tagAt)
    {
        const bool hot = hoverCable == (int) cables.size();
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (p, juce::PathStrokeType (hot ? 7.0f : 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (hot ? juce::Colours::white : col.withAlpha (live ? 0.95f : 0.4f));
        g.strokePath (p, juce::PathStrokeType (hot ? 3.4f : 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (z));
        cables.push_back ({ p, src, to, juce::Rectangle<float> (36.0f, 15.0f).withCentre (p.getPointAlongPath (p.getLength() * tagAt)) });
    };
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        auto& b = *boxes[(size_t) i];
        int nIn = 0;
        for (int k = -1; k < i; ++k)
        {
            if (! isConnected (k, i)) continue;
            const auto z = b.inJack().translated (0.0f, 9.0f * (float) nIn++);
            const auto a = jackPoint (k);
            const bool live = plan.plays[i] && (k < 0 || plan.plays[k]);
            if (k < 0) { add (curve (a, z), z, laneColour[i], live, k, i, 0.7f); continue; }
            auto& s = *boxes[(size_t) k];
            const float off = 7.0f * (float) thruCount++;
            const float rightX = (float) s.getRight() + 18.0f + off, leftX = (float) b.getX() - 18.0f - off;
            const float gapY = (float) b.getY() - 9.0f + (float) (nIn - 1) * 5.0f;
            juce::Path p;
            p.startNewSubPath (a);
            p.lineTo (rightX, a.y); p.lineTo (rightX, gapY); p.lineTo (leftX, gapY); p.lineTo (leftX, z.y); p.lineTo (z);
            add (p.createPathWithRoundedCorners (10.0f), z, laneColour[k], live, k, i, 0.42f + 0.1f * (float) k);
        }
        if (isConnected (i, kMix))
        {
            const auto z = mixIn.translated (0.0f, 14.0f * ((float) i - 1.5f));
            add (curve (jackPoint (i), z), z, laneColour[i], plan.audible[i], i, kMix, 0.6f);
        }
    }
    for (auto& c : cables)                       // the tags last, so no cable runs over them
    {
        g.setColour (juce::Colour (0xff15171c));
        g.fillRoundedRectangle (c.tag, 4.0f);
        g.setColour (c.src < 0 ? laneColour[c.to] : laneColour[c.src]);
        g.drawRoundedRectangle (c.tag, 4.0f, 1.0f);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (modeTag (cableMode (c.src, c.to).load()), c.tag, juce::Justification::centred);
    }
    cable (g, mixNode().getRelativePoint (1.0f, 0.5f), busNode().getRelativePoint (0.0f, 0.5f), accent, true);
    cable (g, busNode().getRelativePoint (1.0f, 0.5f), outNode().getRelativePoint (0.0f, 0.5f), accent, true);
}

void WorkshopPatchbayView::paintOverChildren (juce::Graphics& g)
{
    if (dragSrc == -2) return;
    if (dragTo >= 0)
    {
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawRoundedRectangle (dragTo == kMix ? mixNode() : boxes[(size_t) dragTo]->getBounds().toFloat(), 8.0f, 3.0f);
    }
    cable (g, jackPoint (dragSrc), dragAt, dragSrc < 0 ? juce::Colours::lightgrey : laneColour[dragSrc], true);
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
