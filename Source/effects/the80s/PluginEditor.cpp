#include "PluginEditor.h"

namespace
{
    const juce::Colour red { 0xffe8433a };
    const juce::Colour panel { 0xff26282c };

    juce::String fit16 (juce::String s) { return s.length() > 16 ? s.substring (0, 16) : s.paddedRight (' ', 16); }
}

//==============================================================================
void E80Lcd::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0d0f0c));
    g.fillRoundedRectangle (b, 4.0f);
    auto glass = b.reduced (6.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9ccf3c), glass.getX(), glass.getY(), juce::Colour (0xff7fb22a), glass.getX(), glass.getBottom(), false));
    g.fillRoundedRectangle (glass, 3.0f);

    // faint unlit character cells, then the text
    const float cw = (glass.getWidth() - 12.0f) / 16.0f, ch = (glass.getHeight() - 10.0f) / 2.0f;
    g.setColour (juce::Colours::black.withAlpha (0.06f));
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 16; ++c)
            g.fillRect (glass.getX() + 6.0f + c * cw + 1.0f, glass.getY() + 5.0f + r * ch + 2.0f, cw - 2.0f, ch - 4.0f);
    g.setColour (juce::Colour (0xff10200a));
    // the font must fit one cell: otherwise JUCE draws "..." in place of a character that is too wide
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), juce::jmin (ch * 0.72f, cw * 1.3f), juce::Font::bold));
    const juce::String lines[2] = { fit16 (l1), fit16 (l2) };
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 16; ++c)
            g.drawText (juce::String::charToString (lines[r][c]),
                        juce::Rectangle<float> (glass.getX() + 6.0f + c * cw, glass.getY() + 5.0f + r * ch, cw, ch), juce::Justification::centred, false);
}

void E80Digits::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff120606));
    g.fillRoundedRectangle (b, 3.0f);
    // segments: a b c d e f g
    static const int segs[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    const int digitsShown[2] = { (number / 10) % 10, number % 10 };
    const float w = (b.getWidth() - 18.0f) / 2.0f, h = b.getHeight() - 14.0f, t = 4.0f;
    for (int d = 0; d < 2; ++d)
    {
        const float x = b.getX() + 7.0f + d * (w + 4.0f), y = b.getY() + 7.0f;
        const int m = segs[digitsShown[d]];
        const juce::Rectangle<float> r[7] = {
            { x + t, y, w - 2 * t, t }, { x + w - t, y + t, t, h / 2 - t }, { x + w - t, y + h / 2, t, h / 2 - t },
            { x + t, y + h - t, w - 2 * t, t }, { x, y + h / 2, t, h / 2 - t }, { x, y + t, t, h / 2 - t }, { x + t, y + h / 2 - t / 2, w - 2 * t, t } };
        for (int s = 0; s < 7; ++s)
        {
            const bool lit = (m >> s) & 1;
            g.setColour (lit && (phase || ! blinking) ? juce::Colour (0xffff3b2e) : juce::Colour (0xff3a1210));
            g.fillRoundedRectangle (r[s], 1.5f);
        }
    }
}

void E80Meter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    static const float marks[7] = { -30, -18, -12, -6, -3, -1, 0 };
    const float h = b.getHeight() / 7.0f;
    for (int i = 0; i < 7; ++i)
    {
        const bool lit = level >= marks[i] - 0.1f;
        const juce::Colour c = i == 6 ? juce::Colour (0xffff3b2e) : (i >= 4 ? juce::Colour (0xffffc23a) : juce::Colour (0xff4ce06a));
        g.setColour (lit ? c : c.withAlpha (0.15f));
        g.fillRoundedRectangle (b.getX(), b.getBottom() - (i + 1) * h + 2.0f, b.getWidth(), h - 4.0f, 2.0f);
    }
}

