#pragma once

// NAM Input's panel. The Workshop's effect and Modular DAW's NAM insert show this same one: each tells it about its knobs
// through NamControls.
#include "Look.h"
#include "dsp/Baxandall.h"
#include <array>
#include <functional>
#include <memory>

struct NamControls
{
    enum Id { inGain, outGain, place, preBass, preMid, preTreble, postBass, postMid, postTreble, match, levelsFolded, eqFolded, version };
    enum EqPlace { eqOff, eqBefore, eqAfter, eqBoth };          // what "place" holds
    enum Version { full, light, coded, small };                  // what "version" holds
    // How strong the guitar is where it enters the amp model. Captures are made with a test signal that peaks near full
    // scale, so above that the model is guessing, and far below it the amp hardly works.
    static constexpr float kQuietDb = -24.0f, kHotDb = -1.0f;

    virtual ~NamControls() = default;
    virtual float get (int id) const = 0;
    virtual void set (int id, float) = 0;
    virtual void begin (int) {}                                  // a drag starts and ends (for a host's automation)
    virtual void end (int) {}

    virtual juce::String title() const { return "NAM Input"; }
    virtual juce::String captureName() const = 0;                // empty: none loaded
    virtual juce::String problem() const { return {}; }          // shown instead of the name
    virtual juce::String hint() const = 0;
    virtual void choose() = 0;                                   // the Load button: ask for a file and load it
    virtual void load (const juce::File&) = 0;                   // a file dropped on the panel
    virtual bool canClear() const { return false; }
    virtual void clear() {}
    virtual bool hasMatch() const { return false; }              // Match Level is there
    virtual bool isMatching() const { return false; }            // and still listening
    virtual bool hasVersions() const { return false; }           // light copies of the capture (LightNam.h)
    virtual bool offersSmall() const { return false; }           // a button for the small size inside an A2 file too
    virtual bool hasSmall() const { return false; }              // and this file has one
    virtual juce::String versionNote() const { return {}; }      // which one plays, or how far the study is
    virtual float takeInPeak() = 0;                              // the loudest since the last call
    virtual float takeOutPeak() = 0;
};

class NamFace : public juce::Component,
                public juce::FileDragAndDropTarget,
                private juce::Timer
{
public:
    static constexpr int baseW = 800;
    explicit NamFace (NamControls&, float scale = 1.0f, std::function<void()> heightChanged = {});
    ~NamFace() override { stopTimer(); setLookAndFeel (nullptr); }

    int height() const { return baseH; }                         // at baseW wide; it changes when a section folds

    void refresh();                                              // the capture's name, and every knob from its value
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override { layoutContent(); }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    struct Knob { juce::Slider slider; juce::Label name; int id = 0; };

    // The title bar of a section. A click folds the section away or opens it.
    struct Header : juce::Button
    {
        Header (const juce::String& t, const NamLook& l) : juce::Button (t), look (l) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        const NamLook& look;
        bool folded = false;
    };

    void timerCallback() override;
    void setUp (Knob&, const char* name, const juce::String& title, int id, double range, const juce::String& tip);
    void setOnce (int id, float v) { controls.begin (id); controls.set (id, v); controls.end (id); }
    bool folded (int id) const { return controls.get (id) > 0.5f; }
    void updateSections();           // what is folded or not in use, and the panel height that leaves
    void layoutContent();
    template <typename F> void eachKnob (F&& f) { f (inKnob); f (outKnob); for (auto& k : pre) f (k); for (auto& k : post) f (k); }

    NamLook look;                    // must stay the first member
    NamControls& controls;
    std::function<void()> onHeight;  // set: the owner sizes the panel; not set: it sizes itself
    float startScale;

    juce::Component content;
    int baseH = 0;
    juce::Rectangle<int> dial, versionBar, levelsPanel, prePanel, postPanel, inMeter, outMeter, lampArea;
    juce::TextButton loadBtn { "Load a capture" }, clearBtn { "Clear" }, matchBtn { "Match Level" };
    juce::Label info, hint;
    Header levelsHeader { "Levels", look }, eqHeader { "Baxandall EQ", look };
    std::array<juce::TextButton, 4> placeBtns;
    std::array<juce::TextButton, 4> versionBtns;                 // by NamControls::Version
    juce::Label versionNote;
    Knob inKnob, outKnob;
    std::array<Knob, 3> pre, post;
    int place = NamControls::eqBoth;

    float inLevel = -60.0f, outLevel = -60.0f;
    float inHold = -60.0f;           // the loudest recent peak: what the input light goes by
    int holdTicks = 0;

    static constexpr int margin = 18, headerH = 32, gap = 10, titleH = 62, dialH = 78, versionH = 42, levelsH = 146, eqH = 158;
    static constexpr float floorDb = -60.0f, topDb = 6.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamFace)
};

