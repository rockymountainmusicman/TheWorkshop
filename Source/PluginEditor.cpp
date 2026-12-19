#include "PluginEditor.h"
#include "WindowTweaks.h"

namespace
{
    const juce::Colour accent { 0xfff0a030 };
    const juce::Colour panelFill { 0x10ffffff };
}

//==============================================================================
SlotRow::SlotRow (int n, const juce::String& nm, bool sel, bool bypassed)
    : number (n), name (nm), selected (sel)
{
    power.setClickingTogglesState (true);
    power.setToggleState (! bypassed, juce::dontSendNotification);
    power.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2f7a3f));
    power.onClick = [this] { if (onBypass) onBypass (! power.getToggleState()); };
    up.onClick     = [this] { if (onUp) onUp(); };
    down.onClick   = [this] { if (onDown) onDown(); };
    remove.onClick = [this] { if (onRemove) onRemove(); };
    for (auto* b : { &power, &up, &down, &remove }) addAndMakeVisible (*b);
}

void SlotRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (selected ? accent.withAlpha (0.22f) : juce::Colour (0x14ffffff));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (selected ? accent : juce::Colour (0x22ffffff));
    g.drawRoundedRectangle (r, 6.0f, selected ? 1.6f : 1.0f);

    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String (number), 8, 0, 20, getHeight(), juce::Justification::centredLeft);
    g.setColour (power.getToggleState() ? juce::Colours::white : juce::Colours::grey);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (name, 28, 0, getWidth() - 28 - 4 * 34 - 8, getHeight(), juce::Justification::centredLeft);
}

void SlotRow::resized()
{
    auto r = getLocalBounds().reduced (4, 8);
    remove.setBounds (r.removeFromRight (30)); r.removeFromRight (4);
    down.setBounds (r.removeFromRight (30));   r.removeFromRight (4);
    up.setBounds (r.removeFromRight (30));     r.removeFromRight (4);
    power.setBounds (r.removeFromRight (34));
}

//==============================================================================
WorkshopEditor::WorkshopEditor (WorkshopProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    viewport.setViewedComponent (&rowsHolder, false);
    viewport.setScrollBarsShown (true, false);
    content.addAndMakeVisible (viewport);

    for (auto* b : { &addBtn, &saveBtn, &loadBtn, &rigsBtn, &folderBtn }) content.addAndMakeVisible (*b);
    if (juce::JUCEApplicationBase::isStandaloneApp()) content.addAndMakeVisible (fullBtn);
    fullBtn.setTooltip ("Fill the whole screen (the same as the maximise button in the title bar)");
    fullBtn.onClick = [this] { toggleMaximised (*this); };
    rigsBtn.setTooltip ("Load a saved rig from the Documents / The Workshop folder");
    folderBtn.setTooltip ("Open the Documents / The Workshop folder");
    folderBtn.onClick = [] { WorkshopProcessor::getRigFolder().startAsProcess(); };
    rigsBtn.onClick = [this] { showRigsMenu(); };

    // input strip: which input feeds the chain, and the input gate
    inputLabel.setText ("INPUT", juce::dontSendNotification);
    inputLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    inputLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (inputLabel);
    inputBox.addItemList ({ "Input 1", "Input 2", "Inputs 1+2" }, 1);
    inputBox.setTooltip ("Input 1: left only (on both sides).  Input 2: right only (on both sides).  Inputs 1+2: both as they are.");
    content.addAndMakeVisible (inputBox);
    inputAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "inputsel", inputBox);

    content.addAndMakeVisible (gateOn);
    gateOn.setTooltip ("Input noise gate: silences the chain when you stop playing (hum and hiss between notes)");
    gateAtt = std::make_unique<BA> (processor.apvts, "gate", gateOn);
    content.addAndMakeVisible (gateLed);
    setupStripSlider (gateThr,  gateThrL,  "THRESHOLD", " dB");
    setupStripSlider (gateHold, gateHoldL, "HOLD",      " ms");
    setupStripSlider (gateRel,  gateRelL,  "RELEASE",   " ms");
    thrAtt  = std::make_unique<SA> (processor.apvts, "gatethr",  gateThr);
    holdAtt = std::make_unique<SA> (processor.apvts, "gatehold", gateHold);
    relAtt  = std::make_unique<SA> (processor.apvts, "gaterel",  gateRel);
    content.addAndMakeVisible (bypassAll);
    bypassAtt = std::make_unique<BA> (processor.apvts, "bypass", bypassAll);

    master.setSliderStyle (juce::Slider::LinearHorizontal);
    master.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
    master.setTextValueSuffix (" dB");
    master.setDoubleClickReturnValue (true, 0.0);
    content.addAndMakeVisible (master);
    masterAtt = std::make_unique<SA> (processor.apvts, "master", master);
    masterLabel.setText ("MASTER", juce::dontSendNotification);
    masterLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (masterLabel);
    content.addAndMakeVisible (meterL);
    content.addAndMakeVisible (meterR);

    addBtn.onClick = [this] { showAddMenu(); };
    saveBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Save rig", WorkshopProcessor::getRigFolder().getChildFile ("My Rig.wrig"), "*.wrig");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f != juce::File()) processor.saveRigFile (f.withFileExtension ("wrig"));
                              });
    };
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load rig", WorkshopProcessor::getRigFolder(), "*.wrig");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f != juce::File()) processor.loadRigFile (f);
                              });
    };

    // the processor tells us before it replaces the whole chain (loading a session or a rig)
    processor.beforeChainChange = [this] { closeEmbedded(); };
    processor.addChangeListener (this);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 3 / 5, baseH * 3 / 5, 7680, 4320);     // any shape; the layout scales to fit and is centred
    setSize (1200, 780);                       // smaller than the base size so it fits laptop screens

    syncFromProcessor();
    startTimerHz (30);
}