void E80Key::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto b = getLocalBounds().toFloat();
    if (led)
    {
        auto l = b.removeFromTop (10.0f).withSizeKeepingCentre (14.0f, 6.0f);
        g.setColour (ledOn ? red : red.withAlpha (0.18f));
        g.fillRoundedRectangle (l, 2.0f);
        b.removeFromTop (3.0f);
    }
    auto key = b.reduced (1.0f);
    g.setGradientFill (juce::ColourGradient (down ? juce::Colour (0xff3b3e44) : juce::Colour (0xff55585f), key.getX(), key.getY(),
                                             juce::Colour (0xff2a2c30), key.getX(), key.getBottom(), false));
    g.fillRoundedRectangle (key, 4.0f);
    g.setColour (over ? juce::Colours::white.withAlpha (0.5f) : juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (key, 4.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.setFont (juce::FontOptions (getButtonText().length() > 2 ? 11.0f : 20.0f, juce::Font::bold));
    g.drawText (getButtonText(), key, juce::Justification::centred);
}

//==============================================================================
The80sEditor::The80sEditor (The80sProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    pendingMemory = processor.currentMemory;

    for (auto* c : { (juce::Component*) &lcd, (juce::Component*) &digits, (juce::Component*) &meter }) content.addAndMakeVisible (*c);

    inputKnob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    inputKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    inputKnob.setTooltip ("Input level (the A/D clips at the top LED when Vintage is on)");
    inputAtt = std::make_unique<SA> (processor.apvts, "input", inputKnob);
    content.addAndMakeVisible (inputKnob);

    dataKnob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    dataKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    dataKnob.setRange (-1.0e6, 1.0e6, 1.0);
    dataKnob.setValue (0.0, juce::dontSendNotification);
    dataKnob.setMouseDragSensitivity (600);
    dataKnob.setTooltip ("Data: drag to change the value shown on the display");
    dataKnob.onValueChange = [this]
    {
        const double now = dataKnob.getValue();
        const int steps = (int) (now - lastDataKnob);
        if (steps == 0) return;
        lastDataKnob = now;
        for (int i = 0; i < std::abs (steps) && i < 50; ++i) dataStep (steps > 0 ? 1 : -1);
    };
    content.addAndMakeVisible (dataKnob);

    for (auto* k : { &paramKey, &upKey, &downKey, &balanceKey, &memUp, &memDown, &storeKey, &recallKey, &utilityKey, &triggerKey, &bypassKey })
        content.addAndMakeVisible (*k);
    upKey.setRepeatSpeed (400, 60);
    downKey.setRepeatSpeed (400, 60);
    memUp.setRepeatSpeed (400, 90);
    memDown.setRepeatSpeed (400, 90);

    paramKey.onClick = [this]
    {
        const int n = (int) processor.program().params.size();
        if (mode == Mode::parameter) selected = n > 0 ? (selected + 1) % n : 0;
        mode = Mode::parameter;
        updateLcd();
    };
    balanceKey.onClick = [this] { mode = mode == Mode::balance ? Mode::outLevel : Mode::balance; updateLcd(); };
    utilityKey.onClick = [this] { mode = Mode::utility; updateLcd(); };
    upKey.onClick = [this] { dataStep (1); };
    downKey.onClick = [this] { dataStep (-1); };
    memUp.onClick = [this] { pendingMemory = pendingMemory >= The80sProcessor::kLastMemory ? 1 : pendingMemory + 1; updateLcd(); };
    memDown.onClick = [this] { pendingMemory = pendingMemory <= 1 ? The80sProcessor::kLastMemory : pendingMemory - 1; updateLcd(); };
    recallKey.onClick = [this]
    {
        if (processor.memoryName (pendingMemory).isEmpty()) { message ("MEMORY " + juce::String (pendingMemory) + " EMPTY"); return; }
        processor.recall (pendingMemory);
        mode = Mode::parameter; selected = 0;
        updateLcd();
    };
    storeKey.onClick = [this]
    {
        if (pendingMemory < The80sProcessor::kFirstUser) { message ("STORE: 31 - 90"); return; }
        if (processor.store (pendingMemory)) message ("STORED IN " + juce::String (pendingMemory));
        rebuildRows();
    };
    triggerKey.onClick = [this] { processor.pressTrigger(); };
    bypassKey.onClick = [this]
    {
        if (auto* b = processor.apvts.getParameter ("bypass")) b->setValueNotifyingHost (b->getValue() > 0.5f ? 0.0f : 1.0f);
    };
    triggerKey.setTooltip ("Foot trigger: fires the gates, pans and delay vibrato, and plays the freeze");
    storeKey.setTooltip ("Stores the current settings in the memory shown (31 - 90)");
    recallKey.setTooltip ("Recalls the memory shown: 1 - 30 are the presets, 31 - 90 yours");

    // parameter list
    listTitle.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    listTitle.setColour (juce::Label::textColourId, red);
    content.addAndMakeVisible (listTitle);
    for (int i = 0; i < e80::kMaxParams; ++i)
    {
        auto& r = rows[(size_t) i];
        r.name.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        r.name.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        r.slider.setSliderStyle (juce::Slider::LinearHorizontal);
        r.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 96, 20);
        r.slider.textFromValueFunction = [this, i] (double v)
        {
            const auto& defs = processor.program().params;
            return i < (int) defs.size() ? juce::String (defs[(size_t) i].text (defs[(size_t) i].fromNorm (v))) : juce::String();
        };
        r.slider.onDragStart = [this, i] { mode = Mode::parameter; selected = i; };
        r.att = std::make_unique<SA> (processor.apvts, The80sProcessor::paramIds[i], r.slider);
        r.button.onClick = [this, i]
        {
            const auto& name = processor.program().params[(size_t) i].name;
            processor.pressAction (name == "RECORD" ? 1 : name == "OVER DUB" ? 2 : 3);
        };
        content.addChildComponent (r.name);
        content.addChildComponent (r.slider);
        content.addChildComponent (r.button);
    }
    auto setupPct = [this] (juce::Slider& s, juce::Label& l, const char* text)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
        s.setTextValueSuffix ("%");
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        l.setColour (juce::Label::textColourId, red);
        content.addAndMakeVisible (s);
        content.addAndMakeVisible (l);
    };
    setupPct (balanceS, balanceL, "BALANCE");
    setupPct (outS, outL, "OUT LVL");
    balAtt = std::make_unique<SA> (processor.apvts, "balance", balanceS);
    outAtt = std::make_unique<SA> (processor.apvts, "outlvl", outS);
    vintAtt = std::make_unique<BA> (processor.apvts, "vintage", vintageT);
    vintageT.setTooltip ("The original's converters: 31.25 kHz sampling, 16-bit words and 12 kHz filters. Off: the same programs at full quality");
    content.addAndMakeVisible (vintageT);

    memoryBox.setTextWhenNothingSelected ("Recall a memory...");
    memoryBox.onChange = [this]
    {
        const int m = memoryBox.getSelectedId();
        if (m <= 0) return;
        pendingMemory = m;
        processor.recall (m);
        mode = Mode::parameter; selected = 0;
        memoryBox.setSelectedId (0, juce::dontSendNotification);
        updateLcd();
    };
    content.addAndMakeVisible (memoryBox);

    presets = std::make_unique<ufx::PresetBar> (processor, "The80s");
    content.addAndMakeVisible (*presets);

    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW * 9 / 10, baseH * 9 / 10);
    rebuildRows();
    startTimerHz (20);
}