// ---------------------------------------------------------------------------------------------------------------------
inline void NamFace::Header::paintButton (juce::Graphics& g, bool over, bool)
{
    using namespace namlook;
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

inline NamFace::NamFace (NamControls& c, float scale, std::function<void()> heightChanged)
    : controls (c), onHeight (std::move (heightChanged)), startScale (scale)
{
    setLookAndFeel (&look);

    content.addAndMakeVisible (loadBtn);
    content.addChildComponent (clearBtn);
    loadBtn.onClick = [this] { controls.choose(); };
    clearBtn.onClick = [this] { controls.clear(); };
    loadBtn.setTooltip ("Load a Neural Amp Modeler capture. You can also drop a .nam file on the window.");
    clearBtn.setTooltip ("Take the capture out. The sound then passes through unchanged.");

    info.getProperties().set ("big", true);
    info.setMinimumHorizontalScale (0.6f);
    content.addAndMakeVisible (info);
    hint.setText (controls.hint(), juce::dontSendNotification);
    hint.setMinimumHorizontalScale (0.7f);
    content.addAndMakeVisible (hint);

    for (auto* h : { &levelsHeader, &eqHeader }) content.addAndMakeVisible (h);
    levelsHeader.setTooltip ("Click to fold this section away, or to open it");
    eqHeader.setTooltip ("Click to fold this section away, or to open it. Folding does not switch the EQ off.");
    levelsHeader.onClick = [this] { controls.set (NamControls::levelsFolded, folded (NamControls::levelsFolded) ? 0.0f : 1.0f); updateSections(); };
    eqHeader.onClick     = [this] { controls.set (NamControls::eqFolded, folded (NamControls::eqFolded) ? 0.0f : 1.0f); updateSections(); };

    setUp (inKnob,  "Input Gain",   "Input Gain",   NamControls::inGain,  24, "How hard the guitar hits the amp. Aim for a green light.");
    setUp (outKnob, "Output Level", "Output Level", NamControls::outGain, 24, "How loud the amp comes out");
    const char* names[] = { "Bass", "Middle", "Treble" };
    for (int i = 0; i < 3; ++i)
    {
        setUp (pre[(size_t) i],  names[i], juce::String ("Before: ") + names[i], NamControls::preBass + i,  baxandall::kMaxDb, "Before the amp: changes how the guitar drives it");
        setUp (post[(size_t) i], names[i], juce::String ("After: ") + names[i],  NamControls::postBass + i, baxandall::kMaxDb, "After the amp: changes its finished tone");
    }

    matchBtn.setClickingTogglesState (true);
    matchBtn.setTooltip ("Makes the amp as loud as the guitar going in, so bypass compares tone and not volume. "
                         "Switch it on and play for four seconds. Output Level still works on top.");
    matchBtn.onClick = [this] { setOnce (NamControls::match, matchBtn.getToggleState() ? 1.0f : 0.0f); };
    content.addChildComponent (matchBtn);

    const char* places[] = { "Off", "Before", "After", "Both" };
    const char* placeTips[] = { "No EQ", "EQ before the amp only", "EQ after the amp only", "EQ before and after the amp, each with its own knobs" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = placeBtns[(size_t) i];
        b.setButtonText (places[i]);
        b.setTooltip (placeTips[i]);
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 3 ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i] { setOnce (NamControls::place, (float) i); refresh(); };
        content.addAndMakeVisible (b);
    }

    const char* versionNames[] = { "Full", "Light", "Coded", "Small" };
    const char* versionTips[] = { "The capture itself. The most work for the processor.",
                                  "A close copy in our own light code. The first time, the capture is studied for a few minutes while you play on.",
                                  "A smaller copy in our own code, for the least processor. Best with clean amps, light crunch and pedals.",
                                  "The small size that came inside the capture file. It plays right away." };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = versionBtns[(size_t) i];
        b.setButtonText (versionNames[i]);
        b.setTooltip (versionTips[i]);
        b.setConnectedEdges ((i != NamControls::full ? juce::Button::ConnectedOnLeft : 0) | (i != NamControls::coded ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i] { setOnce (NamControls::version, (float) i); refresh(); };
        content.addChildComponent (b);
        b.setVisible (controls.hasVersions() && (i != NamControls::small || controls.offersSmall()));
    }
    versionNote.setColour (juce::Label::textColourId, namlook::cream);
    versionNote.setMinimumHorizontalScale (0.7f);
    content.addChildComponent (versionNote);
    versionNote.setVisible (controls.hasVersions());

    addAndMakeVisible (content);
    refresh();
    startTimerHz (25);
}

