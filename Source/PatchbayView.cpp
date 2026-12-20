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
PatchbayView::LaneBox::LaneBox (PatchbayView& o, int l) : owner (o), lane (l)
{
    auto& ln = owner.processor.getLane (lane);

    sourceBox.addItem ("From input", 1);
    for (int j = 0; j < lane; ++j) sourceBox.addItem (juce::String ("From ") + wslane::laneName (j), j + 2);
    sourceBox.setTooltip ("Where this lane is fed from: the Workshop input, or the output of an earlier lane (series and splits)");
    sourceBox.onChange = [this, &ln] { ln.source = sourceBox.getSelectedId() - 2; owner.processor.laneSettingsChanged(); };

    for (int i = 0; i < wslane::kNumInputs; ++i) inputBox.addItem (wslane::inputName (i), i + 1);
    inputBox.setTooltip ("Which side of the source the lane hears: both, left only, right only, or the mono sum");
    inputBox.onChange = [this, &ln] { ln.input = inputBox.getSelectedId() - 1; owner.repaint(); };

    for (int i = 0; i < wslane::kNumOuts; ++i) outBox.addItem (juce::String ("Out: ") + wslane::outName (i), i + 1);
    outBox.setTooltip ("Auto: heard unless a later lane takes it as its source.  Mix: always heard (an empty lane set to Mix is a dry path).  "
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

    for (auto* lb : { &levelL, &panL })
    {
        lb->setColour (juce::Label::textColourId, juce::Colours::grey);
        lb->setFont (juce::FontOptions (10.5f, juce::Font::bold));
        addAndMakeVisible (*lb);
    }
    levelL.setText ("LEVEL", juce::dontSendNotification);
    panL.setText ("PAN", juce::dontSendNotification);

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

    for (juce::Component* c : { (juce::Component*) &sourceBox, (juce::Component*) &inputBox, (juce::Component*) &outBox, (juce::Component*) &level,
                                (juce::Component*) &pan, (juce::Component*) &mute, (juce::Component*) &solo, (juce::Component*) &invert, (juce::Component*) &edit })
        addAndMakeVisible (*c);
    sync();
}

void PatchbayView::LaneBox::sync()
{
    const auto& ln = owner.processor.getLane (lane);
    sourceBox.setSelectedId (juce::jlimit (-1, lane - 1, ln.source.load()) + 2, juce::dontSendNotification);
    sourceBox.setEnabled (lane > 0);
    inputBox.setSelectedId (ln.input.load() + 1, juce::dontSendNotification);
    outBox.setSelectedId (ln.out.load() + 1, juce::dontSendNotification);
    if (! level.isMouseButtonDown()) level.setValue (ln.levelDb.load(), juce::dontSendNotification);
    if (! pan.isMouseButtonDown()) pan.setValue (juce::roundToInt (ln.pan.load() * 100.0f), juce::dontSendNotification);
    mute.setToggleState (ln.mute.load(), juce::dontSendNotification);
    solo.setToggleState (ln.solo.load(), juce::dontSendNotification);
    invert.setToggleState (ln.invert.load(), juce::dontSendNotification);
    repaint();
}

juce::Point<float> PatchbayView::LaneBox::inJack() const   { return getBounds().toFloat().getRelativePoint (0.0f, 0.5f); }
juce::Point<float> PatchbayView::LaneBox::mixJack() const  { return getBounds().toFloat().getRelativePoint (1.0f, 0.35f); }
juce::Point<float> PatchbayView::LaneBox::thruJack() const { return getBounds().toFloat().getRelativePoint (1.0f, 0.75f); }

void PatchbayView::LaneBox::paint (juce::Graphics& g)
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
        g.drawText (state.toUpperCase(), getLocalBounds().reduced (14, 6).removeFromTop (22), juce::Justification::centredRight);
    }
}