The80sEditor::~The80sEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void The80sEditor::rebuildRows()
{
    const auto& prog = processor.program();
    shownProgram = processor.programIndex();
    listTitle.setText (juce::String (shownProgram + 1) + "  " + prog.name + "   (" + prog.type + ")", juce::dontSendNotification);
    for (int i = 0; i < e80::kMaxParams; ++i)
    {
        auto& r = rows[(size_t) i];
        const bool used = i < (int) prog.params.size();
        const bool isAction = used && prog.params[(size_t) i].kind == e80::Kind::action;
        r.name.setVisible (used);
        r.slider.setVisible (used && ! isAction);
        r.button.setVisible (isAction);
        if (! used) continue;
        r.name.setText (prog.params[(size_t) i].name, juce::dontSendNotification);
        r.button.setButtonText (prog.params[(size_t) i].name);
        r.slider.updateText();
    }
    selected = juce::jlimit (0, juce::jmax (0, (int) prog.params.size() - 1), selected);

    memoryBox.clear (juce::dontSendNotification);
    for (int m = 1; m <= The80sProcessor::kLastMemory; ++m)
    {
        const auto name = processor.memoryName (m);
        if (name.isNotEmpty()) memoryBox.addItem ((m < 10 ? "0" : "") + juce::String (m) + (m >= The80sProcessor::kFirstUser ? "  (yours)  " : "  ") + name, m);
    }
    updateLcd();
}

