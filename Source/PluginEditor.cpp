#include "PluginEditor.h"
#include "ResizingPanel.h"
#include "WindowTweaks.h"
#include "PackDialog.h"

namespace
{
    const juce::Colour accent { 0xfff0a030 };
    const juce::Colour panelFill { 0x10ffffff };

    // "L", "R", "M R30", "L20"... for the chain list (empty for a centred stereo slot)
    juce::String slotTag (const WorkshopProcessor::Slot& s)
    {
        const int side = s.side.load();
        juce::String t (wsroute::sideTag (side));
        const int p = juce::roundToInt (s.pan.load() * 100.0f);
        if (wsroute::usesPan (side) && p != 0)
            t << (t.isEmpty() ? "" : " ") << (p < 0 ? "L" : "R") << std::abs (p);
        if (s.invert.load()) t << (t.isEmpty() ? "" : " ") << juce::String (juce::CharPointer_UTF8 ("\xc3\x98"));
        const float a = s.alignMs.load();
        if (a > 0.0f) t << (t.isEmpty() ? "" : " ") << "+" << juce::String (a, a < 1.0f ? 2 : 1);
        return t;
    }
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
    const int tagW = tag.isNotEmpty() ? 44 : 0;
    g.drawText (name, 28, 0, getWidth() - 28 - 4 * 34 - 8 - (plugin ? 34 : 0) - tagW, getHeight(), juce::Justification::centredLeft);
    if (tag.isNotEmpty())
    {
        g.setColour (accent);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (tag, getWidth() - 4 * 34 - 8 - (plugin ? 34 : 0) - tagW, 0, tagW - 4, getHeight(), juce::Justification::centredRight);
    }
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

    for (auto* b : { &addBtn, &saveBtn, &loadBtn, &rigsBtn, &folderBtn, &packsBtn }) content.addAndMakeVisible (*b);
    packsBtn.setTooltip ("Export rigs with their IRs and NAM models as a pack (zip and Windows installer), or import a pack");
    packsBtn.onClick = [this] { showPacksMenu(); };

    // side and pan of the selected slot (for left / right captures, and for placing mono effects in the stereo field)
    for (auto* l : { &sideLabel, &panLabel, &alignLabel })
    {
        l->setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        l->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        l->setJustificationType (juce::Justification::centredRight);
        content.addChildComponent (*l);
    }
    sideLabel.setText ("SIDE", juce::dontSendNotification);
    panLabel.setText ("PAN", juce::dontSendNotification);
    alignLabel.setText ("ALIGN", juce::dontSendNotification);

