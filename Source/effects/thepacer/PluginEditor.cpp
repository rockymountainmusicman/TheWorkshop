#include "PluginEditor.h"

namespace
{
    const juce::Colour accent { 0xff4fd1c5 };
    const juce::Colour warm { 0xffffb454 };

    struct MachineInfo
    {
        const char* color; const char* character;     // what the two flavour knobs do here ("" = unused)
        std::vector<const char*> shapes;              // shape choices this machine reads (empty = none)
        const char* blurb;
    };

    const MachineInfo& info (int m)
    {
        static const MachineInfo t[pacer::kNumMachines] = {
            { "BEAM", "DOPPLER", {},
              "1958: a directional loudspeaker turning on a table between microphones. No pan pot: the beam sweeps past each mic, "
              "the cone's distance changes (Doppler) and the sound darkens as it turns away." },
            { "TREMOR", "INERTIA", {},
              "1951: a performer's hand moving in the air steers the sound. Each cycle the hand heads somewhere new, carried by the "
              "weight of an arm, front and back as well as side to side." },
            { "REAR CUE", "", { "Circle", "Figure 8", "Square", "Swing" },
              "1967: a joystick sends the sound around four speakers in the hall, folded here to stereo. Behind you is quieter and darker." },
            { "FEEDBACK", "PHASER", {},
              "1976: a stompbox with a ramp wave on one output and a triangle on the other, and a four-stage phaser in front." },
            { "LAMP", "MEMORY", { "Sine", "Triangle", "Square" },
              "The LFO lights a lamp facing two photocells. Lamps light fast and die slow, cells let go slower still: the pan leans and lurches." },
            { "SLEW", "", { "Sine", "Triangle", "Square", "Saw up", "Saw down", "Sample & hold", "Smooth random" },
              "1972: the modular way. An LFO and its inverse into two VCAs, seven shapes, and a slew to round the corners." },
            { "PUSH", "SWEEP", {},
              "1981: rack-mounted triggered panning. COUNTER hits over THRESHOLD send the sound gliding to the other side, where CLAMP holds it. "
              "Clamp off: an LFO pans and your playing pushes it." },
        };
        return t[juce::jlimit (0, pacer::kNumMachines - 1, m)];
    }
}

//==============================================================================
void PacerStage::push (float x, float z, float a, float h, int m)
{
    head = (head + 1) % trailLen;
    trail[(size_t) head] = { x, z };
    angle = a; hit = juce::jmax (h, hit * 0.8f); machine = m;
    repaint();
}