WorkshopEditor::~WorkshopEditor()
{
    stopTimer();
    processor.beforeChainChange = nullptr;
    processor.removeChangeListener (this);
    closeEmbedded();                      // the effect window must go before anything else
}

//==============================================================================
void WorkshopEditor::changeListenerCallback (juce::ChangeBroadcaster*) { syncFromProcessor(); }

void WorkshopEditor::setupStripSlider (juce::Slider& sl, juce::Label& l, const juce::String& title, const juce::String& suffix)
{
    sl.setSliderStyle (juce::Slider::LinearHorizontal);
    sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 20);
    sl.setTextValueSuffix (suffix);
    content.addAndMakeVisible (sl);
    l.setText (title, juce::dontSendNotification);
    l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    content.addAndMakeVisible (l);
}

void WorkshopEditor::showRigsMenu()
{
    juce::PopupMenu m;
    const auto rigs = processor.listRigs();
    if (rigs.isEmpty()) m.addItem (1000, "(no rigs saved yet - use Save rig)", false);
    for (int i = 0; i < rigs.size() && i < 500; ++i) m.addItem (i + 1, rigs[i].getFileNameWithoutExtension());

    juce::Component::SafePointer<WorkshopEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rigsBtn),
                     [safe, rigs] (int result)
                     {
                         if (safe == nullptr || result <= 0 || result > rigs.size()) return;
                         safe->processor.loadRigFile (rigs[result - 1]);
                     });
}

juce::AffineTransform WorkshopEditor::contentTransform() const
{
    const float s = juce::jmax (0.01f, juce::jmin ((float) getWidth() / (float) baseW, (float) getHeight() / (float) baseH));
    return juce::AffineTransform::scale (s).translated (((float) getWidth()  - s * (float) baseW) * 0.5f,
                                                        ((float) getHeight() - s * (float) baseH) * 0.5f);
}

void WorkshopEditor::timerCallback()
{
    if (! maximiseReady && juce::JUCEApplicationBase::isStandaloneApp())
        maximiseReady = enableMaximiseButton (*this);
    gateLed.set (processor.gateIsOpen.load() && gateOn.getToggleState());

    meterL.tick (processor.peakL.exchange (0.0f));
    meterR.tick (processor.peakR.exchange (0.0f));
}

void WorkshopEditor::syncFromProcessor()
{
    const int n = processor.getNumSlots();
    if (processor.selectedSlot >= n) processor.selectedSlot = n - 1;
    if (processor.selectedSlot < 0 && n > 0) processor.selectedSlot = 0;

    rebuildRows();
    showEmbedded();
    repaint();
}

