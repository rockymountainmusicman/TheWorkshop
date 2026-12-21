#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xffe0a458 };
    const juce::Colour panelFill { 0x12ffffff };
}

//==============================================================================
void IrWaveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0d0f13));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (juce::Colour (0xff23262e));
    g.drawHorizontalLine ((int) b.getCentreY(), 0.0f, b.getWidth());

    if (peaks.empty())
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (message, getLocalBounds(), juce::Justification::centred);
        return;
    }

    const float cy = b.getCentreY(), half = b.getHeight() * 0.5f - 6.0f;
    const float step = b.getWidth() / (float) peaks.size();
    juce::Path p;
    for (size_t i = 0; i < peaks.size(); ++i)
    {
        const float x = (float) i * step, a = juce::jlimit (0.0f, 1.0f, peaks[i]) * half;
        p.addRectangle (x, cy - a, juce::jmax (1.0f, step), juce::jmax (1.0f, a * 2.0f));
    }
    g.setColour (accent.withAlpha (0.85f));
    g.fillPath (p);
}

//==============================================================================
SculptorEditor::SculptorEditor (SculptorProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    auto& s = processor.apvts;

    content.addAndMakeVisible (wave);

    info.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    info.setFont (juce::FontOptions (13.0f));
    info.setMinimumHorizontalScale (0.7f);
    content.addAndMakeVisible (info);

    for (auto* b : { &loadBtn, &pairBtn, &folderBtn, &clearBtn, &prevIr, &nextIr }) content.addAndMakeVisible (b);
    loadBtn.onClick = [this] { chooseFile(); };
    pairBtn.onClick = [this] { choosePair(); };
    folderBtn.onClick = [this] { chooseFolder(); };
    clearBtn.onClick = [this] { processor.clearIr(); };
    prevIr.onClick = [this] { juce::String e; if (! processor.stepIrList (-1, e) && e.isNotEmpty()) info.setText (e, juce::dontSendNotification); };
    nextIr.onClick = [this] { juce::String e; if (! processor.stepIrList (1, e) && e.isNotEmpty()) info.setText (e, juce::dontSendNotification); };
    loadBtn.setTooltip ("Load a mono or stereo impulse response (WAV, AIFF or FLAC). A file named like Cab_L / Cab_R loads with its partner. "
                        "You can also drop files on the window.");
    pairBtn.setTooltip ("Pick two mono files, left and right, to use as one stereo IR");
    folderBtn.setTooltip ("Pick a folder of IRs (sub-folders included). Left / right files are joined into pairs. Step through them with < and >.");
    prevIr.setTooltip ("Previous IR in the folder");
    nextIr.setTooltip ("Next IR in the folder");
    listBox.setTextWhenNothingSelected ("No IR folder: click Folder...");
    listBox.setTextWhenNoChoicesAvailable ("No IR files in the folder");
    listBox.onChange = [this]
    {
        const int i = listBox.getSelectedId() - 1;
        if (i >= 0 && i != processor.getIrListIndex())
        {
            juce::String e;
            if (! processor.loadIrListEntry (i, e)) info.setText (e, juce::dontSendNotification);
        }
    };
    content.addAndMakeVisible (listBox);
    storeToggle.setTooltip ("Keep the impulse response itself in the session and in presets, so they work without the file "
                            "(on another computer, or after the file has moved)");
    storeToggle.setToggleState (processor.getStoreIrInState(), juce::dontSendNotification);
    storeToggle.onClick = [this] { processor.setStoreIrInState (storeToggle.getToggleState()); };
    content.addAndMakeVisible (storeToggle);

    content.addAndMakeVisible (monoToggle);
    aMono = std::make_unique<BA> (s, "irmono", monoToggle);
    content.addAndMakeVisible (eqOn);
    aEqOn = std::make_unique<BA> (s, "eqon", eqOn);

    setupKnob (mix,      "mix",      "IR MIX",    " %");
    setupKnob (attack,   "attack",   "ATTACK",    " ms");
    setupKnob (decay,    "decay",    "DECAY",     " %");
    setupKnob (gate,     "gate",     "GATE",      " %");
    setupKnob (predelay, "predelay", "PRE-DELAY", " ms");
    decay.s.setTooltip ("How fast the tail dies away. With GATE up, this sets when the gate shuts (10 ms to 2 s)");
    gate.s.setTooltip ("0 % = natural decay. Turn up to even out the tail and shut it off at the decay time; 100 % = a flat wall with a hard gate");
    setupKnob (irStart,  "irstart",  "START",     " ms");
    setupKnob (irLength, "irlength", "LENGTH",    "");
    setupKnob (irSize,   "irsize",   "SIZE",      " %");
    irStart.s.setTooltip ("Trims the start of the IR");
    irLength.s.setTooltip ("How long the IR is (after the start trim), with a short fade at the end. Full = all of it");
    irSize.s.setTooltip ("Stretches or squeezes the IR in time: a bigger or smaller room or cabinet");
    setupKnob (irLevel,  "irlevel",  "IR LEVEL",  " dB");
    setupKnob (output,   "output",   "OUTPUT",    " dB");

    setupKnob (lowBoost,  "lowboost",  "LOW BOOST", "");
    setupKnob (lowAtten,  "lowatten",  "LOW ATTEN", "");
    setupKnob (hiBoost,   "hiboost",   "HI BOOST",  "");
    setupKnob (bandwidth, "bw",        "BANDWIDTH", "");
    setupKnob (hiAtten,   "hiatten",   "HI ATTEN",  "");
    setupKnob (tube,      "tube",      "TUBE",      " %");

    setupSelector (eqPos,       "eqpos",       "EQ POSITION", { "Before IR", "IR only", "Output" });
    setupSelector (lowFreq,     "lowfreq",     "LOW FREQ",    { "20 Hz", "30 Hz", "60 Hz", "100 Hz" });
    setupSelector (hiFreq,      "hiboostfreq", "BOOST FREQ",  { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" });
    setupSelector (hiAttenFreq, "hiattenfreq", "ATTEN FREQ",  { "5 kHz", "10 kHz", "20 kHz" });

    juce::StringArray factory;
    for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "The Sculptor", factory, [this] (int i) { processor.applyPreset (i); });
    content.addAndMakeVisible (*presets);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);

    processor.addChangeListener (this);
    refreshIrInfo();
}

