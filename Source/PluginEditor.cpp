#include "PluginEditor.h"
#include "WindowTweaks.h"

namespace
{
    const juce::Colour accent { 0xfff0a030 };
    const juce::Colour panelFill { 0x10ffffff };
}

//==============================================================================
SlotRow::SlotRow (int n, const juce::String& nm, bool sel, bool bypassed, bool isPlugin)
    : number (n), name (nm), selected (sel), plugin (isPlugin)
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
    g.drawText (name, 28, 0, getWidth() - 28 - 4 * 34 - 8 - (plugin ? 34 : 0), getHeight(), juce::Justification::centredLeft);
    if (plugin)
    {
        g.setColour (juce::Colour (0xff5aa9e6));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("VST3", getWidth() - 4 * 34 - 8 - 34, 0, 34, getHeight(), juce::Justification::centredRight);
    }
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
PluginWindow::PluginWindow (juce::AudioProcessor& proc, const juce::String& title, std::function<void()> onClose)
    : juce::DocumentWindow (title, juce::Colour (0xff1c1f26), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      closeCallback (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    juce::AudioProcessorEditor* ed = proc.hasEditor() ? proc.createEditorIfNeeded() : nullptr;
    if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (proc);
    setContentOwned (ed, true);
    setResizable (ed->isResizable(), false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
    toFront (true);
}

Vst3Card::Vst3Card (const juce::String& n, const juce::String& m, const juce::String& i, std::function<void()> openWindow)
    : name (n), maker (m), info (i)
{
    openBtn.onClick = std::move (openWindow);
    addAndMakeVisible (openBtn);
}

void Vst3Card::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (30, 20);
    g.setColour (juce::Colour (0xff5aa9e6));
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText (name, r.removeFromTop (40), juce::Justification::centredLeft);
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (15.0f));
    g.drawText (maker, r.removeFromTop (24), juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (13.0f));
    g.drawFittedText (info, r.removeFromTop (60).withTrimmedTop (8), juce::Justification::topLeft, 3);
}

void Vst3Card::resized()
{
    openBtn.setBounds (30, 140, 200, 36);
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
    folderBtn.setTooltip ("Open the rigs folder, or the IR / NAM library folders");
    folderBtn.onClick = [this] { showFolderMenu(); };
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

    for (auto* t : { &mainTab, &busTab })
    {
        t->setClickingTogglesState (false);
        t->setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.55f));
        content.addAndMakeVisible (*t);
    }
    mainTab.onClick = [this] { selectChain (0); };
    busTab.onClick  = [this] { selectChain (1); };
    busTab.setTooltip ("A second stereo chain that processes the output of the main chain, before the master level");
    content.addAndMakeVisible (busOn);
    busAtt = std::make_unique<BA> (processor.apvts, "buson", busOn);
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffe8b84a));
    statusLabel.setFont (juce::FontOptions (13.0f));
    statusLabel.setMinimumHorizontalScale (0.7f);
    content.addAndMakeVisible (statusLabel);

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
    processor.cancelScan();
    if (scanThread != nullptr) scanThread->stopThread (70000);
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
    updateStatus();

    meterL.tick (processor.peakL.exchange (0.0f));
    meterR.tick (processor.peakR.exchange (0.0f));
}

void WorkshopEditor::syncFromProcessor()
{
    const int n = processor.getNumSlots (chain());
    if (processor.selectedSlot >= n) processor.selectedSlot = n - 1;
    if (processor.selectedSlot < 0 && n > 0) processor.selectedSlot = 0;

    mainTab.setToggleState (chain() == 0, juce::dontSendNotification);
    busTab.setToggleState (chain() == 1, juce::dontSendNotification);
    mainTab.setColour (juce::TextButton::buttonColourId, chain() == 0 ? accent.withAlpha (0.55f) : juce::Colour (0xff2b2d33));
    busTab.setColour (juce::TextButton::buttonColourId, chain() == 1 ? accent.withAlpha (0.55f) : juce::Colour (0xff2b2d33));

    rebuildRows();
    showEmbedded();
    updateStatus();
    repaint();
}

void WorkshopEditor::updateStatus()
{
    juce::String text = processor.getStatus();
    if (processor.scanning.load())
        text = "Scanning VST3 " + juce::String (processor.scanDone.load()) + " / " + juce::String (processor.scanTotal.load())
             + "  " + processor.getScanCurrent() + "  (a plugin that does not answer within 60 seconds is dropped)";
    statusLabel.setText (text, juce::dontSendNotification);
}

void WorkshopEditor::selectChain (int c)
{
    if (c == chain()) return;
    closeEmbedded();
    processor.selectedChain = c;
    processor.selectedSlot = processor.getNumSlots (c) > 0 ? 0 : -1;
    syncFromProcessor();
}