void The80sEditor::dataStep (int dir)
{
    auto nudgePct = [this, dir] (const char* id)
    {
        if (auto* p = processor.apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (0.0f, 100.0f, p->convertFrom0to1 (p->getValue()) + (float) dir)));
    };
    switch (mode)
    {
        case Mode::balance:  nudgePct ("balance"); break;
        case Mode::outLevel: nudgePct ("outlvl"); break;
        case Mode::utility:
            if (auto* v = processor.apvts.getParameter ("vintage")) v->setValueNotifyingHost (dir > 0 ? 1.0f : 0.0f);
            break;
        case Mode::parameter:
        {
            const auto& defs = processor.program().params;
            if (! juce::isPositiveAndBelow (selected, (int) defs.size())) break;
            const auto& d = defs[(size_t) selected];
            if (d.kind == e80::Kind::action)
            {
                if (dir > 0) processor.pressAction (d.name == "RECORD" ? 1 : d.name == "OVER DUB" ? 2 : 3);
                break;
            }
            processor.setParamValue (selected, d.nudge (processor.paramValue (selected), dir));
            break;
        }
    }
    updateLcd();
}

void The80sEditor::updateLcd()
{
    const auto& prog = processor.program();
    juce::String top = prog.name, bottom;
    if (flashTicks > 0) bottom = flash;
    else
        switch (mode)
        {
            case Mode::balance:  bottom = "BALANCE=" + juce::String ((int) processor.getBalance()) + "%"; break;
            case Mode::outLevel: bottom = "OUT LVL=" + juce::String ((int) processor.getOutLevel()) + "%"; break;
            case Mode::utility:  bottom = juce::String ("VINTAGE=") + (processor.apvts.getRawParameterValue ("vintage")->load() > 0.5f ? "ON" : "OFF"); break;
            case Mode::parameter:
                if (juce::isPositiveAndBelow (selected, (int) prog.params.size()))
                {
                    const auto& d = prog.params[(size_t) selected];
                    bottom = d.kind == e80::Kind::action ? juce::String (d.name) + " (+)" : juce::String (d.name) + "=" + juce::String (d.text (processor.paramValue (selected)));
                }
                break;
        }
    if (prog.algo == e80::Algo::freezeA || prog.algo == e80::Algo::freezeB)
    {
        static const char* st[] = { "", "WAIT", "REC", "PLAY", "DUB" };
        const int s = juce::jlimit (0, 4, processor.freezeState());
        if (s > 0) top = juce::String (prog.name).paddedRight (' ', 12).substring (0, 12) + juce::String (st[s]).paddedLeft (' ', 4);
    }
    lcd.setLines (top, bottom);
    digits.set (pendingMemory, pendingMemory != processor.currentMemory);
    paramKey.ledOn = mode == Mode::parameter;
    balanceKey.ledOn = mode == Mode::balance || mode == Mode::outLevel;
    utilityKey.ledOn = mode == Mode::utility;
    bypassKey.ledOn = processor.apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    for (auto* k : { &paramKey, &balanceKey, &utilityKey, &bypassKey }) k->repaint();
}

void The80sEditor::timerCallback()
{
    meter.tick (processor.inputPeak.exchange (0.0f));
    static int blink = 0;
    if (++blink % 8 == 0) digits.tick();
    if (flashTicks > 0 && --flashTicks == 0) updateLcd();
    if (processor.programIndex() != shownProgram) rebuildRows();
    for (auto& r : rows) if (r.slider.isVisible()) r.slider.updateText();
    triggerKey.ledOn = processor.freezeState() >= 2;
    triggerKey.repaint();
    updateLcd();
}

