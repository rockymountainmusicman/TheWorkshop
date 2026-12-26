#include "PluginEditor.h"
#include "KingArt.h"

namespace
{
    const juce::Colour ink { 0xff2a1440 }, cream { 0xffefe3c4 }, gold { 0xffe0ae45 }, lilac { 0xffa884c4 };

    // where the channel cards are in the panel picture
    juce::Rectangle<int> card (int i) { return { i == 0 ? 22 : 602, 66, 276, 446 }; }

    void tenScale (juce::Slider& sl)
    {
        sl.textFromValueFunction = [] (double v) { return juce::String (v * 10.0, 1); };
        sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 10.0; };
        sl.updateText();
    }
}

// ------------------------------------------------------------------ look
KingLook::KingLook()
    : print::Look ({ ink, cream, cream, gold },
                   juce::Typeface::createSystemTypefaceFor (KingArt::RyeRegular_ttf, KingArt::RyeRegular_ttfSize),
                   juce::Typeface::createSystemTypefaceFor (KingArt::BarlowCondensedSemiBold_ttf, KingArt::BarlowCondensedSemiBold_ttfSize))
{
    markOn = gold;
    markOff = lilac.withAlpha (0.55f);
}

// a crown seen from above: eight points round a domed cap
void KingLook::drawKnob (juce::Graphics& g, print::P c, float r, float angle)
{
    juce::Path body;
    const int points = 8;
    for (int i = 0; i < points * 2; ++i)
    {
        const auto pt = print::turned (c, angle + juce::MathConstants<float>::pi * (float) i / (float) points, i % 2 == 0 ? r * 0.97f : r * 0.80f);
        if (i == 0) body.startNewSubPath (pt); else body.lineTo (pt);
    }
    body.closeSubPath();
    const juce::PathStrokeType round (r * 0.10f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    g.setColour (juce::Colour (0xff1c0b2e));
    const auto drop = juce::AffineTransform::translation (r * 0.06f, r * 0.10f);
    g.fillPath (body, drop);
    g.strokePath (body, round, drop);
    g.setColour (ink);   g.strokePath (body, juce::PathStrokeType (r * 0.16f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (gold);  g.fillPath (body);
    g.setColour (ink);   print::hatchRound (g, body, c, r, std::max (2.0f, r * 0.085f));

    const float cap = r * 0.66f;
    juce::Path dome;
    dome.addEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f);
    g.setColour (cream); g.fillPath (dome);
    g.setColour (ink);   print::hatchRound (g, dome, { c.x + cap * 0.35f, c.y + cap * 0.35f }, cap, std::max (2.0f, r * 0.08f));
    g.strokePath (dome, juce::PathStrokeType (std::max (1.6f, r * 0.055f)));

    juce::Path pointer;
    pointer.startNewSubPath (print::turned (c, angle, r * 0.10f));
    pointer.lineTo (print::turned (c, angle, r * 0.90f));
    g.setColour (ink);   g.strokePath (pointer, juce::PathStrokeType (std::max (4.5f, r * 0.20f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (cream); g.strokePath (pointer, juce::PathStrokeType (std::max (1.8f, r * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ------------------------------------------------------------------ editor
TheKingEditor::TheKingEditor (TheKingProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      panel (juce::ImageCache::getFromMemory (KingArt::panel_jpg, KingArt::panel_jpgSize))
{
    setLookAndFeel (&look);
    setOpaque (true);

    addAndMakeVisible (content);      // first, so every control gets the look as it is made
    setupStrip (strips[0], 1);
    setupStrip (strips[1], 2);

    setupKnob (inTrim,  inTrimL,  "Input trim",  "Input trim");
    setupKnob (outTrim, outTrimL, "Output trim", "Output trim");
    for (auto* sl : { &inTrim, &outTrim })
    {
        sl->setTextValueSuffix (" dB");
        sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
    }
    for (auto* lb : { &inTrimL, &outTrimL })
        lb->setJustificationType (juce::Justification::centredRight);
    aInTrim  = std::make_unique<SA> (processor.apvts, "intrim",  inTrim);
    aOutTrim = std::make_unique<SA> (processor.apvts, "outtrim", outTrim);

    for (auto& st : strips)
        for (auto* sl : { &st.gain, &st.tone, &st.pres, &st.vol })
            tenScale (*sl);
    for (int i = 0; i < 2; ++i)
    {
        strips[i].vol.textFromValueFunction = [this, i] (double v) { return processor.volumeText (i, v); };
        strips[i].vol.updateText();
    }
    startTimerHz (5);

    juce::StringArray factory;
    for (int i = 0; i < processor.getNumPresets(); ++i)
        factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "The Unicycle", factory, [this] (int i) { processor.applyPreset (i); });
    content.addAndMakeVisible (*presets);

    setResizable (true, true);
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
}

// The plugin still reports "The King" to the DAW, because some DAWs look a saved plugin up by that name. The app's window
// shows the new name.
void TheKingEditor::parentHierarchyChanged()
{
    // only in this plugin's own app: The Workshop has this editor in its window too
    auto* app = juce::JUCEApplicationBase::getInstance();
    if (app != nullptr && app->getApplicationName() == "The King")
        if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
            window->setName ("The Unicycle");
}

// An old song can be louder than 10: its value box says by how much.
void TheKingEditor::timerCallback()
{
    for (int i = 0; i < 2; ++i)
        if (const float k = processor.getKeptDb (i); k != shownKept[i])
        {
            shownKept[i] = k;
            strips[i].vol.updateText();
        }
}

TheKingEditor::~TheKingEditor()
{
    setLookAndFeel (nullptr);
}

void TheKingEditor::setupKnob (juce::Slider& sl, juce::Label& lb, const juce::String& name, const juce::String& title)
{
    content.addAndMakeVisible (sl);   // first, so the value box gets the look
    sl.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    sl.setNumDecimalPlacesToDisplay (1);
    sl.setTitle (title);

    lb.setText (name, juce::dontSendNotification);
    lb.setFont (look.labelFont (18.0f));
    lb.setJustificationType (juce::Justification::centred);
    lb.setInterceptsMouseClicks (false, false);
    content.addAndMakeVisible (lb);
}

void TheKingEditor::setupStrip (Strip& s, int ch)
{
    const auto n = juce::String (ch);
    const auto title = "Channel " + n + " ";
    auto& apvts = processor.apvts;

    s.active.setTitle (title + "on");
    content.addAndMakeVisible (s.active);
    s.aActive = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "active" + n, s.active);

    s.clip.addItemList ({ "Off", "Soft (1 diode)", "Hard (2 diodes)", "Asymmetric (1 + 2)" }, 1);
    s.clip.setTitle (title + "clipping");
    content.addAndMakeVisible (s.clip);
    s.aClip = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, "clip" + n, s.clip);

    setupKnob (s.gain, s.gainL, "Gain",     title + "gain");
    setupKnob (s.tone, s.toneL, "Tone",     title + "tone");
    setupKnob (s.pres, s.presL, "Presence", title + "presence");
    setupKnob (s.vol,  s.volL,  "Volume",   title + "volume");

    s.aGain = std::make_unique<SA> (apvts, "gain" + n, s.gain);
    s.aTone = std::make_unique<SA> (apvts, "tone" + n, s.tone);
    s.aPres = std::make_unique<SA> (apvts, "pres" + n, s.pres);
    s.aVol  = std::make_unique<SA> (apvts, "vol"  + n, s.vol);
}

void TheKingEditor::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (panel, getLocalBounds().toFloat());
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setFont (look.titleFont (38.0f));
    g.setColour (ink);
    g.drawText ("The Unicycle", 27, 13, 300, 46, juce::Justification::centredLeft);
    g.setColour (cream);
    g.drawText ("The Unicycle", 25, 11, 300, 46, juce::Justification::centredLeft);

    // each channel of the plugin works on one side of a stereo track
    const char* titles[] { "Channel 1", "Channel 2" };
    const char* sides[]  { "Left", "Right" };
    for (int i = 0; i < 2; ++i)
    {
        const auto r = card (i).reduced (18, 0);
        g.setColour (gold);
        g.setFont (look.titleFont (22.0f));
        g.drawText (titles[i], r.withY (80).withHeight (28), juce::Justification::centredLeft);
        g.setColour (cream);
        g.setFont (look.labelFont (18.0f));
        g.drawText ("Clipping", r.withY (438).withHeight (22), juce::Justification::centredLeft);
        g.drawText (sides[i], r.withY (106).withHeight (20), juce::Justification::centredLeft);
    }
}

void TheKingEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, baseW, baseH);
    layout();
}

void TheKingEditor::layout()
{
    presets->setBounds (438, 20, 440, 30);

    for (int i = 0; i < 2; ++i)
    {
        auto& s = strips[i];
        const auto r = card (i);
        s.active.setBounds (r.getRight() - 82, 82, 68, 30);

        juce::Slider* sl[] { &s.gain, &s.tone, &s.pres, &s.vol };
        juce::Label*  lb[] { &s.gainL, &s.toneL, &s.presL, &s.volL };
        for (int k = 0; k < 4; ++k)
        {
            const juce::Rectangle<int> cell (r.getX() + 12 + (k % 2) * 126, 132 + (k / 2) * 152, 126, 150);
            lb[k]->setBounds (cell.withHeight (22));
            sl[k]->setBounds (cell.withTrimmedTop (22));
        }
        s.clip.setBounds (r.getX() + 18, 464, r.getWidth() - 36, 30);
    }

    inTrimL.setBounds  (22, 536, 84, 24);
    inTrim.setBounds   (108, 520, 118, 56);
    outTrimL.setBounds (262, 536, 92, 24);
    outTrim.setBounds  (356, 520, 118, 56);
}