    // polarity and manual time align of the selected slot
    phaseBtn.setClickingTogglesState (true);
    phaseBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a7bd5));
    phaseBtn.setTooltip ("Polarity: flip this instance's output (for lining up L / R captures, mics and parallel paths)");
    phaseBtn.onClick = [this]
    {
        processor.setSlotInvert (chain(), processor.selectedSlot, phaseBtn.getToggleState());
        updateRowTag (processor.selectedSlot);
    };
    content.addChildComponent (phaseBtn);
    alignSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    alignSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 118, 20);
    alignSlider.setRange (0.0, (double) wsroute::kMaxAlignMs, 0.001);
    alignSlider.setSkewFactorFromMidPoint (2.0);
    alignSlider.setDoubleClickReturnValue (true, 0.0);
    alignSlider.textFromValueFunction = [this] (double v)
    {
        const int smp = wsroute::alignSamples ((float) v, processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0);
        return juce::String (v, 2) + " ms / " + juce::String (smp) + " smp";
    };
    alignSlider.valueFromTextFunction = [this] (const juce::String& t)
    {
        // "1.5" or "1.5 ms" = milliseconds; "72 smp" / "72 s" = samples
        const auto lower = t.toLowerCase();
        if (lower.contains ("ms")) return lower.upToFirstOccurrenceOf ("ms", false, false).retainCharacters ("0123456789.").getDoubleValue();
        const double v = lower.retainCharacters ("0123456789.").getDoubleValue();
        if (lower.containsChar ('s')) return v * 1000.0 / (processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0);
        return v;
    };
    alignSlider.setTooltip ("Manual time align: delays this instance's output by 0 to 20 ms (the number on the right is samples). "
                            "Type 1.2 for milliseconds or 58 smp for samples; double-click for 0. Not compensated, so you can slide "
                            "one capture or mic against another until they line up. Arrow keys nudge it.");
    alignSlider.onValueChange = [this]
    {
        processor.setSlotAlign (chain(), processor.selectedSlot, (float) alignSlider.getValue());
        updateRowTag (processor.selectedSlot);
    };
    content.addChildComponent (alignSlider);
    for (int i = 0; i < wsroute::kNumSides; ++i) sideBox.addItem (wsroute::sideName (i), i + 1);
    sideBox.setTooltip ("Stereo: both sides (Pan is a balance).  Left only / Right only: the slot works on that side only and the other "
                        "side passes by in time - load the L capture of a pair in a Left only slot and the R capture in a Right only slot.  "
                        "Mono to pan: both sides summed to mono, then placed with Pan.");
    sideBox.onChange = [this]
    {
        processor.setSlotSide (chain(), processor.selectedSlot, sideBox.getSelectedId() - 1);
        syncSideControls();
        updateRowTag (processor.selectedSlot);
    };
    content.addChildComponent (sideBox);
    panSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    panSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
    panSlider.setRange (-100.0, 100.0, 1.0);
    panSlider.setDoubleClickReturnValue (true, 0.0);
    panSlider.textFromValueFunction = [] (double v)
    {
        const int p = juce::roundToInt (v);
        return p == 0 ? juce::String ("C") : (p < 0 ? "L" : "R") + juce::String (std::abs (p));
    };
    panSlider.valueFromTextFunction = [] (const juce::String& t)
    {
        const auto s = t.trim().toUpperCase();
        if (s.isEmpty() || s == "C") return 0.0;
        const double v = std::abs (s.retainCharacters ("0123456789.").getDoubleValue());
        return s.startsWithChar ('L') || s.startsWithChar ('-') ? -v : v;
    };
    panSlider.setTooltip ("Pan (double-click for centre). In Stereo it is a balance control; in Mono to pan it places the slot's output.");
    panSlider.onValueChange = [this]
    {
        processor.setSlotPan (chain(), processor.selectedSlot, (float) (panSlider.getValue() / 100.0));
        updateRowTag (processor.selectedSlot);
    };
    content.addChildComponent (panSlider);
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
    inMeter1.setTooltip ("What comes in on input 1");
    inMeter2.setTooltip ("What comes in on input 2");
    inMeter1.tag = "1"; inMeter2.tag = "2";
    content.addAndMakeVisible (inMeter1);
    content.addAndMakeVisible (inMeter2);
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

    // chain tabs: lanes A to D, then the stereo bus. Each takes effects dropped from the list (Ctrl copies).
    for (int k = 0; k < WorkshopProcessor::kNumChains; ++k)
    {
        const int c = WorkshopProcessor::kDisplayOrder[k];
        auto t = std::make_unique<LaneTab> (c);
        t->setClickingTogglesState (false);
        t->setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.55f));
        t->onClick = [this, c] { setPatchbayShown (false); selectChain (c); };
        t->onDrop = [this, c] (int fromChain, int from, bool copy) { moveOrCopy (fromChain, from, c, -1, copy); };
        content.addAndMakeVisible (*t);
        tabs[(size_t) k] = std::move (t);
    }
    rowsHolder.onDrop = [this] (int fromChain, int from, int at, bool copy) { moveOrCopy (fromChain, from, chain(), at, copy); };

    patchBtn.setClickingTogglesState (false);
    patchBtn.setTooltip ("TheVirtualPatchbay: the whole signal path. Route the four lanes in parallel, in series, split L / R, wet / dry... "
                         "and save your own routings.");
    patchBtn.onClick = [this] { setPatchbayShown (! patchbayShown); };
    content.addAndMakeVisible (patchBtn);
    patchbay = std::make_unique<WorkshopPatchbayView> (processor);
    patchbay->onEditChain = [this] (int c) { setPatchbayShown (false); selectChain (c); };
    patchbay->onSlotDropped = [this] (int fromChain, int from, int toChain, bool copy) { moveOrCopy (fromChain, from, toChain, -1, copy); };
    content.addChildComponent (*patchbay);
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

    muteBtn.setClickingTogglesState (true);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd0342c));
    muteBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    muteBtn.setTooltip ("Silences The Workshop's output. Everything keeps running, so you can still tune, and see your input.");
    content.addAndMakeVisible (muteBtn);
    muteAtt = std::make_unique<BA> (processor.apvts, "mute", muteBtn);

    mix.setSliderStyle (juce::Slider::LinearHorizontal);
    mix.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    mix.setTextValueSuffix (" %");
    mix.setDoubleClickReturnValue (true, 100.0);
    mix.setTooltip ("Output dry/wet. 0 % is your dry input, 100 % is the full rig. The dry is delayed to match the rig's latency.");
    content.addAndMakeVisible (mix);
    mixAtt = std::make_unique<SA> (processor.apvts, "mix", mix);
    mixLabel.setText ("MIX", juce::dontSendNotification);
    mixLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    content.addAndMakeVisible (mixLabel);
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
    processor.editorBeingDeleted (this);  // plugin wrappers do this too; a program that builds The Workshop in may not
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

    // rigs in the folder itself first, then one sub-menu per folder (installed packs live in their own folder)
    const auto root = WorkshopProcessor::getRigFolder();
    juce::StringArray folderNames;
    std::vector<juce::PopupMenu> folderMenus;
    bool anyTop = false;
    for (int i = 0; i < rigs.size() && i < 500; ++i)
    {
        const auto parent = rigs[i].getParentDirectory();
        if (parent == root) { m.addItem (i + 1, rigs[i].getFileNameWithoutExtension()); anyTop = true; continue; }
        const auto folder = parent.getRelativePathFrom (root).replaceCharacter ('\\', '/');
        int idx = folderNames.indexOf (folder);
        if (idx < 0) { folderNames.add (folder); folderMenus.emplace_back(); idx = folderNames.size() - 1; }
        folderMenus[(size_t) idx].addItem (i + 1, rigs[i].getFileNameWithoutExtension());
    }
    if (anyTop && ! folderNames.isEmpty()) m.addSeparator();
    for (int f = 0; f < folderNames.size(); ++f) m.addSubMenu (folderNames[f], folderMenus[(size_t) f]);

    juce::Component::SafePointer<WorkshopEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rigsBtn),
                     [safe, rigs] (int result)
                     {
                         if (safe == nullptr || result <= 0 || result > rigs.size()) return;
                         safe->processor.loadRigFile (rigs[result - 1]);
                     });
}

