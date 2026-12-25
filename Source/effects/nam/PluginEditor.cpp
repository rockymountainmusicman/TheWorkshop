#include "PluginEditor.h"

using namespace namlook;

namespace
{
    constexpr int margin = 18, headerH = 32, gap = 10, titleH = 62, dialH = 78, levelsH = 146, eqH = 158;
    constexpr float floorDb = -60.0f, topDb = 6.0f;
}

void NamFxEditor::Header::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (over ? lacquerDark.brighter (0.12f) : lacquerDark);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (brass);
    g.drawRoundedRectangle (r.reduced (0.7f), 5.0f, 1.4f);

    juce::Path arrow;
    arrow.addTriangle (-5.5f, -3.5f, 5.5f, -3.5f, 0.0f, 4.5f);
    g.fillPath (arrow, juce::AffineTransform::rotation (folded ? -juce::MathConstants<float>::halfPi : 0.0f).translated (18.0f, r.getCentreY()));
    g.setColour (cream);
    g.setFont (look.fonts.title (18.0f));
    g.drawText (getName(), 34, 0, 200, getHeight(), juce::Justification::centredLeft);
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
    clearBtn.setTooltip ("Take the capture out. The sound then passes through unchanged.");

    info.getProperties().set ("big", true);
    info.setMinimumHorizontalScale (0.6f);
    content.addAndMakeVisible (info);
    hint.setText ("Captures are made at 48 kHz, so set your audio interface to 48 kHz for the truest tone.", juce::dontSendNotification);
    hint.setMinimumHorizontalScale (0.7f);
    content.addAndMakeVisible (hint);

    for (auto* h : { &levelsHeader, &eqHeader }) content.addAndMakeVisible (h);
    levelsHeader.setTooltip ("Click to fold this section away, or to open it");
    eqHeader.setTooltip ("Click to fold this section away, or to open it. Folding does not switch the EQ off.");
    levelsHeader.onClick = [this] { processor.levelsFolded = ! processor.levelsFolded; updateSections(); };
    eqHeader.onClick     = [this] { processor.eqFolded = ! processor.eqFolded; updateSections(); };

    setUp (inKnob,  "Input Gain",   "ingain",  "How hard the guitar hits the amp. Aim for a green light.");
    setUp (outKnob, "Output Level", "outgain", "How loud the amp comes out");
    const char* names[] = { "Bass", "Middle", "Treble" };
    const char* preIds[] = { "prebass", "premid", "pretreble" };
    const char* postIds[] = { "postbass", "postmid", "posttreble" };
    for (size_t i = 0; i < 3; ++i)
    {
        setUp (pre[i],  names[i], preIds[i],  "Before the amp: changes how the guitar drives it");
        setUp (post[i], names[i], postIds[i], "After the amp: changes its finished tone");
    }

    matchBtn.setClickingTogglesState (true);
    matchBtn.setTooltip ("Makes the amp as loud as the guitar going in, so bypass compares tone and not volume. "
                         "Switch it on and play for four seconds. Output Level still works on top.");
    content.addAndMakeVisible (matchBtn);
    matchAtt = std::make_unique<BA> (processor.apvts, "match", matchBtn);

    const char* places[] = { "Off", "Before", "After", "Both" };
    const char* placeTips[] = { "No EQ", "EQ before the amp only", "EQ after the amp only", "EQ before and after the amp, each with its own knobs" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = placeBtns[(size_t) i];
        b.setButtonText (places[i]);
        b.setTooltip (placeTips[i]);
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 3 ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i] { placeAtt->setValueAsCompleteGesture ((float) i); };
        content.addAndMakeVisible (b);
    }

    addAndMakeVisible (content);
    setResizable (true, true);
    placeAtt = std::make_unique<juce::ParameterAttachment> (*processor.apvts.getParameter ("eqplace"),
                                                            [this] (float v) { showPlace (juce::roundToInt (v)); });
    placeAtt->sendInitialUpdate();

    processor.addChangeListener (this);
    refreshInfo();
    updateSections();
    startTimerHz (25);
}