SculptorEditor::~SculptorEditor()
{
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void SculptorEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& title, const juce::String& suffix)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    k.s.setTextValueSuffix (suffix);
    content.addAndMakeVisible (k.s);

    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (k.l);

    k.att = std::make_unique<SA> (processor.apvts, id, k.s);
}

void SculptorEditor::setupSelector (Selector& sel, const juce::String& id, const juce::String& title, const juce::StringArray& items)
{
    sel.box.addItemList (items, 1);
    content.addAndMakeVisible (sel.box);
    sel.l.setText (title, juce::dontSendNotification);
    sel.l.setJustificationType (juce::Justification::centred);
    sel.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    sel.l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    content.addAndMakeVisible (sel.l);
    sel.att = std::make_unique<CA> (processor.apvts, id, sel.box);
}

void SculptorEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load an impulse response", processor.getLastIrFolder(),
                                                   "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f != juce::File()) loadFile (f);
                          });
}

void SculptorEditor::choosePair()
{
    chooser = std::make_unique<juce::FileChooser> ("Pick the left and the right IR (two files)", processor.getLastIrFolder(),
                                                   "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto files = fc.getResults();
                              if (files.size() != 2) { if (! files.isEmpty()) info.setText ("Pick exactly two files: the left and the right IR", juce::dontSendNotification); return; }
                              // the file whose name says right goes right; otherwise in the order picked
                              std::string base;
                              if (irlib::sideOf (files[0].getFileNameWithoutExtension().toStdString(), base) == 1) files.swap (0, 1);
                              juce::String err;
                              if (! processor.loadIrPair (files[0], files[1], err)) info.setText (err, juce::dontSendNotification);
                          });
}

void SculptorEditor::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Pick a folder of impulse responses", processor.getLastIrFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto dir = fc.getResult();
                              if (! dir.isDirectory()) return;
                              const int n = processor.setIrFolder (dir);
                              juce::String err;
                              if (n > 0 && processor.getIrListIndex() < 0) processor.loadIrListEntry (0, err);
                              if (n == 0) info.setText ("No WAV, AIFF or FLAC files in " + dir.getFullPathName(), juce::dontSendNotification);
                          });
}

void SculptorEditor::refreshList()
{
    const auto names = processor.getIrListNames();
    bool same = names.size() == listBox.getNumItems();
    for (int i = 0; same && i < names.size(); ++i) same = listBox.getItemText (i) == names[i];
    if (! same)
    {
        listBox.clear (juce::dontSendNotification);
        for (int i = 0; i < names.size(); ++i) listBox.addItem (names[i], i + 1);
    }
    const int idx = processor.getIrListIndex();
    if (idx >= 0) listBox.setSelectedId (idx + 1, juce::dontSendNotification);
    else listBox.setSelectedId (0, juce::dontSendNotification);
    listBox.setTooltip (processor.getIrFolder().getFullPathName());
    prevIr.setEnabled (names.size() > 0);
    nextIr.setEnabled (names.size() > 0);
}

void SculptorEditor::loadFile (const juce::File& f)
{
    juce::String err;
    if (! processor.loadIrFile (f, err))
        info.setText (err, juce::dontSendNotification);
}

bool SculptorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac") || juce::File (f).isDirectory()) return true;
    return false;
}

void SculptorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    // a dropped folder becomes the IR list; two dropped files become a left / right pair; one file loads on its own
    juce::Array<juce::File> irs;
    for (const auto& f : files)
    {
        const juce::File file (f);
        if (file.isDirectory())
        {
            juce::String err;
            if (processor.setIrFolder (file) > 0) processor.loadIrListEntry (0, err);
            return;
        }
        if (file.hasFileExtension ("wav;aif;aiff;flac")) irs.add (file);
    }
    if (irs.size() == 2)
    {
        std::string base;
        if (irlib::sideOf (irs[0].getFileNameWithoutExtension().toStdString(), base) == 1) irs.swap (0, 1);
        juce::String err;
        if (! processor.loadIrPair (irs[0], irs[1], err)) info.setText (err, juce::dontSendNotification);
    }
    else if (! irs.isEmpty()) loadFile (irs[0]);
}

void SculptorEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshIrInfo(); }

void SculptorEditor::refreshIrInfo()
{
    info.setText (processor.getIrInfo(), juce::dontSendNotification);
    storeToggle.setToggleState (processor.getStoreIrInState(), juce::dontSendNotification);
    refreshList();
    wave.setMessage ("Drop an impulse response here");
    wave.setPeaks (processor.getIrPreview());
}

//==============================================================================
void SculptorEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1a16), 0.0f, 0.0f,
                                             juce::Colour (0xff0c0b09), 0.0f, (float) baseH, false));
    g.fillAll();

    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("THE SCULPTOR", juce::Rectangle<int> (20, 20, 320, 44), juce::Justification::centredLeft);

    auto panel = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (panelFill);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (accent.withAlpha (0.25f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (accent.withAlpha (0.8f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, r.getX() + 14, r.getY() + 4, 200, 14, juce::Justification::centredLeft);
    };
    panel (irPanel, "IMPULSE RESPONSE");
    panel (shapePanel, "SHAPING AND TIME");
    panel (eqPanel, "PASSIVE-STYLE PROGRAM EQ");
}

void SculptorEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void SculptorEditor::layout()
{
    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    auto header = area.removeFromTop (44);
    presets->setBounds (header.removeFromRight (470).withSizeKeepingCentre (470, 28));
    area.removeFromTop (8);

    // IR panel: buttons + info on one row, waveform below
    irPanel = area.removeFromTop (204);
    {
        auto in = irPanel.reduced (14, 12);
        in.removeFromTop (8);
        auto row = in.removeFromTop (28);
        loadBtn.setBounds (row.removeFromLeft (86)); row.removeFromLeft (6);
        pairBtn.setBounds (row.removeFromLeft (86)); row.removeFromLeft (6);
        folderBtn.setBounds (row.removeFromLeft (86)); row.removeFromLeft (6);
        clearBtn.setBounds (row.removeFromLeft (62)); row.removeFromLeft (16);
        monoToggle.setBounds (row.removeFromLeft (130)); row.removeFromLeft (8);
        storeToggle.setBounds (row.removeFromLeft (170));
        in.removeFromTop (6);
        auto row2 = in.removeFromTop (26);
        prevIr.setBounds (row2.removeFromLeft (28)); row2.removeFromLeft (4);
        listBox.setBounds (row2.removeFromLeft (330)); row2.removeFromLeft (4);
        nextIr.setBounds (row2.removeFromLeft (28)); row2.removeFromLeft (12);
        info.setBounds (row2);
        in.removeFromTop (6);
        wave.setBounds (in);
    }
    area.removeFromTop (8);

    // shaping knobs
    shapePanel = area.removeFromTop (124);
    {
        auto in = shapePanel.reduced (14, 8);
        in.removeFromTop (12);
        const int w = in.getWidth() / 10;
        Knob* ks[] { &mix, &irStart, &irLength, &irSize, &attack, &decay, &gate, &predelay, &irLevel, &output };
        for (auto* k : ks)
        {
            auto cell = in.removeFromLeft (w);
            k->l.setBounds (cell.removeFromTop (16));
            k->s.setBounds (cell);
        }
    }
    area.removeFromTop (8);

    // EQ
    eqPanel = area;
    {
        auto in = eqPanel.reduced (14, 8);
        in.removeFromTop (12);
        auto row = in.removeFromTop (28);
        eqOn.setBounds (row.removeFromLeft (90));
        row.removeFromLeft (20);
        eqPos.l.setBounds (row.removeFromLeft (100));
        eqPos.box.setBounds (row.removeFromLeft (130).reduced (0, 1));
        in.removeFromTop (6);

        const int w = in.getWidth() / 9;
        auto knob = [&] (Knob& k)
        {
            auto cell = in.removeFromLeft (w);
            k.l.setBounds (cell.removeFromTop (16));
            k.s.setBounds (cell);
        };
        auto selector = [&] (Selector& sel)
        {
            auto cell = in.removeFromLeft (w).reduced (4, 0);
            sel.l.setBounds (cell.removeFromTop (16));
            sel.box.setBounds (cell.withTrimmedTop (60).withHeight (28));
        };
        knob (lowBoost);  knob (lowAtten);  selector (lowFreq);
        knob (hiBoost);   knob (bandwidth); selector (hiFreq);
        knob (hiAtten);   selector (hiAttenFreq);
        knob (tube);
    }
}