void WorkshopEditor::showPacksMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Export pack...  (rigs with their IRs and NAM models: a .zip for Windows, Mac and Linux, + Windows installer)");
    m.addItem (2, "Import pack...  (.zip, or a pack installer .exe)");
    juce::Component::SafePointer<WorkshopEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&packsBtn),
                     [safe] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r == 1) safe->exportPack();
                         if (r == 2) safe->importPack();
                     });
}

void WorkshopEditor::exportPack()
{
    auto* dlg = new WsPackExportDialog (processor.listRigs(), WorkshopProcessor::getRigFolder(),
        [] (const wspack::Info& info, const juce::Array<juce::File>& rigs, const juce::File& zipFile) -> juce::String
        {
            juce::String err;
            if (! wspack::writeZip (rigs, WorkshopProcessor::getRigFolder(), info, zipFile, err))
                return "Export failed: " + err;

            juce::String msg = "Saved " + zipFile.getFileName();
            const auto installer = WorkshopProcessor::findPackInstallerExe();
            if (installer.existsAsFile())
            {
                const auto exe = zipFile.getSiblingFile (zipFile.getFileNameWithoutExtension() + " Setup.exe");
                if (wspack::writeInstaller (installer, zipFile, exe, err)) msg << " and " << exe.getFileName();
                else msg << ". The installer was not made: " << err;
            }
            else
            {
               #if JUCE_WINDOWS
                msg << ". The installer (.exe) was not made: TheWorkshopPackInstaller.exe was not found next to the program.";
               #else
                msg << ". Installers (.exe) are made on Windows; on this computer the pack is a .zip, imported with Packs / Import pack.";
               #endif
            }
            zipFile.revealToUser();
            return msg + ".";
        });

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (dlg);
    o.dialogTitle = "Export a pack";
    o.dialogBackgroundColour = juce::Colour (0xff1c1f26);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}

