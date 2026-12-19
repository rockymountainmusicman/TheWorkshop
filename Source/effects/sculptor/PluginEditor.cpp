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

    content.addAndMakeVisible (loadBtn);
    content.addAndMakeVisible (clearBtn);
    loadBtn.onClick = [this] { chooseFile(); };
    clearBtn.onClick = [this] { processor.clearIr(); };
    loadBtn.setTooltip ("Load a mono or stereo impulse response (WAV, AIFF or FLAC). You can also drop a file on the window.");

    content.addAndMakeVisible (monoToggle);
    aMono = std::make_unique<BA> (s, "irmono", monoToggle);
    content.addAndMakeVisible (eqOn);
    aEqOn = std::make_unique<BA> (s, "eqon", eqOn);

    setupKnob (mix,      "mix",      "IR MIX",    " %");
    setupKnob (attack,   "attack",   "ATTACK",    " ms");
    setupKnob (decay,    "decay",    "DECAY",     " %");
    setupKnob (predelay, "predelay", "PRE-DELAY", " ms");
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

    for (int i = 0; i < processor.getNumPresets(); ++i)
        presetBox.addItem (processor.getPresetName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this] { processor.applyPreset (presetBox.getSelectedId() - 1); };
    content.addAndMakeVisible (presetBox);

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

void SculptorEditor::loadFile (const juce::File& f)
{
    juce::String err;
    if (! processor.loadIrFile (f, err))
        info.setText (err, juce::dontSendNotification);
}

bool SculptorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac")) return true;
    return false;
}

void SculptorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac")) { loadFile (juce::File (f)); break; }
}

void SculptorEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshIrInfo(); }

void SculptorEditor::refreshIrInfo()
{
    info.setText (processor.getIrInfo(), juce::dontSendNotification);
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
    panel (shapePanel, "SHAPING");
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
    presetBox.setBounds (header.removeFromRight (200).withSizeKeepingCentre (200, 28));
    area.removeFromTop (8);

    // IR panel: buttons + info on one row, waveform below
    irPanel = area.removeFromTop (172);
    {
        auto in = irPanel.reduced (14, 12);
        in.removeFromTop (8);
        auto row = in.removeFromTop (28);
        loadBtn.setBounds (row.removeFromLeft (100)); row.removeFromLeft (6);
        clearBtn.setBounds (row.removeFromLeft (70)); row.removeFromLeft (14);
        monoToggle.setBounds (row.removeFromLeft (140)); row.removeFromLeft (10);
        info.setBounds (row);
        in.removeFromTop (8);
        wave.setBounds (in);
    }
    area.removeFromTop (8);

    // shaping knobs
    shapePanel = area.removeFromTop (130);
    {
        auto in = shapePanel.reduced (14, 8);
        in.removeFromTop (12);
        const int w = in.getWidth() / 6;
        Knob* ks[] { &mix, &attack, &decay, &predelay, &irLevel, &output };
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