void WorkshopEditor::rebuildRows()
{
    rows.clear();
    rowsHolder.removeAllChildren();

    const int n = processor.getNumSlots();
    for (int i = 0; i < n; ++i)
    {
        auto* slot = processor.getSlot (i);
        if (slot == nullptr) continue;
        auto row = std::make_unique<SlotRow> (i + 1, effectInfo (slot->type).name, i == processor.selectedSlot, slot->bypass.load());

        row->onSelect = [this, i] { selectSlot (i); };
        row->onBypass = [this, i] (bool b) { processor.setSlotBypass (i, b); };
        row->onUp = [this, i]
        {
            if (i <= 0) return;
            closeEmbedded();
            auto& sel = processor.selectedSlot;
            sel = (sel == i) ? i - 1 : (sel == i - 1 ? i : sel);
            processor.moveSlot (i, i - 1);
        };
        row->onDown = [this, i]
        {
            if (i >= processor.getNumSlots() - 1) return;
            closeEmbedded();
            auto& sel = processor.selectedSlot;
            sel = (sel == i) ? i + 1 : (sel == i + 1 ? i : sel);
            processor.moveSlot (i, i + 1);
        };
        row->onRemove = [this, i]
        {
            closeEmbedded();
            processor.removeSlot (i);
            const int left = processor.getNumSlots();
            auto& sel = processor.selectedSlot;
            if (sel == i) sel = left > 0 ? juce::jmin (i, left - 1) : -1;
            else if (sel > i) --sel;
        };
        rowsHolder.addAndMakeVisible (*row);
        rows.push_back (std::move (row));
    }
    layout();
}

void WorkshopEditor::selectSlot (int index)
{
    processor.selectedSlot = index;
    for (size_t i = 0; i < rows.size(); ++i) rows[i]->setSelected ((int) i == index);
    showEmbedded();
    repaint();
}

void WorkshopEditor::closeEmbedded()
{
    if (embedded != nullptr) content.removeChildComponent (embedded.get());
    embedded.reset();
    embeddedFor = nullptr;
}

void WorkshopEditor::showEmbedded()
{
    auto* target = processor.getSlotProcessor (processor.selectedSlot);
    if (target == embeddedFor && (embedded != nullptr || target == nullptr)) { layoutEmbedded(); return; }

    closeEmbedded();
    if (target == nullptr) return;

    embedded.reset (target->createEditorIfNeeded());
    embeddedFor = target;
    if (embedded == nullptr) return;

    embedded->setResizable (false, false);       // the effect window is sized by this program, not by its own corner
    embeddedBaseW = juce::jmax (100, embedded->getWidth());
    embeddedBaseH = juce::jmax (100, embedded->getHeight());
    content.addAndMakeVisible (*embedded);
    layoutEmbedded();
}

void WorkshopEditor::layoutEmbedded()
{
    if (embedded == nullptr) return;
    const float s = juce::jmin (2.0f, (float) effectArea.getWidth() / (float) embeddedBaseW,
                                      (float) effectArea.getHeight() / (float) embeddedBaseH);
    const int w = juce::jmax (50, juce::roundToInt ((float) embeddedBaseW * s));
    const int h = juce::jmax (50, juce::roundToInt ((float) embeddedBaseH * s));
    embedded->setBounds (effectArea.withSizeKeepingCentre (w, h));
}

void WorkshopEditor::showAddMenu()
{
    juce::PopupMenu m;
    for (int i = 0; i < kNumEffects; ++i)
        m.addItem (i + 1, juce::String (effectInfo ((EffectType) i).name) + "   -   " + effectInfo ((EffectType) i).blurb);

    juce::Component::SafePointer<WorkshopEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn),
                     [safe] (int result)
                     {
                         if (safe == nullptr || result <= 0) return;
                         const int idx = safe->processor.addEffect ((EffectType) (result - 1));
                         if (idx >= 0) safe->processor.selectedSlot = idx;     // the change message refreshes the window
                     });
}