void WorkshopEditor::importPack()
{
    auto start = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");
    if (! start.isDirectory()) start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Import a pack", start, "*.zip;*.exe");
    juce::Component::SafePointer<WorkshopEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f == juce::File()) return;

                              std::shared_ptr<juce::ZipFile> zip (wspack::openPack (f).release());
                              wspack::Info info;
                              if (zip == nullptr || ! wspack::readInfo (*zip, info))
                              {
                                  safe->processor.setStatus (f.getFileName() + " is not a Workshop pack");
                                  return;
                              }

                              juce::String text;
                              text << (info.name.isNotEmpty() ? info.name : f.getFileNameWithoutExtension());
                              if (info.author.isNotEmpty()) text << "  by " << info.author;
                              text << "\n\n" << info.rigs.size() << " rigs, " << info.irs.size() << " IRs, " << info.nams.size() << " NAM models.";
                              if (info.notes.trim().isNotEmpty()) text << "\n\n" << info.notes.trim().substring (0, 600);
                              text << "\n\nThe rigs go in Documents / The Workshop / " << wspack::folderNameFor (info.name)
                                   << ", the IRs and models in the library.";

                              juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Import pack", text, "Install", "Cancel", safe.getComponent(),
                                  juce::ModalCallbackFunction::create ([safe, zip, info] (int result)
                                  {
                                      if (result == 0 || safe == nullptr) return;
                                      const auto r = wspack::install (*zip, info);
                                      safe->processor.setStatus (r.summary().replaceCharacter ('\n', ' '));
                                  }));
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
    for (auto& w : pluginWindows) w.second->followOwner();
    gateLed.set (processor.gateIsOpen.load() && gateOn.getToggleState());
    updateStatus();

    meterL.tick (processor.peakL.exchange (0.0f));
    inMeter1.tick (processor.inPeak1.exchange (0.0f));
    inMeter2.tick (processor.inPeak2.exchange (0.0f));
    meterR.tick (processor.peakR.exchange (0.0f));
}