void PacerStage::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff07090b));
    g.fillRoundedRectangle (b, 8.0f);
    auto room = b.reduced (18.0f);
    const auto c = room.getCentre();
    const float rx = room.getWidth() * 0.42f, rz = room.getHeight() * 0.42f;

    // the room: rings and a grid, front at the top
    g.setColour (accent.withAlpha (0.08f));
    for (float k : { 0.33f, 0.66f, 1.0f }) g.drawEllipse (c.x - rx * k, c.y - rz * k, 2 * rx * k, 2 * rz * k, 1.0f);
    g.drawLine (c.x - rx, c.y, c.x + rx, c.y, 1.0f);
    g.drawLine (c.x, c.y - rz, c.x, c.y + rz, 1.0f);
    g.setColour (juce::Colours::grey.withAlpha (0.7f));
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("L", juce::Rectangle<float> (room.getX(), c.y - 8, 20, 16), juce::Justification::centredLeft);
    g.drawText ("R", juce::Rectangle<float> (room.getRight() - 20, c.y - 8, 20, 16), juce::Justification::centredRight);
    g.drawText ("FRONT", juce::Rectangle<float> (c.x - 40, room.getY() - 14, 80, 14), juce::Justification::centred);
    g.drawText ("BEHIND", juce::Rectangle<float> (c.x - 40, room.getBottom(), 80, 14), juce::Justification::centred);

    // speakers: a pair, or four for the joystick
    auto speaker = [&] (float sx, float sy)
    {
        g.setColour (juce::Colour (0xff2a2f36));
        g.fillRoundedRectangle (sx - 9, sy - 11, 18, 22, 3.0f);
        g.setColour (juce::Colour (0xff0b0d10));
        g.fillEllipse (sx - 6, sy - 6, 12, 12);
    };
    speaker (c.x - rx, c.y - rz * 0.55f);
    speaker (c.x + rx, c.y - rz * 0.55f);
    if (machine == pacer::joystick) { speaker (c.x - rx, c.y + rz * 0.75f); speaker (c.x + rx, c.y + rz * 0.75f); }

    // the listener
    g.setColour (juce::Colour (0xff9aa4ad));
    g.fillEllipse (c.x - 7, c.y - 7, 14, 14);
    g.fillEllipse (c.x - 11, c.y - 2, 4, 6);
    g.fillEllipse (c.x + 7, c.y - 2, 4, 6);

    auto toScreen = [&] (juce::Point<float> p) { return juce::Point<float> (c.x + p.x * rx, c.y + p.y * rz * 0.85f); };

    if (machine == pacer::rotation)
    {
        // the turning table and its beam
        const float tr = juce::jmin (rx, rz) * 0.55f;
        g.setColour (juce::Colour (0xff1a1f24));
        g.fillEllipse (c.x - tr, c.y - tr, 2 * tr, 2 * tr);
        g.setColour (accent.withAlpha (0.35f));
        g.drawEllipse (c.x - tr, c.y - tr, 2 * tr, 2 * tr, 1.5f);
        const juce::Point<float> dir (-std::sin (angle), -std::cos (angle));
        juce::Path beam;
        const float spread = 0.45f;
        beam.startNewSubPath (c);
        for (int k = 0; k <= 12; ++k)
        {
            const float a = angle + spread * ((float) k / 6.0f - 1.0f);
            beam.lineTo (c.x - std::sin (a) * rx * 1.05f, c.y - std::cos (a) * rz * 1.05f);
        }
        beam.closeSubPath();
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.45f), c, accent.withAlpha (0.0f), c + dir * rx, true));
        g.fillPath (beam);
        g.setColour (warm);
        g.fillRoundedRectangle (juce::Rectangle<float> (16, 10).withCentre (c + dir * tr * 0.6f), 2.0f);
        return;
    }

    // the trail, then the sound itself
    for (int k = 1; k < trailLen; ++k)
    {
        const int i0 = (head + k) % trailLen, i1 = (head + k + 1) % trailLen;
        const float a = (float) k / (float) trailLen;
        g.setColour (accent.withAlpha (0.55f * a * a));
        g.drawLine ({ toScreen (trail[(size_t) i0]), toScreen (trail[(size_t) i1]) }, 1.0f + 3.0f * a);
    }
    const auto p = toScreen (trail[(size_t) head]);
    const float r = 11.0f + 7.0f * hit;
    g.setColour (accent.withAlpha (0.18f));
    g.fillEllipse (p.x - r * 1.8f, p.y - r * 1.8f, r * 3.6f, r * 3.6f);
    g.setColour (hit > 0.3f ? warm : accent);
    g.fillEllipse (p.x - r * 0.5f, p.y - r * 0.5f, r, r);
}

//==============================================================================
ThePacerEditor::ThePacerEditor (ThePacerProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    content.addAndMakeVisible (stage);

    const auto& names = ThePacerProcessor::machineNames();
    for (int i = 0; i < pacer::kNumMachines; ++i)
    {
        auto& b = machineButtons[(size_t) i];
        b.setButtonText (names[i]);
        b.setClickingTogglesState (false);
        b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff15181c));
        b.setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.35f));
        b.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        b.onClick = [this, i]
        {
            if (auto* prm = processor.apvts.getParameter ("machine"))
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
        };
        content.addAndMakeVisible (b);
    }

    setupKnob (speed, "speed", "SPEED");
    setupKnob (depth, "depth", "DEPTH");
    setupKnob (color, "color", "COLOR");
    setupKnob (character, "character", "CHARACTER");
    setupKnob (symmetry, "symmetry", "SYMMETRY");
    setupKnob (offset, "offset", "OFFSET");
    setupKnob (dance, "dance", "DANCE");
    setupKnob (threshold, "threshold", "THRESHOLD");
    setupKnob (counter, "counter", "COUNTER");
    setupKnob (mix, "mix", "MIX");
    setupKnob (output, "output", "OUTPUT");
    dance.s.setTooltip ("The louder you play, the faster it moves (up to four times the speed)");
    symmetry.s.setTooltip ("Make one half of the cycle longer than the other (left-to-right against right-to-left)");
    threshold.s.setTooltip ("Level that counts as a hit: for the trigger pan, retrigger, and the hit light");

    setupToggle (sync, "sync");
    setupToggle (retrigger, "retrigger");
    setupToggle (reverse, "reverse");
    setupToggle (clamp, "clamp");
    setupToggle (bypass, "bypass");
    sync.setTooltip ("Lock the cycle to the host tempo and bar position");
    retrigger.setTooltip ("Each hit over THRESHOLD restarts the cycle");
    reverse.setTooltip ("Turn the other way / start from the other side");
    clamp.setTooltip ("Trigger pan: hold on one side until COUNTER hits, then sweep across");

    setupCombo (divisionBox, "division");
    setupCombo (shapeBox, "shape");
    setupCombo (lawBox, "panlaw");
    setupCombo (inputBox, "input");
    lawBox.setTooltip ("How much louder a hard-panned sound is than the centre: +3 dB is constant power");
    inputBox.setTooltip ("Mono sum: one source moves. Stereo balance: each side is turned up and down. Stereo rotate: the whole image turns.");
    for (auto* l : { &shapeL, &lawL, &inputL, &divisionL })
    {
        l->setColour (juce::Label::textColourId, juce::Colours::grey);
        l->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        l->setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (*l);
    }
    shapeL.setText ("SHAPE", juce::dontSendNotification);
    lawL.setText ("PAN LAW", juce::dontSendNotification);
    inputL.setText ("INPUT", juce::dontSendNotification);
    divisionL.setText ("DIVISION", juce::dontSendNotification);
    blurb.setColour (juce::Label::textColourId, juce::Colour (0xffb8c2cb));
    blurb.setFont (juce::FontOptions (12.5f));
    blurb.setJustificationType (juce::Justification::topLeft);
    content.addAndMakeVisible (blurb);

    {

        juce::StringArray factory;

        for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));

        presets = std::make_unique<ufx::PresetBar> (processor, "ThePacer", factory, [this] (int i) { processor.applyPreset (i); });

        content.addAndMakeVisible (*presets);

    }

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    timerCallback();
    startTimerHz (40);
}