void PatchbayView::LaneBox::resized()
{
    auto r = getLocalBounds().reduced (14, 6);
    r.removeFromTop (26);
    auto row1 = r.removeFromTop (26);
    sourceBox.setBounds (row1.removeFromLeft (122)); row1.removeFromLeft (6);
    inputBox.setBounds (row1.removeFromLeft (100));  row1.removeFromLeft (6);
    outBox.setBounds (row1.removeFromLeft (112));    row1.removeFromLeft (8);
    edit.setBounds (row1.removeFromRight (50));
    r.removeFromTop (8);
    auto row2 = r.removeFromTop (26);
    invert.setBounds (row2.removeFromRight (30)); row2.removeFromRight (4);
    solo.setBounds (row2.removeFromRight (30));   row2.removeFromRight (4);
    mute.setBounds (row2.removeFromRight (30));   row2.removeFromRight (10);
    const int half = row2.getWidth() / 2;
    auto a = row2.removeFromLeft (half), b = row2;
    levelL.setBounds (a.removeFromLeft (40)); level.setBounds (a.reduced (2, 0));
    panL.setBounds (b.removeFromLeft (30));   pan.setBounds (b.reduced (2, 0));
}

void PatchbayView::LaneBox::itemDropped (const SourceDetails& d)
{
    hover = false;
    repaint();
    int c, i;
    if (wsdrag::parse (d.description, c, i) && owner.onSlotDropped)
        owner.onSlotDropped (c, i, WorkshopProcessor::laneChain (lane), wsdrag::copyModifier());
}

//==============================================================================
PatchbayView::PatchbayView (WorkshopProcessor& p) : processor (p)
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
    startTimerHz (8);
}

PatchbayView::~PatchbayView() { stopTimer(); }

void PatchbayView::refresh()
{
    plan = processor.currentPlan();
    for (auto& b : boxes) b->sync();
    repaint();
}

void PatchbayView::timerCallback()
{
    const auto p = processor.currentPlan();
    if (std::memcmp (&p, &plan, sizeof (p)) != 0) { plan = p; for (auto& b : boxes) b->repaint(); }
    repaint();          // summaries and bypass states change from the chain list too
}

juce::Rectangle<float> PatchbayView::inputNode() const { return juce::Rectangle<float> ((float) diagram.getX(), (float) diagram.getCentreY() - 50.0f, 84.0f, 100.0f); }
juce::Rectangle<float> PatchbayView::outNode() const   { return juce::Rectangle<float> ((float) diagram.getRight() - 70.0f, (float) diagram.getCentreY() - 40.0f, 70.0f, 80.0f); }
juce::Rectangle<float> PatchbayView::busNode() const   { return outNode().withWidth (100.0f).withHeight (120.0f).withCentre ({ outNode().getX() - 90.0f, (float) diagram.getCentreY() }); }
juce::Rectangle<float> PatchbayView::mixNode() const   { return juce::Rectangle<float> (busNode().getX() - 96.0f, (float) diagram.getCentreY() - 60.0f, 64.0f, 120.0f); }

void PatchbayView::resized()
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

void PatchbayView::paint (juce::Graphics& g)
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
    for (int i = 0; i < wslane::kNumLanes; ++i)
    {
        if (! plan.plays[i]) continue;
        auto& b = *boxes[(size_t) i];
        const auto col = laneColour[plan.source[i] < 0 ? i : plan.source[i]];
        if (plan.source[i] < 0)
            cable (g, inJackPt, b.inJack(), col, true);
        else
        {
            auto& s = *boxes[(size_t) plan.source[i]];
            const float off = 6.0f * (float) thruCount++;
            const auto a = s.thruJack(), z = b.inJack();
            const float rightX = (float) s.getRight() + 16.0f + off, leftX = (float) b.getX() - 18.0f - off;
            const float gapY = (float) b.getY() - 8.0f + off * 0.3f;
            juce::Path p;
            p.startNewSubPath (a);
            p.lineTo (rightX, a.y); p.lineTo (rightX, gapY); p.lineTo (leftX, gapY); p.lineTo (leftX, z.y); p.lineTo (z);
            p = p.createPathWithRoundedCorners (10.0f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.strokePath (p, juce::PathStrokeType (5.0f));
            g.setColour (col.withAlpha (0.95f));
            g.strokePath (p, juce::PathStrokeType (2.6f));
            g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (a));
            g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (z));
        }
        if (plan.heard[i]) cable (g, b.mixJack(), mixIn, laneColour[i], plan.audible[i]);
    }
    cable (g, mixNode().getRelativePoint (1.0f, 0.5f), busNode().getRelativePoint (0.0f, 0.5f), accent, true);
    cable (g, busNode().getRelativePoint (1.0f, 0.5f), outNode().getRelativePoint (0.0f, 0.5f), accent, true);
}

void PatchbayView::showConfigMenu()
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

    juce::Component::SafePointer<PatchbayView> safe (this);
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