void WorkshopEditor::syncFromProcessor()
{
    const int n = processor.getNumSlots (chain());
    if (processor.selectedSlot >= n) processor.selectedSlot = n - 1;
    if (processor.selectedSlot < 0 && n > 0) processor.selectedSlot = 0;

    updateTabs();
    if (patchbay != nullptr) patchbay->refresh();

    rebuildRows();
    showEmbedded();
    syncSideControls();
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

void WorkshopEditor::updateTabs()
{
    const auto plan = processor.currentPlan();
    for (auto& t : tabs)
    {
        const int c = t->chain;
        const int n = processor.getNumSlots (c);
        const int lane = WorkshopProcessor::laneOfChain (c);
        juce::String text = lane < 0 ? juce::String ("Bus") : juce::String::charToString ((juce::juce_wchar) ('A' + lane));
        if (n > 0) text << " " << n;
        t->setButtonText (text);
        const bool sel = c == chain() && ! patchbayShown;
        t->setToggleState (sel, juce::dontSendNotification);
        t->setColour (juce::TextButton::buttonColourId, sel ? accent.withAlpha (0.55f) : juce::Colour (0xff2b2d33));
        t->setColour (juce::TextButton::textColourOffId, lane >= 0 && ! plan.plays[lane] ? juce::Colours::grey : juce::Colours::white);

        juce::String tip = WorkshopProcessor::chainName (c);
        if (lane >= 0)
        {
            const auto& ln = processor.getLane (lane);
            tip << ": " << WorkshopPatchbayView::cablesText (plan.from[lane])
                << ", " << wslane::inputName (ln.input.load()) << ", " << (plan.heard[lane] ? "heard" : plan.plays[lane] ? "feeds other lanes" : "empty");
        }
        else tip << ": runs on the mix of the lanes";
        const auto summary = processor.chainSummary (c);
        if (summary.isNotEmpty()) tip << "\n" << summary;
        t->setTooltip (tip + "\nDrop an effect here to move it (hold Ctrl to copy).");
    }
    patchBtn.setColour (juce::TextButton::buttonColourId, patchbayShown ? accent.withAlpha (0.55f) : juce::Colour (0xff2b2d33));
}

void WorkshopEditor::setPatchbayShown (bool show)
{
    if (show == patchbayShown) return;
    patchbayShown = show;
    if (show) closeEmbedded();
    if (patchbay != nullptr) { patchbay->setVisible (show); if (show) { patchbay->refresh(); patchbay->toFront (false); } }
    updateTabs();
    showEmbedded();
    syncSideControls();
    repaint();
}

void WorkshopEditor::moveOrCopy (int fromChain, int from, int toChain, int insertAt, bool copy)
{
    if (processor.getSlot (fromChain, from) == nullptr) return;
    closeEmbedded();
    if (copy)
    {
        juce::Component::SafePointer<WorkshopEditor> safe (this);
        processor.copySlotTo (fromChain, from, toChain, [safe] (juce::String err)
        {
            if (safe == nullptr) return;
            if (err.isNotEmpty()) safe->processor.setStatus (err);
        });
        return;
    }
    if (fromChain == toChain)
    {
        const int n = processor.getNumSlots (toChain);
        int to = insertAt < 0 ? n - 1 : (insertAt > from ? insertAt - 1 : insertAt);
        to = juce::jlimit (0, n - 1, to);
        if (to == from) { syncFromProcessor(); return; }
        processor.selectedSlot = to;
        processor.moveSlot (toChain, from, to);
        return;
    }
    const int before = processor.getNumSlots (toChain);
    if (! processor.moveSlotTo (fromChain, from, toChain, insertAt))
    {
        processor.setStatus (WorkshopProcessor::chainName (toChain) + " is full");
        return;
    }
    processor.setStatus ("Moved to " + WorkshopProcessor::chainName (toChain));
    if (! patchbayShown)
    {
        processor.selectedChain = toChain;
        processor.selectedSlot = insertAt < 0 ? before : juce::jlimit (0, before, insertAt);
    }
    else if (processor.selectedChain == fromChain)
        processor.selectedSlot = juce::jmin (processor.selectedSlot, processor.getNumSlots (fromChain) - 1);
    syncFromProcessor();
}

void WorkshopEditor::showRowMenu (int index)
{
    auto* slot = processor.getSlot (chain(), index);
    if (slot == nullptr) return;
    juce::PopupMenu move, copy;
    for (int k = 0; k < WorkshopProcessor::kNumChains; ++k)
    {
        const int c = WorkshopProcessor::kDisplayOrder[k];
        move.addItem (100 + c, WorkshopProcessor::chainName (c), c != chain());
        copy.addItem (200 + c, WorkshopProcessor::chainName (c));
    }
    juce::PopupMenu m;
    m.addSectionHeader (slot->name());
    m.addSubMenu ("Move to", move);
    m.addSubMenu ("Copy to (a second instance, same settings)", copy);
    juce::Component::SafePointer<WorkshopEditor> safe (this);
    const int from = chain();
    m.showMenuAsync (juce::PopupMenu::Options(), [safe, from, index] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r >= 200) safe->moveOrCopy (from, index, r - 200, -1, true);
        else if (r >= 100) safe->moveOrCopy (from, index, r - 100, -1, false);
    });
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
        row->setTag (slotTag (*slot));

        row->setDragInfo (c, i);
        row->onSelect = [this, i] { selectSlot (i); };
        row->onMenu = [this, i] { showRowMenu (i); };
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
    if (patchbayShown) { patchbayShown = false; patchbay->setVisible (false); updateTabs(); }
    processor.selectedSlot = index;
    for (size_t i = 0; i < rows.size(); ++i) rows[i]->setSelected ((int) i == index);
    showEmbedded();
    syncSideControls();
    repaint();
}