void The80sEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff141518));
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    // the rack front
    auto rack = juce::Rectangle<float> (12.0f, 12.0f, (float) baseW - 24.0f, 196.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3c41), 0, rack.getY(), juce::Colour (0xff222327), 0, rack.getBottom(), false));
    g.fillRoundedRectangle (rack, 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (rack, 6.0f, 1.5f);
    for (float x : { rack.getX() + 14.0f, rack.getRight() - 24.0f })               // rack ears
    {
        g.setColour (juce::Colour (0xff17181b));
        g.fillRoundedRectangle (x, rack.getY() + 22.0f, 10.0f, 30.0f, 5.0f);
        g.fillRoundedRectangle (x, rack.getBottom() - 52.0f, 10.0f, 30.0f, 5.0f);
    }
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawText ("The80s", 52, 26, 160, 36, juce::Justification::centredLeft);
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("DIGITAL SOUND PROCESSOR", 52, 60, 200, 14, juce::Justification::centredLeft);
    g.setColour (red);
    g.fillRect (52.0f, 78.0f, 150.0f, 2.0f);

    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("INPUT", 58, 172, 60, 12, juce::Justification::centred);
    g.drawText ("MEMORY", 214, 172, 80, 12, juce::Justification::centred);
    g.drawText ("DATA", 688, 172, 60, 12, juce::Justification::centred);
    g.drawText ("MEMORY", 856, 30, 100, 12, juce::Justification::centred);

    g.setColour (panel);
    g.fillRoundedRectangle (juce::Rectangle<float> (12.0f, 222.0f, (float) baseW - 24.0f, (float) baseH - 234.0f), 8.0f);
}

void The80sEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    inputKnob.setBounds (58, 100, 60, 70);
    meter.setBounds (140, 96, 16, 80);
    digits.setBounds (214, 96, 80, 72);
    lcd.setBounds (310, 40, 360, 120);
    dataKnob.setBounds (688, 96, 60, 74);

    const int ky = 120, kw = 64, kh = 48;
    paramKey.setBounds (310, 168 - 6, 84, 36);
    downKey.setBounds (402, 168 - 6, 44, 36);
    upKey.setBounds (452, 168 - 6, 44, 36);
    balanceKey.setBounds (504, 168 - 6, 84, 36);
    utilityKey.setBounds (596, 168 - 6, 74, 36);
    memDown.setBounds (770, ky - 70, 44, 40);
    memUp.setBounds (820, ky - 70, 44, 40);
    recallKey.setBounds (870, ky - 70, kw, kh);
    storeKey.setBounds (940, ky - 70, kw, kh);
    triggerKey.setBounds (770, ky, kw, kh);
    bypassKey.setBounds (840, ky, kw, kh);
    memoryBox.setBounds (912, ky + 14, 170, 28);

    // parameter list
    auto area = juce::Rectangle<int> (28, 232, baseW - 56, baseH - 252);
    auto head = area.removeFromTop (28);
    vintageT.setBounds (head.removeFromRight (360));
    head.removeFromRight (16);
    presets->setBounds (head.removeFromRight (430));
    listTitle.setBounds (head);
    area.removeFromTop (6);
    auto right = area.removeFromRight (360);
    area.removeFromRight (24);
    const int rowH = 34;
    for (int i = 0; i < e80::kMaxParams; ++i)
    {
        auto line = (i < 5 ? area : right).withHeight (rowH).translated (0, (i < 5 ? i : i - 5) * rowH);
        auto& r = rows[(size_t) i];
        r.name.setBounds (line.removeFromLeft (130));
        r.slider.setBounds (line.reduced (0, 4));
        r.button.setBounds (line.reduced (0, 4).withWidth (160));
    }
    auto pct = right.withTrimmedTop (4 * rowH + 18);
    auto b1 = pct.removeFromTop (rowH); balanceL.setBounds (b1.removeFromLeft (100)); balanceS.setBounds (b1.reduced (0, 4));
    auto b2 = pct.removeFromTop (rowH); outL.setBounds (b2.removeFromLeft (100)); outS.setBounds (b2.reduced (0, 4));
}