inline void NamFace::setUp (Knob& k, const char* name, const juce::String& title, int id, double range, const juce::String& tip)
{
    k.id = id;
    auto& s = k.slider;
    s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 20);
    s.setColour (juce::Slider::textBoxTextColourId, namlook::ink);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setTooltip (tip);
    s.setTitle (title);
    s.setRange (-range, range, 0.1);
    s.setNumDecimalPlacesToDisplay (1);
    s.setTextValueSuffix (" dB");
    s.setDoubleClickReturnValue (true, 0.0);
    s.setValue (controls.get (id), juce::dontSendNotification);
    s.onDragStart   = [this, id] { controls.begin (id); };
    s.onDragEnd     = [this, id] { controls.end (id); };
    s.onValueChange = [this, id, &s] { controls.set (id, (float) s.getValue()); };
    content.addAndMakeVisible (s);
    k.name.setText (name, juce::dontSendNotification);
    k.name.setJustificationType (juce::Justification::centred);
    content.addAndMakeVisible (k.name);
}

inline void NamFace::refresh()
{
    const auto wrong = controls.problem(), name = controls.captureName();
    const auto text = wrong.isNotEmpty() ? wrong : name.isNotEmpty() ? name : juce::String ("No capture loaded");
    if (info.getText() != text) info.setText (text, juce::dontSendNotification);
    info.setColour (juce::Label::textColourId, wrong.isNotEmpty() ? juce::Colour (0xffa3231a) : namlook::ink);
    if (const auto t = controls.hint(); hint.getText() != t) hint.setText (t, juce::dontSendNotification);
    clearBtn.setVisible (controls.canClear());
    clearBtn.setEnabled (name.isNotEmpty());

    eachKnob ([this] (Knob& k) { if (! k.slider.isMouseButtonDown()) k.slider.setValue (controls.get (k.id), juce::dontSendNotification); });
    matchBtn.setToggleState (controls.get (NamControls::match) > 0.5f, juce::dontSendNotification);
    matchBtn.setButtonText (matchBtn.getToggleState() && controls.isMatching() ? "Play a little..." : "Match Level");

    if (controls.hasVersions())
    {
        const int v = juce::roundToInt (controls.get (NamControls::version));
        for (int i = 0; i < 4; ++i) versionBtns[(size_t) i].setToggleState (i == v, juce::dontSendNotification);
        if (controls.offersSmall())
        {
            versionBtns[NamControls::small].setVisible (true);
            versionBtns[NamControls::small].setEnabled (controls.hasSmall());
        }
        if (const auto t = controls.versionNote(); versionNote.getText() != t) versionNote.setText (t, juce::dontSendNotification);
    }

    const int now = juce::jlimit (0, 3, juce::roundToInt (controls.get (NamControls::place)));
    for (int i = 0; i < 4; ++i) placeBtns[(size_t) i].setToggleState (i == now, juce::dontSendNotification);
    if (now != place || baseH == 0 || levelsHeader.folded != folded (NamControls::levelsFolded) || eqHeader.folded != folded (NamControls::eqFolded))
    {
        place = now;
        updateSections();
    }
}

inline void NamFace::updateSections()
{
    const bool levels = ! folded (NamControls::levelsFolded), eq = ! folded (NamControls::eqFolded) && place != NamControls::eqOff;
    levelsHeader.folded = folded (NamControls::levelsFolded);
    eqHeader.folded = folded (NamControls::eqFolded);
    for (auto* k : { &inKnob, &outKnob }) { k->slider.setVisible (levels); k->name.setVisible (levels); }
    matchBtn.setVisible (levels && controls.hasMatch());
    for (auto& k : pre)  { const bool v = eq && (place & NamControls::eqBefore) != 0; k.slider.setVisible (v); k.name.setVisible (v); }
    for (auto& k : post) { const bool v = eq && (place & NamControls::eqAfter) != 0;  k.slider.setVisible (v); k.name.setVisible (v); }

    const int h = titleH + dialH + (controls.hasVersions() ? versionH : 0) + gap + headerH + (levels ? levelsH : 0) + gap + headerH + (eq ? eqH : 0) + margin;
    if (h != baseH)
    {
        const float scale = getWidth() > 0 ? (float) getWidth() / (float) baseW : startScale;
        baseH = h;
        if (onHeight) onHeight();
        else setSize (juce::roundToInt ((float) baseW * scale), juce::roundToInt ((float) baseH * scale));
    }
    layoutContent();
    repaint();
}

