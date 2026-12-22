#include "PluginEditor.h"

SandPlateEditor::SandPlateEditor (SandPlateProcessor& p) : AudioProcessorEditor (p), proc (p), view (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (view);
    presets = std::make_unique<ufx::PresetBar> (proc, "Sand Plate", SandPlateProcessor::factoryNames(), [this] (int i) { proc.applyFactory (i); });
    addAndMakeVisible (*presets);

    for (int k = 0; k < 2; ++k)
    {
        const auto c = k ? look::iron : look::copper;
        setup (speed[k], k ? "r_speed" : "l_speed", "Speed", "How many times a second this horn travels round its path", c);
        setup (division[k], k ? "r_div" : "l_div", "Length", "How long one trip lasts, in the song's tempo", c);
        sync[k].setButtonText ("Tempo sync"); sync[k].setClickingTogglesState (true); sync[k].setTooltip ("Lock this horn to the song's tempo and position"); addAndMakeVisible (sync[k]);
        syncA[k] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, k ? "r_sync" : "l_sync", sync[k]);
    }
    setup (travel, "travel", "Travel", "How far the horns move over the plate", look::spark);
    setup (depth, "depth", "Depth", "How much a horn hears of the plate's pattern: 0 % is an even sound, 100 % goes silent over a still line", look::spark);
    setup (ring, "ring", "Ring", "How long the metal rings after each sound", look::spark);
    setup (height, "height", "Horn height", "Raise the horns: fine patterns fade and the room comes in", look::spark);
    setup (wheel, "wheel", "Hidden wheel", "SpaceWheel's slow drift under the effect, small enough to feel more than hear", look::spark);
    setup (mix, "mix", "Mix", "Dry to wet", look::spark);
    setup (output, "output", "Output", "Output level", look::spark);

    inputL.setText ("Input", juce::dontSendNotification); inputL.setJustificationType (juce::Justification::centred); addAndMakeVisible (inputL);
    input.addItemList ({ "Stereo", "Mono" }, 1); input.setTooltip ("Stereo: each horn hears its own side. Mono: both horns hear the two sides added together"); addAndMakeVisible (input);
    inputA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "input", input);

    flat.setClickingTogglesState (true); flat.setTooltip ("Draw the plate from above without 3D graphics, for computers where the 3D view is slow or blank"); addAndMakeVisible (flat);
    flat.onClick = [this] { view.setFlat (flat.getToggleState()); proc.apvts.state.setProperty ("flatView", flat.getToggleState(), nullptr); };
    view.onFallback = [this] { flat.setToggleState (true, juce::dontSendNotification); };
    centre.setTooltip ("Turn the view back to where it started"); centre.onClick = [this] { view.resetCamera(); }; addAndMakeVisible (centre);
    if (proc.apvts.state.getProperty ("flatView", false)) { flat.setToggleState (true, juce::dontSendNotification); view.setFlat (true); }

    startTimerHz (10); timerCallback();
    const int open = juce::jlimit (baseW * 7 / 10, baseW * 2, (int) proc.apvts.state.getProperty ("width", baseW));      // read before the limits below resize the window
    setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH); setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2);
    setSize (open, juce::roundToInt ((float) open * (float) baseH / (float) baseW));
}

SandPlateEditor::~SandPlateEditor() { setLookAndFeel (nullptr); }

void SandPlateEditor::setup (Knob& k, const char* id, const char* name, const char* tip, juce::Colour c)
{
    k.s.setColour (juce::Slider::rotarySliderFillColourId, c); k.s.setTooltip (tip); k.s.setTitle (name);
    k.l.setText (name, juce::dontSendNotification); k.l.setJustificationType (juce::Justification::centred);
    k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
    if (auto* q = proc.apvts.getParameter (id)) k.s.setDoubleClickReturnValue (true, q->convertFrom0to1 (q->getDefaultValue()));
    addAndMakeVisible (k.s); addAndMakeVisible (k.l);
}

void SandPlateEditor::timerCallback()
{
    for (int k = 0; k < 2; ++k)
    {
        const bool on = sync[k].getToggleState();
        speed[k].s.setVisible (! on); speed[k].l.setVisible (! on); division[k].s.setVisible (on); division[k].l.setVisible (on);
    }
}