void WorkshopEditor::syncSideControls()
{
    auto* slot = processor.getSlot (chain(), processor.selectedSlot);
    const bool show = slot != nullptr && ! patchbayShown;
    for (juce::Component* comp : { (juce::Component*) &sideLabel, (juce::Component*) &panLabel, (juce::Component*) &sideBox, (juce::Component*) &panSlider,
                                   (juce::Component*) &phaseBtn, (juce::Component*) &alignSlider, (juce::Component*) &alignLabel })
        comp->setVisible (show);
    if (! show) return;
    phaseBtn.setToggleState (slot->invert.load(), juce::dontSendNotification);
    alignSlider.setValue (slot->alignMs.load(), juce::dontSendNotification);

    const int side = slot->side.load();
    sideBox.setSelectedId (side + 1, juce::dontSendNotification);
    panSlider.setValue (juce::roundToInt (slot->pan.load() * 100.0f), juce::dontSendNotification);
    const bool panOn = wsroute::usesPan (side);
    panSlider.setEnabled (panOn);
    panLabel.setEnabled (panOn);
    panSlider.setAlpha (panOn ? 1.0f : 0.4f);
}

void WorkshopEditor::updateRowTag (int index)
{
    if (auto* slot = processor.getSlot (chain(), index))
        if (juce::isPositiveAndBelow (index, (int) rows.size()))
            rows[(size_t) index]->setTag (slotTag (*slot));
}

void WorkshopEditor::closePluginWindows()
{
    pluginWindows.clear();                       // hosted plugin windows must be gone before their plugin is
}

void WorkshopEditor::closeEmbedded()
{
    closePluginWindows();
    if (embedded != nullptr)
    {
        // It is deleted while it is still in the window: a panel drawn with OpenGL (Sand Plate) can only tell the window goodbye from there,
        // and on Linux the window would otherwise go on calling it.
        embedded->processor.editorBeingDeleted (embedded.get());      // without this, createEditorIfNeeded() gives nothing the next time
    }
    embedded.reset();
    if (card != nullptr) content.removeChildComponent (card.get());
    card.reset();
    embeddedFor = nullptr;
}

