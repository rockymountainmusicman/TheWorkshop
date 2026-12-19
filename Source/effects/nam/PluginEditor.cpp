#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xffd9534f };
    const juce::Colour panelFill { 0x10ffffff };
}

NamFxEditor::NamFxEditor (NamFxProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);

    content.addAndMakeVisible (loadBtn);
    content.addAndMakeVisible (clearBtn);
    loadBtn.onClick = [this] { chooseFile(); };
    clearBtn.onClick = [this] { processor.clearModel(); };
    loadBtn.setTooltip ("Load a Neural Amp Modeler capture. You can also drop a .nam file on the window.");

    info.setColour (juce::Label::textColourId, juce::Colours::white);
    info.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    info.setMinimumHorizontalScale (0.6f);
    content.addAndMakeVisible (info);

    hint.setColour (juce::Label::textColourId, juce::Colours::grey);
    hint.setFont (juce::FontOptions (12.0f));
    hint.setJustificationType (juce::Justification::topLeft);
    hint.setText ("NAM captures are made at 48 kHz: set your audio interface to 48 kHz for the most accurate tone. "
                  "With no model loaded the signal passes through unchanged.", juce::dontSendNotification);
    content.addAndMakeVisible (hint);

    auto knob = [this] (juce::Slider& s, juce::Label& l, const char* title, const char* id, std::unique_ptr<SA>& att)
    {
        s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
        s.setTextValueSuffix (" dB");
        s.setDoubleClickReturnValue (true, 0.0);
        content.addAndMakeVisible (s);
        l.setText (title, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        content.addAndMakeVisible (l);
        att = std::make_unique<SA> (processor.apvts, id, s);
    };
    knob (inKnob,  inLabel,  "INPUT GAIN",   "ingain",  inAtt);
    knob (outKnob, outLabel, "OUTPUT LEVEL", "outgain", outAtt);

    processor.addChangeListener (this);
    refreshInfo();

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 3, baseH * 3);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (25);
}

NamFxEditor::~NamFxEditor()
{
    stopTimer();
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void NamFxEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshInfo(); }

void NamFxEditor::timerCallback()
{
    auto follow = [] (float& level, float peak)
    {
        const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
        level = db > level ? db : juce::jmax (db, level - 2.5f);
    };
    follow (inLevel,  processor.inPeak.exchange (0.0f));
    follow (outLevel, processor.outPeak.exchange (0.0f));
    repaint();
}

void NamFxEditor::refreshInfo()
{
    const auto st = processor.getStatus();
    if (st.isNotEmpty()) info.setText (st, juce::dontSendNotification);
    else info.setText (processor.hasModel() ? processor.getModelName() : juce::String ("No model loaded"), juce::dontSendNotification);
    info.setColour (juce::Label::textColourId, st.isNotEmpty() ? juce::Colour (0xffe8b84a) : juce::Colours::white);
    clearBtn.setEnabled (processor.hasModel());
}

void NamFxEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a NAM model", processor.getLastFolder(), "*.nam");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f != juce::File()) loadFile (f);
                          });
}

void NamFxEditor::loadFile (const juce::File& f)
{
    juce::String err;
    if (! processor.loadModel (f, err))
        info.setText (err, juce::dontSendNotification);
}

bool NamFxEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".nam")) return true;
    return false;
}

void NamFxEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".nam")) { loadFile (juce::File (f)); break; }
}

void NamFxEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1414), 0.0f, 0.0f,
                                             juce::Colour (0xff0b0808), 0.0f, (float) baseH, false));
    g.fillAll();

    g.setColour (accent);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("NAM INPUT", 20, 14, 300, 36, juce::Justification::centredLeft);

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
    panel (modelPanel, "NEURAL AMP MODEL");
    panel (levelPanel, "LEVELS");

    // little level meters next to the knobs
    auto meter = [&] (juce::Rectangle<int> r, float db)
    {
        g.setColour (juce::Colour (0xff0e1014));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
        const float h = (float) r.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
        g.setColour (db > -3.0f ? juce::Colour (0xfff85149) : juce::Colour (0xff3fb950));
        g.fillRect ((float) r.getX(), (float) r.getBottom() - h, (float) r.getWidth(), h);
    };
    meter (juce::Rectangle<int> (levelPanel.getX() + 20, levelPanel.getY() + 26, 10, levelPanel.getHeight() - 40), inLevel);
    meter (juce::Rectangle<int> (levelPanel.getRight() - 30, levelPanel.getY() + 26, 10, levelPanel.getHeight() - 40), outLevel);
}

void NamFxEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    content.setBounds (0, 0, baseW, baseH);

    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (20);
    area.removeFromTop (46);
    modelPanel = area.removeFromTop (150);
    area.removeFromTop (12);
    levelPanel = area;

    auto mp = modelPanel.reduced (14, 22);
    auto buttons = mp.removeFromBottom (30);
    clearBtn.setBounds (buttons.removeFromRight (80)); buttons.removeFromRight (8);
    loadBtn.setBounds (buttons.removeFromRight (170));
    info.setBounds (mp.removeFromTop (30));
    hint.setBounds (mp);

    auto lp = levelPanel.reduced (46, 22);
    auto half = lp.getWidth() / 2;
    auto a = lp.removeFromLeft (half), b = lp;
    inLabel.setBounds (a.removeFromTop (16));   inKnob.setBounds (a);
    outLabel.setBounds (b.removeFromTop (16));  outKnob.setBounds (b);
}