//==============================================================================
void WorkshopEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1c20), 0.0f, 0.0f,
                                             juce::Colour (0xff0b0b0d), 0.0f, (float) getHeight(), false));
    g.fillAll();
    g.addTransform (contentTransform());

    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("THE WORKSHOP", juce::Rectangle<int> (20, 14, 360, 44), juce::Justification::centredLeft);

    auto panel = [&] (juce::Rectangle<int> r)
    {
        g.setColour (panelFill);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (accent.withAlpha (0.22f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
    };
    panel (leftPanel);
    panel (rightPanel);
    panel (stripArea);

    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("CHAIN  (signal flows top to bottom)", leftPanel.getX() + 12, leftPanel.getY() + 6, 280, 16, juce::Justification::centredLeft);

    if (auto* slot = processor.getSlot (processor.selectedSlot))
    {
        auto cap = captionArea;
        g.setColour (accent);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (effectInfo (slot->type).name, cap.removeFromLeft (260), juce::Justification::centredLeft);
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (effectInfo (slot->type).blurb, cap, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (16.0f));
        g.drawText ("Click  + Add effect  to start building a chain.", effectArea, juce::Justification::centred);
    }
}

void WorkshopEditor::resized()
{
    content.setTransform (contentTransform());
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void WorkshopEditor::layout()
{
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (16);
    auto header = area.removeFromTop (46);
    bypassAll.setBounds (header.removeFromRight (110).withSizeKeepingCentre (110, 28)); header.removeFromRight (8);
    if (juce::JUCEApplicationBase::isStandaloneApp())
    { fullBtn.setBounds (header.removeFromRight (90).withSizeKeepingCentre (90, 28)); header.removeFromRight (14); }
    folderBtn.setBounds (header.removeFromRight (70).withSizeKeepingCentre (70, 28));    header.removeFromRight (6);
    rigsBtn.setBounds (header.removeFromRight (70).withSizeKeepingCentre (70, 28));      header.removeFromRight (6);
    loadBtn.setBounds (header.removeFromRight (84).withSizeKeepingCentre (84, 28));      header.removeFromRight (6);
    saveBtn.setBounds (header.removeFromRight (84).withSizeKeepingCentre (84, 28));
    area.removeFromTop (6);

    stripArea = area.removeFromTop (46);
    {
        auto r = stripArea.reduced (12, 8);
        inputLabel.setBounds (r.removeFromLeft (54));
        inputBox.setBounds (r.removeFromLeft (130));
        r.removeFromLeft (28);
        gateOn.setBounds (r.removeFromLeft (64));
        gateLed.setBounds (r.removeFromLeft (24).withSizeKeepingCentre (22, 22));
        r.removeFromLeft (20);
        gateThrL.setBounds (r.removeFromLeft (78));  gateThr.setBounds (r.removeFromLeft (250));  r.removeFromLeft (14);
        gateHoldL.setBounds (r.removeFromLeft (44)); gateHold.setBounds (r.removeFromLeft (200)); r.removeFromLeft (14);
        gateRelL.setBounds (r.removeFromLeft (66));  gateRel.setBounds (r.removeFromLeft (220));
    }
    area.removeFromTop (8);

    auto bottom = area.removeFromBottom (44);
    area.removeFromBottom (8);
    masterLabel.setBounds (bottom.removeFromLeft (70));
    master.setBounds (bottom.removeFromLeft (360));
    bottom.removeFromLeft (16);
    meterL.setBounds (bottom.removeFromTop (18).reduced (0, 2));
    meterR.setBounds (bottom.removeFromTop (18).reduced (0, 2));

    leftPanel = area.removeFromLeft (320);
    area.removeFromLeft (12);
    rightPanel = area;

    auto lp = leftPanel.reduced (8);
    lp.removeFromTop (20);
    addBtn.setBounds (lp.removeFromBottom (34));
    lp.removeFromBottom (8);
    viewport.setBounds (lp);

    const int rowH = 46;
    const int w = viewport.getMaximumVisibleWidth();
    rowsHolder.setSize (w, juce::jmax (viewport.getHeight(), (int) rows.size() * (rowH + 4)));
    for (size_t i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, (int) i * (rowH + 4), w, rowH);

    auto rp = rightPanel.reduced (10);
    captionArea = rp.removeFromTop (24);
    effectArea = rp;
    layoutEmbedded();
}