inline void NamFace::timerCallback()
{
    auto follow = [] (float& level, float peak)
    {
        const float db = juce::Decibels::gainToDecibels (peak, floorDb);
        level = db > level ? db : juce::jmax (db, level - 2.5f);
        return db;
    };
    const float in = follow (inLevel, controls.takeInPeak());
    follow (outLevel, controls.takeOutPeak());
    if (in >= inHold || --holdTicks <= 0) { inHold = in; holdTicks = 38; }          // 1.5 seconds
    refresh();
    repaint();
}

inline bool NamFace::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".nam")) return true;
    return false;
}

inline void NamFace::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".nam")) { controls.load (juce::File (f)); break; }
}

inline void NamFace::paint (juce::Graphics& g)
{
    using namespace namlook;
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    g.setGradientFill (juce::ColourGradient (lacquer.brighter (0.08f), 0.0f, 0.0f, lacquerDark, 0.0f, (float) baseH, false));
    g.fillRect (0, 0, baseW, baseH + 1);

    // the name, with stepped brass bars out to both edges
    g.setFont (look.fonts.title (34.0f));
    g.setColour (cream);
    const juce::Rectangle<int> title (0, 8, baseW, 44);
    g.drawText (controls.title(), title, juce::Justification::centred);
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

    if (! versionBar.isEmpty())
    {
        g.setColour (lacquerDark);
        g.fillRoundedRectangle (versionBar.toFloat(), 5.0f);
        g.setColour (brass);
        g.drawRoundedRectangle (versionBar.toFloat().reduced (0.7f), 5.0f, 1.4f);
    }

    const bool levels = ! folded (NamControls::levelsFolded), eq = ! folded (NamControls::eqFolded);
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
    if (eq && (place & NamControls::eqBefore) != 0) eqPlate (prePanel, "Before the Amp");
    if (eq && (place & NamControls::eqAfter) != 0)  eqPlate (postPanel, "After the Amp");
}

// The input light sits in the section's title bar, so it shows with the section folded too.
inline void NamFace::paintOverChildren (juce::Graphics& g)
{
    using namespace namlook;
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    const bool playing = inHold > -50.0f;
    const bool hot = inHold >= NamControls::kHotDb, quiet = inHold < NamControls::kQuietDb;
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

inline void NamFace::layoutContent()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    content.setBounds (0, 0, baseW, baseH);

    auto area = juce::Rectangle<int> (0, 0, baseW, baseH).reduced (margin, 0);
    area.removeFromTop (titleH);
    dial = area.removeFromTop (dialH);
    {
        auto r = dial.reduced (18, 10);
        auto buttons = r.removeFromRight (222).withSizeKeepingCentre (222, 32);
        if (controls.canClear()) { clearBtn.setBounds (buttons.removeFromRight (74)); buttons.removeFromRight (8); }
        else buttons.removeFromLeft (60);
        loadBtn.setBounds (buttons);
        r.removeFromRight (10);
        info.setBounds (r.removeFromTop (32));
        hint.setBounds (r);
    }
    if (controls.hasVersions())
    {
        versionBar = area.removeFromTop (versionH).withTrimmedTop (gap);
        auto r = versionBar.reduced (6, 3);
        const bool four = controls.offersSmall();
        auto sw = r.removeFromRight (four ? 296 : 222);
        for (int i : { NamControls::full, NamControls::small, NamControls::light, NamControls::coded })
            if (four || i != NamControls::small) versionBtns[(size_t) i].setBounds (sw.removeFromLeft (74));
        versionNote.setBounds (r.withTrimmedLeft (4));
    }
    area.removeFromTop (gap);

    auto head = area.removeFromTop (headerH);
    levelsHeader.setBounds (head);
    lampArea = head.reduced (12, 0).removeFromRight (320);
    levelsPanel = folded (NamControls::levelsFolded) ? juce::Rectangle<int>() : area.removeFromTop (levelsH).withTrimmedTop (4);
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
    if (place == NamControls::eqBoth) { prePanel = eq.removeFromLeft ((eq.getWidth() - gap) / 2); postPanel = eq.withTrimmedLeft (gap); }
    else prePanel = postPanel = eq;
    for (auto* set : { &pre, &post })
    {
        auto r = (set == &pre ? prePanel : postPanel).withTrimmedTop (30).withTrimmedBottom (8);
        r = r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 20, 480), r.getHeight());
        const int w = r.getWidth() / 3;
        for (auto& k : *set) placeKnob (k, r.removeFromLeft (w));
    }
}