void SandPlateEditor::place (Knob& k, juce::Rectangle<int> r)
{
    k.l.setBounds (r.removeFromTop (px (20))); k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, px (90), px (20)); k.s.setBounds (r);
}

void SandPlateEditor::resized()
{
    scale = (float) getWidth() / (float) baseW; lnf.scale = scale;
    proc.apvts.state.setProperty ("width", getWidth(), nullptr);
    auto r = getLocalBounds(); auto head = r.removeFromTop (px (64));
    presets->setBounds (head.removeFromRight (px (470)).reduced (px (16), px (17)));
    auto panel = r.removeFromRight (px (372)); auto foot = r.removeFromBottom (px (42)); view.setBounds (r);
    centre.setBounds (foot.removeFromRight (px (106)).reduced (px (5), px (6))); flat.setBounds (foot.removeFromRight (px (100)).reduced (px (5), px (6)));

    panel = panel.reduced (px (14), 0); auto horns = panel.removeFromTop (px (206)); const int hw = horns.getWidth() / 2;
    for (int k = 0; k < 2; ++k)
    {
        auto c = horns.removeFromLeft (hw); c.removeFromTop (px (38)); auto b = c.removeFromBottom (px (38)).reduced (px (26), px (4)); sync[k].setBounds (b); place (speed[k], c); place (division[k], c);
    }
    auto row = [&] (std::initializer_list<Knob*> ks, juce::Rectangle<int> q) { const int w = panel.getWidth() / 3; for (auto* k : ks) place (*k, q.removeFromLeft (w)); return q; };
    const int gap = px (12), rh = (panel.getHeight() - gap * 3) / 3;
    panel.removeFromTop (gap); row ({ &travel, &depth, &ring }, panel.removeFromTop (rh)); panel.removeFromTop (gap); row ({ &height, &wheel }, panel.withHeight (rh));
    auto third = panel.removeFromTop (rh).removeFromRight (panel.getWidth() / 3); inputL.setBounds (third.removeFromTop (px (20))); input.setBounds (third.withSizeKeepingCentre (third.getWidth() - px (10), px (30)));
    panel.removeFromTop (gap); row ({ &mix, &output }, panel.withHeight (rh));
}

void SandPlateEditor::paint (juce::Graphics& g)
{
    g.fillAll (look::mist); const float w = 1.5f * scale; const auto vb = view.getBounds();
    auto side = getLocalBounds().withTrimmedTop (vb.getY()).withTrimmedLeft (vb.getRight()); g.setColour (look::pale); g.fillRect (side); g.fillRect (0, vb.getBottom(), vb.getWidth(), getHeight() - vb.getBottom());
    g.setColour (look::ink); g.setFont (look::serif (38.0f * scale)); g.drawSingleLineText ("Sand Plate", px (18), px (43));
    const int after = px (18) + juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "Sand Plate")) + px (16);
    g.setFont (look::sans (16.0f * scale)); g.drawSingleLineText ("Tremolo and phase that travel", after, px (43));
    g.setFont (look::sans (15.0f * scale)); g.drawText ("Drag a horn over the plate. Drag anywhere else to look around.", px (16), vb.getBottom(), vb.getWidth() - px (230), getHeight() - vb.getBottom(), juce::Justification::centredLeft);
    g.fillRect (0.0f, (float) vb.getY() - w, (float) getWidth(), w); g.fillRect ((float) vb.getRight(), (float) vb.getY(), w, (float) getHeight()); g.fillRect (0.0f, (float) vb.getBottom(), (float) vb.getWidth(), w);
    g.fillRect ((float) side.getX(), (float) (vb.getY() + px (208)), (float) side.getWidth(), 1.0f * scale);
    g.setFont (look::serif (21.0f * scale)); const int hw = (side.getWidth() - px (28)) / 2;
    for (int k = 0; k < 2; ++k) g.drawText (k ? "Right horn" : "Left horn", side.getX() + px (14) + k * hw, vb.getY() + px (6), hw, px (32), juce::Justification::centred);
}