void WorkshopEditor::openPluginWindow (juce::AudioProcessor* proc, const juce::String& title)
{
    if (proc == nullptr) return;
    auto it = pluginWindows.find (proc);
    if (it != pluginWindows.end())
    {
        if (! it->second->nativeWindowLost()) { it->second->bringForward(); return; }
        pluginWindows.erase (it);
    }

    juce::Component::SafePointer<WorkshopEditor> safe (this);
    auto win = std::make_unique<PluginWindow> (*proc, title, *this, [safe, proc]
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
    if (patchbayShown) { closeEmbedded(); return; }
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
    if (auto* panel = dynamic_cast<ResizingPanel*> (embedded.get()))
        panel->onPanelResized = [this, panel]
        {
            embeddedBaseW = juce::jmax (100, panel->panelWidth());
            embeddedBaseH = juce::jmax (100, panel->panelHeight());
            layoutEmbedded();
        };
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
    m.addSectionHeader ("Our effects, in signal order");
    auto categories = effectCategories();
    for (int i = 0; i < kNumEffects; ++i) categories.addIfNotAlreadyThere (effectInfo ((EffectType) i).category);
    for (auto& category : categories)
    {
        juce::PopupMenu group;
        for (int i = 0; i < kNumEffects; ++i)
            if (category == effectInfo ((EffectType) i).category)
                group.addItem (i + 1, juce::String (effectInfo ((EffectType) i).name) + "   -   " + effectInfo ((EffectType) i).blurb);
        if (group.getNumItems() > 0) m.addSubMenu (category, group);
    }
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
    o.dialogTitle = "Add a VST3 plugin to " + WorkshopProcessor::chainName (chain());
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

    if (patchbayShown) {}
    else if (auto* slot = processor.getSlot (chain(), processor.selectedSlot))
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
        const int lane = WorkshopProcessor::laneOfChain (chain());
        const juce::String msg = lane < 0 ? juce::String ("The stereo bus runs on the mix of the lanes. Click  + Add effect  to add to it.")
                               : lane == 0 ? juce::String ("Click  + Add effect  to start building lane A, or open TheVirtualPatchbay to route the lanes.")
                               : WorkshopProcessor::chainName (chain()) + " is empty. Add effects here, or drag them in from another lane.";
        g.drawText (msg, effectArea, juce::Justification::centred);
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
    packsBtn.setBounds (header.removeFromRight (70).withSizeKeepingCentre (70, 28));     header.removeFromRight (6);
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
        r.removeFromLeft (10);
        auto ins = r.removeFromLeft (92).withSizeKeepingCentre (92, 24);
        inMeter1.setBounds (ins.removeFromTop (11));
        inMeter2.setBounds (ins.removeFromBottom (11));
        r.removeFromLeft (18);
        gateOn.setBounds (r.removeFromLeft (64));
        gateLed.setBounds (r.removeFromLeft (24).withSizeKeepingCentre (22, 22));
        r.removeFromLeft (20);
        gateThrL.setBounds (r.removeFromLeft (78));  gateThr.setBounds (r.removeFromLeft (200));  r.removeFromLeft (14);
        gateHoldL.setBounds (r.removeFromLeft (44)); gateHold.setBounds (r.removeFromLeft (180)); r.removeFromLeft (14);
        gateRelL.setBounds (r.removeFromLeft (66));  gateRel.setBounds (r.removeFromLeft (220));
    }
    area.removeFromTop (8);

    statusLabel.setBounds (area.removeFromBottom (20));
    auto bottom = area.removeFromBottom (44);
    area.removeFromBottom (8);
    masterLabel.setBounds (bottom.removeFromLeft (70));
    muteBtn.setBounds (bottom.removeFromLeft (76).withSizeKeepingCentre (76, 30));
    bottom.removeFromLeft (10);
    master.setBounds (bottom.removeFromLeft (290));
    bottom.removeFromLeft (20);
    mixLabel.setBounds (bottom.removeFromLeft (44));
    mix.setBounds (bottom.removeFromLeft (300));
    bottom.removeFromLeft (16);
    meterL.setBounds (bottom.removeFromTop (18).reduced (0, 2));
    meterR.setBounds (bottom.removeFromTop (18).reduced (0, 2));

    leftPanel = area.removeFromLeft (360);
    area.removeFromLeft (12);
    rightPanel = area;

    auto lp = leftPanel.reduced (8);
    patchBtn.setBounds (lp.removeFromTop (30));
    lp.removeFromTop (6);
    {
        auto row = lp.removeFromTop (30);
        busOn.setBounds (row.removeFromRight (74));
        row.removeFromRight (4);
        const int w = (row.getWidth() - 4 * 3) / WorkshopProcessor::kNumChains;
        for (auto& t : tabs) { t->setBounds (row.removeFromLeft (w)); row.removeFromLeft (3); }
    }
    lp.removeFromTop (6);
    addBtn.setBounds (lp.removeFromBottom (34));
    lp.removeFromBottom (8);
    viewport.setBounds (lp);

    const int rowH = 46;
    rowsHolder.rowPitch = rowH + 4;
    const int w = viewport.getMaximumVisibleWidth();
    rowsHolder.setSize (w, juce::jmax (viewport.getHeight(), (int) rows.size() * (rowH + 4)));
    for (size_t i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, (int) i * (rowH + 4), w, rowH);

    auto rp = rightPanel.reduced (10);
    captionArea = rp.removeFromTop (30);
    {
        auto r = captionArea;
        alignSlider.setBounds (r.removeFromRight (240).withSizeKeepingCentre (240, 24));
        alignLabel.setBounds (r.removeFromRight (46));
        r.removeFromRight (8);
        phaseBtn.setBounds (r.removeFromRight (30).withSizeKeepingCentre (30, 24));
        r.removeFromRight (10);
        panSlider.setBounds (r.removeFromRight (150).withSizeKeepingCentre (150, 24));
        panLabel.setBounds (r.removeFromRight (36));
        r.removeFromRight (10);
        sideBox.setBounds (r.removeFromRight (124).withSizeKeepingCentre (124, 24));
        sideLabel.setBounds (r.removeFromRight (40));
        captionArea = r;
    }
    rp.removeFromTop (4);
    effectArea = rp;
    if (patchbay != nullptr) patchbay->setBounds (rightPanel.reduced (10));
    layoutEmbedded();
}