void WorkshopEditor::rebuildRows()
{
    rows.clear();
    rowsHolder.removeAllChildren();

    const int c = chain();
    const int n = processor.getNumSlots (c);
    for (int i = 0; i < n; ++i)
    {
        auto* slot = processor.getSlot (c, i);
        if (slot == nullptr) continue;
        auto row = std::make_unique<SlotRow> (i + 1, slot->name(), i == processor.selectedSlot, slot->bypass.load(), slot->isVst3);

        row->onSelect = [this, i] { selectSlot (i); };
        row->onBypass = [this, i] (bool b) { processor.setSlotBypass (chain(), i, b); };
        row->onUp = [this, i]
        {
            if (i <= 0) return;
            closeEmbedded();
            auto& sel = processor.selectedSlot;
            sel = (sel == i) ? i - 1 : (sel == i - 1 ? i : sel);
            processor.moveSlot (chain(), i, i - 1);
        };
        row->onDown = [this, i]
        {
            if (i >= processor.getNumSlots (chain()) - 1) return;
            closeEmbedded();
            auto& sel = processor.selectedSlot;
            sel = (sel == i) ? i + 1 : (sel == i + 1 ? i : sel);
            processor.moveSlot (chain(), i, i + 1);
        };
        row->onRemove = [this, i]
        {
            closeEmbedded();
            processor.removeSlot (chain(), i);
            const int left = processor.getNumSlots (chain());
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

void WorkshopEditor::closePluginWindows()
{
    pluginWindows.clear();                       // hosted plugin windows must be gone before their plugin is
}

void WorkshopEditor::closeEmbedded()
{
    closePluginWindows();
    if (embedded != nullptr) content.removeChildComponent (embedded.get());
    embedded.reset();
    if (card != nullptr) content.removeChildComponent (card.get());
    card.reset();
    embeddedFor = nullptr;
}

void WorkshopEditor::openPluginWindow (juce::AudioProcessor* proc, const juce::String& title)
{
    if (proc == nullptr) return;
    auto it = pluginWindows.find (proc);
    if (it != pluginWindows.end()) { it->second->toFront (true); return; }

    juce::Component::SafePointer<WorkshopEditor> safe (this);
    auto win = std::make_unique<PluginWindow> (*proc, title, [safe, proc]
    {
        juce::MessageManager::callAsync ([safe, proc]      // never delete a window from inside its own button handler
        {
            if (safe != nullptr) safe->pluginWindows.erase (proc);
        });
    });
    pluginWindows[proc] = std::move (win);
}

void WorkshopEditor::showEmbedded()
{
    auto* slot = processor.getSlot (chain(), processor.selectedSlot);
    auto* target = slot != nullptr ? slot->proc.get() : nullptr;
    if (target == embeddedFor && (embedded != nullptr || card != nullptr || target == nullptr)) { layoutEmbedded(); return; }

    closeEmbedded();
    if (target == nullptr) return;
    embeddedFor = target;

    if (slot->isVst3)
    {
        const auto info = juce::String (slot->mono ? "Runs on one channel (mono), copied to both sides. " : "Runs in stereo. ")
                        + "Latency " + juce::String (target->getLatencySamples()) + " samples.\n"
                        + "Plugin windows open separately so they keep their own size and graphics.";
        card = std::make_unique<Vst3Card> (slot->desc.name, slot->desc.manufacturerName, info,
                                           [this, target, name = slot->desc.name] { openPluginWindow (target, name); });
        content.addAndMakeVisible (*card);
        layoutEmbedded();
        return;
    }

    embedded.reset (target->createEditorIfNeeded());
    if (embedded == nullptr) return;

    embedded->setResizable (false, false);       // the effect window is sized by this program, not by its own corner
    embeddedBaseW = juce::jmax (100, embedded->getWidth());
    embeddedBaseH = juce::jmax (100, embedded->getHeight());
    content.addAndMakeVisible (*embedded);
    layoutEmbedded();
}

void WorkshopEditor::layoutEmbedded()
{
    if (card != nullptr) card->setBounds (effectArea);
    if (embedded == nullptr) return;
    const float s = juce::jmin (2.0f, (float) effectArea.getWidth() / (float) embeddedBaseW,
                                      (float) effectArea.getHeight() / (float) embeddedBaseH);
    const int w = juce::jmax (50, juce::roundToInt ((float) embeddedBaseW * s));
    const int h = juce::jmax (50, juce::roundToInt ((float) embeddedBaseH * s));
    embedded->setBounds (effectArea.withSizeKeepingCentre (w, h));
}

void WorkshopEditor::showFolderMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Rigs folder  (Documents / The Workshop)");
    m.addItem (2, "IR library  (AppData / Roaming / The Workshop / IRs)");
    m.addItem (3, "NAM library  (AppData / Roaming / The Workshop / NAMs)");
    m.addItem (4, "Program data folder  (AppData / Roaming / The Workshop)");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&folderBtn),
                     [] (int r)
                     {
                         if (r == 1) WorkshopProcessor::getRigFolder().startAsProcess();
                         if (r == 2) WorkshopProcessor::getAssetFolder ("ir").startAsProcess();
                         if (r == 3) WorkshopProcessor::getAssetFolder ("nam").startAsProcess();
                         if (r == 4) WorkshopProcessor::getDataFolder().startAsProcess();
                     });
}