NamFxEditor::~NamFxEditor()
{
    stopTimer();
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void NamFxEditor::setUp (Knob& k, const char* name, const char* id, const juce::String& tip)
{
    k.slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 20);
    k.slider.setColour (juce::Slider::textBoxTextColourId, ink);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setTooltip (tip);
    k.slider.setTitle (processor.apvts.getParameter (id)->getName (64));
    content.addAndMakeVisible (k.slider);
    k.name.setText (name, juce::dontSendNotification);
    k.name.setJustificationType (juce::Justification::centred);
    content.addAndMakeVisible (k.name);
    k.att = std::make_unique<SA> (processor.apvts, id, k.slider);
    k.slider.setTextValueSuffix (" dB");
    k.slider.setDoubleClickReturnValue (true, 0.0);
}

void NamFxEditor::showPlace (int p)
{
    place = p;
    for (int i = 0; i < 4; ++i) placeBtns[(size_t) i].setToggleState (i == p, juce::dontSendNotification);
    updateSections();
}

void NamFxEditor::updateSections()
{
    const bool levels = ! processor.levelsFolded, eq = ! processor.eqFolded && place != NamFxProcessor::eqOff;
    levelsHeader.folded = processor.levelsFolded;
    eqHeader.folded = processor.eqFolded;
    for (auto* k : { &inKnob, &outKnob }) { k->slider.setVisible (levels); k->name.setVisible (levels); }
    matchBtn.setVisible (levels);
    for (auto& k : pre)  { const bool v = eq && (place & NamFxProcessor::eqBefore) != 0; k.slider.setVisible (v); k.name.setVisible (v); }
    for (auto& k : post) { const bool v = eq && (place & NamFxProcessor::eqAfter) != 0;  k.slider.setVisible (v); k.name.setVisible (v); }

    const int h = titleH + dialH + gap + headerH + (levels ? levelsH : 0) + gap + headerH + (eq ? eqH : 0) + margin;
    if (h != baseH)
    {
        baseH = h;
        const float scale = getWidth() > 0 ? (float) getWidth() / (float) baseW : 1.0f;
        if (onPanelResized) onPanelResized();
        else
        {
            getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
            setResizeLimits (baseW / 2, baseH / 2, baseW * 3, baseH * 3);
            setSize (juce::roundToInt ((float) baseW * scale), juce::roundToInt ((float) baseH * scale));
        }
    }
    layoutContent();
    repaint();
}

void NamFxEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshInfo(); updateSections(); }

void NamFxEditor::timerCallback()
{
    auto follow = [] (float& level, float peak)
    {
        const float db = juce::Decibels::gainToDecibels (peak, floorDb);
        level = db > level ? db : juce::jmax (db, level - 2.5f);
        return db;
    };
    const float in = follow (inLevel, processor.inPeak.exchange (0.0f));
    follow (outLevel, processor.outPeak.exchange (0.0f));
    if (in >= inHold || --holdTicks <= 0) { inHold = in; holdTicks = 38; }          // 1.5 seconds

    matchBtn.setButtonText (processor.isMatching() && matchBtn.getToggleState() ? "Play a little..." : "Match Level");
    repaint();
}

void NamFxEditor::refreshInfo()
{
    const auto st = processor.getStatus();
    info.setText (st.isNotEmpty() ? st : processor.hasModel() ? processor.getModelName() : juce::String ("No capture loaded"),
                  juce::dontSendNotification);
    info.setColour (juce::Label::textColourId, st.isNotEmpty() ? juce::Colour (0xffa3231a) : ink);
    clearBtn.setEnabled (processor.hasModel());
}

void NamFxEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a NAM capture", processor.getLastFolder(), "*.nam");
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

    g.setGradientFill (juce::ColourGradient (lacquer.brighter (0.08f), 0.0f, 0.0f, lacquerDark, 0.0f, (float) baseH, false));
    g.fillRect (0, 0, baseW, baseH + 1);

    // the name, with stepped brass bars out to both edges
    g.setFont (look.fonts.title (34.0f));
    g.setColour (cream);
    const juce::Rectangle<int> title (0, 8, baseW, 44);
    g.drawText ("NAM Input", title, juce::Justification::centred);
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (brass.withAlpha (1.0f - 0.22f * (float) i));
        const float y = 23.0f + 7.0f * (float) i, len = 236.0f - 34.0f * (float) i;
        g.fillRect ((float) margin, y, len, 2.6f);
        g.fillRect ((float) (baseW - margin) - len, y, len, 2.6f);
    }

    auto plate = [&] (juce::Rectangle<int> r, float corner)
    {
        const auto f = r.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (f.translated (0, 2), corner);
        g.setGradientFill (juce::ColourGradient (cream, 0, f.getY(), creamDark, 0, f.getBottom(), false));
        g.fillRoundedRectangle (f, corner);
        g.setColour (brassDark);
        g.drawRoundedRectangle (f.reduced (0.8f), corner, 1.6f);
        g.setColour (brass);
        g.drawRoundedRectangle (f.reduced (3.6f), corner * 0.8f, 1.0f);
    };
    plate (dial, 12.0f);

    const bool levels = ! processor.levelsFolded, eq = ! processor.eqFolded;
    if (levels)
    {
        plate (levelsPanel, 8.0f);
        auto meter = [&] (juce::Rectangle<int> r, float db)
        {
            auto x = [&] (float d) { return (float) r.getX() + (float) r.getWidth() * juce::jlimit (0.0f, 1.0f, (d - floorDb) / (topDb - floorDb)); };
            g.setColour (ink);
            g.fillRoundedRectangle (r.toFloat().expanded (3.0f), 4.0f);
            const float lit = x (db);
            for (float px = (float) r.getX(); px < (float) r.getRight() - 2.0f; px += 5.0f)
            {
                const float d = floorDb + (px - (float) r.getX()) / (float) r.getWidth() * (topDb - floorDb);
                const auto c = d >= -1.0f ? red : d >= -9.0f ? amber : green;
                g.setColour (px < lit && db > floorDb ? c : c.withAlpha (0.16f));
                g.fillRect (px, (float) r.getY(), 3.4f, (float) r.getHeight());
            }
            g.setColour (ink);
            g.setFont (look.fonts.text (13.0f));
            for (int d : { -48, -36, -24, -12, 0 })
                g.drawText (juce::String (d), juce::Rectangle<float> (30.0f, 14.0f).withCentre ({ x ((float) d), (float) r.getBottom() + 12.0f }), juce::Justification::centred);
        };
        meter (inMeter, inLevel);
        meter (outMeter, outLevel);
        g.setFont (look.fonts.text (16.0f));
        g.drawText ("Into the amp", inMeter.translated (0, -26), juce::Justification::centred);
        g.drawText ("Out of the amp", outMeter.translated (0, -26), juce::Justification::centred);
    }

    auto eqPlate = [&] (juce::Rectangle<int> r, const char* t)
    {
        plate (r, 8.0f);
        g.setColour (lacquer);
        g.setFont (look.fonts.title (16.0f));
        g.drawText (t, r.withHeight (28).translated (0, 5), juce::Justification::centred);
    };
    if (eq && (place & NamFxProcessor::eqBefore) != 0) eqPlate (prePanel, "Before the Amp");
    if (eq && (place & NamFxProcessor::eqAfter) != 0)  eqPlate (postPanel, "After the Amp");
}