ThePacerEditor::~ThePacerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ThePacerEditor::setupKnob (Knob& k, const char* id, const juce::String& title)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    content.addAndMakeVisible (k.s);
    k.l.setText (title, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    content.addAndMakeVisible (k.l);
    k.att = std::make_unique<SA> (processor.apvts, id, k.s);
}

void ThePacerEditor::setupToggle (juce::ToggleButton& t, const char* id)
{
    content.addAndMakeVisible (t);
    buttonAtts.push_back (std::make_unique<BA> (processor.apvts, id, t));
}

void ThePacerEditor::setupCombo (juce::ComboBox& b, const char* id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id))) b.addItemList (p->choices, 1);
    content.addAndMakeVisible (b);
    comboAtts.push_back (std::make_unique<CA> (processor.apvts, id, b));
}

void ThePacerEditor::machineChanged (int m)
{
    shownMachine = m;
    for (int i = 0; i < pacer::kNumMachines; ++i) machineButtons[(size_t) i].setToggleState (i == m, juce::dontSendNotification);
    const auto& mi = info (m);
    auto label = [] (Knob& k, const char* text)
    {
        const bool used = text[0] != 0;
        k.l.setText (used ? juce::String (text) : juce::String ("-"), juce::dontSendNotification);
        k.s.setEnabled (used);
        k.s.setAlpha (used ? 1.0f : 0.35f);
    };
    label (color, mi.color);
    label (character, mi.character);

    // the shape list shows this machine's own names; choices it does not read are greyed out
    const int numShapes = shapeBox.getNumItems();
    for (int i = 0; i < numShapes; ++i)
    {
        const bool used = i < (int) mi.shapes.size();
        shapeBox.changeItemText (i + 1, used ? juce::String (mi.shapes[(size_t) i]) : juce::String ("-"));
        shapeBox.setItemEnabled (i + 1, used);
    }
    shapeBox.setEnabled (! mi.shapes.empty());
    shapeBox.setAlpha (mi.shapes.empty() ? 0.35f : 1.0f);
    if (! mi.shapes.empty() && shapeBox.getSelectedItemIndex() >= (int) mi.shapes.size())
        if (auto* prm = processor.apvts.getParameter ("shape")) prm->setValueNotifyingHost (prm->convertTo0to1 (0.0f));
    shapeBox.setSelectedId (shapeBox.getSelectedId(), juce::dontSendNotification);   // refresh the shown name

    const bool trig = m == pacer::trigger;
    for (auto* c : { (juce::Component*) &counter.s, (juce::Component*) &clamp })
    {
        c->setEnabled (trig);
        c->setAlpha (trig ? 1.0f : 0.35f);
    }
    blurb.setText (mi.blurb, juce::dontSendNotification);
    repaint();
}

void ThePacerEditor::timerCallback()
{
    const int m = (int) processor.apvts.getRawParameterValue ("machine")->load();
    if (m != shownMachine) machineChanged (m);
    const auto& t = processor.telemetry();
    stage.push (t.x.load(), t.z.load(), t.angle.load(), t.hit.load(), m);
    const bool synced = processor.apvts.getRawParameterValue ("sync")->load() > 0.5f;
    speed.s.setEnabled (! synced);  speed.s.setAlpha (synced ? 0.35f : 1.0f);
    divisionBox.setEnabled (synced); divisionBox.setAlpha (synced ? 1.0f : 0.35f);
    processor.level.store (0.0f);
}

void ThePacerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0b0d10));
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    auto face = juce::Rectangle<float> (10.0f, 10.0f, (float) baseW - 20.0f, (float) baseH - 20.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1e23), 0, face.getY(), juce::Colour (0xff0f1215), 0, face.getBottom(), false));
    g.fillRoundedRectangle (face, 10.0f);
    g.setColour (accent.withAlpha (0.3f));
    g.drawRoundedRectangle (face.reduced (0.5f), 10.0f, 1.2f);

    g.setColour (accent);
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawText ("ThePacer", 30, 18, 200, 40, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawFittedText ("for every machine that ever made sound dance across a room", 190, 18, baseW - 515 - 190, 40, juce::Justification::centredLeft, 2, 1.0f);

    auto section = [&] (juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (juce::Colour (0x0cffffff));
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (accent.withAlpha (0.22f));
        g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.0f);
        g.setColour (accent);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (t, r.removeFromTop (24).reduced (12, 0), juce::Justification::centredLeft);
    };
    section (machineArea, "MACHINE");
    section (motionArea, "MOTION");
    section (triggerArea, "HITS");
    section (outArea, "OUTPUT");
}

void ThePacerEditor::resized()
{
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    presets->setBounds (baseW - 410, 24, 380, 28);
    bypass.setBounds (baseW - 505, 24, 90, 28);

    machineArea = { 24, 66, 210, 300 };
    {
        auto r = machineArea.reduced (10).withTrimmedTop (20);
        for (auto& b : machineButtons) { b.setBounds (r.removeFromTop (34).reduced (0, 2)); }
    }
    stageArea = { 246, 66, 440, 300 };
    stage.setBounds (stageArea);
    blurb.setBounds (stageArea.getRight() + 12, 66, baseW - 24 - stageArea.getRight() - 12, 110);

    auto place = [] (Knob& k, juce::Rectangle<int> r) { k.l.setBounds (r.removeFromTop (16)); k.s.setBounds (r); };

    // shape / sync column on the right of the stage
    {
        auto r = juce::Rectangle<int> (stageArea.getRight() + 12, 180, baseW - 24 - stageArea.getRight() - 12, 186);
        shapeL.setBounds (r.removeFromTop (16));
        shapeBox.setBounds (r.removeFromTop (26).reduced (10, 0));
        r.removeFromTop (8);
        auto row = r.removeFromTop (26);
        sync.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (6, 0));
        reverse.setBounds (row.reduced (6, 0));
        r.removeFromTop (6);
        divisionL.setBounds (r.removeFromTop (16));
        divisionBox.setBounds (r.removeFromTop (26).reduced (10, 0));
        r.removeFromTop (6);
        auto labels = r.removeFromTop (16), row2 = r.removeFromTop (26);
        const int half = row2.getWidth() / 2;
        lawL.setBounds (labels.removeFromLeft (half));
        inputL.setBounds (labels);
        lawBox.setBounds (row2.removeFromLeft (half).reduced (6, 0));
        inputBox.setBounds (row2.reduced (6, 0));
    }

    auto bottom = juce::Rectangle<int> (24, 380, baseW - 48, baseH - 404);
    motionArea = bottom.removeFromLeft (560); bottom.removeFromLeft (12);
    triggerArea = bottom.removeFromLeft (190); bottom.removeFromLeft (12);
    outArea = bottom;
    {
        auto r = motionArea.reduced (8).withTrimmedTop (20);
        const int w = r.getWidth() / 7;
        for (auto* k : { &speed, &depth, &color, &character, &symmetry, &offset, &dance })
            place (*k, r.removeFromLeft (w).withTrimmedBottom (40));
    }
    {
        auto r = triggerArea.reduced (8).withTrimmedTop (20);
        auto knobs = r.removeFromTop (r.getHeight() - 40);
        place (threshold, knobs.removeFromLeft (knobs.getWidth() / 2));
        place (counter, knobs);
        auto row = r.removeFromTop (26);
        clamp.setBounds (row.removeFromLeft (row.getWidth() / 2 - 4));
        retrigger.setBounds (row);
    }
    {
        auto r = outArea.reduced (8).withTrimmedTop (20).withTrimmedBottom (40);
        place (mix, r.removeFromLeft (r.getWidth() / 2));
        place (output, r);
    }
}