void WorkshopEditor::showAddMenu()
{
    juce::PopupMenu m;
    for (int i = 0; i < kNumEffects; ++i)
        m.addItem (i + 1, juce::String (effectInfo ((EffectType) i).name) + "   -   " + effectInfo ((EffectType) i).blurb);
    m.addSeparator();
    m.addItem (1000, "VST3 plugin...");
    m.addItem (1001, processor.scanning.load() ? "Stop VST3 scan" : "Scan for VST3 plugins");

    juce::Component::SafePointer<WorkshopEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn),
                     [safe] (int result)
                     {
                         if (safe == nullptr || result <= 0) return;
                         if (result == 1000) { safe->pickVst3(); return; }
                         if (result == 1001)
                         {
                             if (safe->processor.scanning.load()) safe->processor.cancelScan(); else safe->startScan();
                             return;
                         }
                         const int c = safe->chain();
                         const int idx = safe->processor.addEffect (c, (EffectType) (result - 1));
                         if (idx >= 0) safe->processor.selectedSlot = idx;     // the change message refreshes the window
                     });
}

void WorkshopEditor::startScan()
{
    if (processor.scanning.load()) return;
    if (scanThread != nullptr) scanThread->stopThread (1000);

    struct Scan : juce::Thread
    {
        explicit Scan (WorkshopProcessor& p) : Thread ("vst3 scan"), proc (p) {}
        void run() override
        {
            proc.scanForVst3();
            juce::MessageManager::callAsync ([&p = proc]
            {
                p.setStatus ("Found " + juce::String (p.knownPlugins.getNumTypes()) + " VST3 plugins"
                             + (p.lastScanSkipped > 0 ? ", dropped " + juce::String (p.lastScanSkipped.load())
                                                        + " that crashed or did not answer within 60 seconds" : juce::String()));
            });
        }
        WorkshopProcessor& proc;
    };
    scanThread = std::make_unique<Scan> (processor);
    scanThread->startThread();
}

void WorkshopEditor::pickVst3()
{
    auto types = processor.knownPlugins.getTypes();
    if (types.isEmpty())
    {
        processor.setStatus ("No VST3 plugins known yet - scanning now");
        startScan();
        return;
    }

    std::vector<juce::PluginDescription> all (types.begin(), types.end());
    juce::Component::SafePointer<WorkshopEditor> safe (this);
    auto* picker = new WsVst3Picker (std::move (all), [safe] (const juce::PluginDescription& d)
    {
        if (safe == nullptr) return;
        safe->processor.setStatus ("Loading " + d.name + " (it is dropped if it takes longer than 60 seconds)...");
        safe->processor.addVst3 (safe->chain(), d, [safe] (juce::String err)
        {
            if (safe != nullptr) safe->processor.setStatus (err);
        });
    });

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (picker);
    o.dialogTitle = "Add a VST3 plugin to the " + juce::String (chain() == 0 ? "main chain" : "stereo bus");
    o.dialogBackgroundColour = juce::Colour (0xff1c1f26);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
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

    if (auto* slot = processor.getSlot (chain(), processor.selectedSlot))
    {
        auto cap = captionArea;
        g.setColour (accent);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (slot->name(), cap.removeFromLeft (260), juce::Justification::centredLeft);
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (slot->isVst3 ? juce::String ("Hosted VST3 plugin") : juce::String (effectInfo (slot->type).blurb), cap, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (16.0f));
        g.drawText (chain() == 0 ? "Click  + Add effect  to start building the main chain." : "The stereo bus runs after the main chain. Click  + Add effect  to add to it.", effectArea, juce::Justification::centred);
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

    statusLabel.setBounds (area.removeFromBottom (20));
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
    {
        auto tabs = lp.removeFromTop (30);
        busOn.setBounds (tabs.removeFromRight (74));
        busTab.setBounds (tabs.removeFromRight (104)); tabs.removeFromRight (4);
        mainTab.setBounds (tabs.removeFromRight (104));
    }
    lp.removeFromTop (6);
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