// The input light sits in the section's title bar, so it shows with the section folded too.
void NamFxEditor::paintOverChildren (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    const bool playing = inHold > -50.0f;
    const bool hot = inHold >= NamFxProcessor::kHotDb, quiet = inHold < NamFxProcessor::kQuietDb;
    const auto colour = ! playing ? brassDark.darker (0.5f) : hot ? red : quiet ? amber : green;
    const auto jewel = lampArea.withTrimmedLeft (lampArea.getWidth() - 20).withSizeKeepingCentre (18, 18).toFloat();
    if (playing)
    {
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.55f), jewel.getCentreX(), jewel.getCentreY(),
                                                 colour.withAlpha (0.0f), jewel.getCentreX() + 20.0f, jewel.getCentreY(), true));
        g.fillEllipse (jewel.expanded (9.0f));
    }
    g.setColour (brass);
    g.fillEllipse (jewel);
    g.setGradientFill (juce::ColourGradient (colour.brighter (0.7f), jewel.getX() + 6.0f, jewel.getY() + 5.0f, colour.darker (0.25f), jewel.getRight(), jewel.getBottom(), true));
    g.fillEllipse (jewel.reduced (2.5f));
    g.setColour (cream);
    g.setFont (look.fonts.text (16.0f));
    g.drawText (! playing ? "Input light" : hot ? "Too hot: turn Input Gain down" : quiet ? "Quiet: turn Input Gain up" : "Input just right",
                lampArea.withTrimmedRight (30), juce::Justification::centredRight);
}

void NamFxEditor::resized() { layoutContent(); }

void NamFxEditor::layoutContent()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    content.setBounds (0, 0, baseW, baseH);

    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (margin, 0);
    area.removeFromTop (titleH);
    dial = area.removeFromTop (dialH);
    {
        auto r = dial.reduced (18, 10);
        auto buttons = r.removeFromRight (222).withSizeKeepingCentre (222, 32);
        clearBtn.setBounds (buttons.removeFromRight (74));
        buttons.removeFromRight (8);
        loadBtn.setBounds (buttons);
        r.removeFromRight (10);
        info.setBounds (r.removeFromTop (32));
        hint.setBounds (r);
    }
    area.removeFromTop (gap);

    auto head = area.removeFromTop (headerH);
    levelsHeader.setBounds (head);
    lampArea = head.reduced (12, 0).removeFromRight (320);
    levelsPanel = processor.levelsFolded ? juce::Rectangle<int>() : area.removeFromTop (levelsH).withTrimmedTop (4);
    auto placeKnob = [] (Knob& k, juce::Rectangle<int> r)
    {
        k.name.setBounds (r.removeFromTop (20));
        k.slider.setBounds (r);
    };
    if (! levelsPanel.isEmpty())
    {
        auto r = levelsPanel.reduced (16, 10);
        placeKnob (inKnob, r.removeFromLeft (104));
        placeKnob (outKnob, r.removeFromRight (104));
        auto mid = r.reduced (16, 0);
        matchBtn.setBounds (mid.removeFromBottom (32).withSizeKeepingCentre (150, 30));
        auto left = mid.removeFromLeft (mid.getWidth() / 2 - 12), right = mid.withTrimmedLeft (24);
        inMeter  = left.withTrimmedTop (32).withHeight (18);
        outMeter = right.withTrimmedTop (32).withHeight (18);
    }
    area.removeFromTop (gap);

    head = area.removeFromTop (headerH);
    eqHeader.setBounds (head);
    auto sw = head.reduced (6, 4).removeFromRight (296);
    for (auto& b : placeBtns) b.setBounds (sw.removeFromLeft (74));

    auto eq = area.removeFromTop (eqH).withTrimmedTop (4);
    if (place == NamFxProcessor::eqBoth) { prePanel = eq.removeFromLeft ((eq.getWidth() - gap) / 2); postPanel = eq.withTrimmedLeft (gap); }
    else prePanel = postPanel = eq;
    for (auto* set : { &pre, &post })
    {
        auto r = (set == &pre ? prePanel : postPanel).withTrimmedTop (30).withTrimmedBottom (8);
        r = r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 20, 480), r.getHeight());
        const int w = r.getWidth() / 3;
        for (auto& k : *set) placeKnob (k, r.removeFromLeft (w));
    }
}
