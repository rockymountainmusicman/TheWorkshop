#pragma once

#include "PlayerProcessor.h"
#include "PlayerHost.h"
#include "effects/nam/PluginEditor.h"

// NAM Input's own panel, with the player's name and the small size of an A2 file.
class CapturePanel final : public NamFxEditor
{
public:
    explicit CapturePanel (PlayerProcessor& p) : NamFxEditor (p), player (p) {}

private:
    juce::String title() const override { return "NAM Player"; }
    juce::String hint() const override
    {
        const auto& h = PlayerHost::get();
        const double rate = h.status != nullptr ? h.status().rate : 0.0;
        if (rate > 0 && std::abs (rate - 48000.0) > 1.0)
            return "Your interface runs at " + juce::String (rate / 1000.0, 1) + " kHz. Set it to 48 kHz in Audio settings for the true tone.";
        return player.hasModel() ? "Drop another .nam file here any time." : "Drop a .nam file here, or press Load a capture.";
    }
    bool offersSmall() const override { return true; }
    bool hasSmall() const override    { return player.hasSmall(); }

    float get (int id) const override
    {
        if (id == version && player.isPlayingSmall()) return player.hasSmall() ? (float) small : (float) full;
        return NamFxEditor::get (id);
    }
    void set (int id, float v) override
    {
        if (id == version)
        {
            player.setPlayingSmall (juce::roundToInt (v) == small);
            if (player.isPlayingSmall()) v = (float) full;
        }
        NamFxEditor::set (id, v);
    }
    juce::String versionNote() const override
    {
        if (player.isPlayingSmall() && player.hasSmall()) return "Playing the small size from the capture file.";
        return NamFxEditor::versionNote().replace (" Press Full before you render.", "");
    }

    PlayerProcessor& player;
};

// ---------------------------------------------------------------------------------------------------------------------
// The strip under it: guitar socket, mute, the captures in the same folder, and the interface.
class PlayerStrip final : public juce::Component, private juce::Timer
{
public:
    static constexpr int baseW = NamFace::baseW, baseH = 112;

    explicit PlayerStrip (PlayerProcessor& p) : player (p)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (content);

        const char* sockets[] = { "1", "2", "Both" };
        const char* tips[] = { "The guitar is in the interface's first input", "The guitar is in the interface's second input", "Mix the first two inputs together" };
        for (int i = 0; i < 3; ++i)
        {
            auto& b = in[(size_t) i];
            b.setButtonText (sockets[i]); b.setTooltip (tips[i]);
            b.setTitle (juce::String ("Guitar in ") + sockets[i]);
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
            b.onClick = [this, i] { player.guitarIn = i; refresh(); };
            content.addAndMakeVisible (b);
        }
        previous.setTooltip ("The capture before this one in the same folder");
        next.setTooltip ("The capture after this one in the same folder");
        previous.onClick = [this] { step (-1); };
        next.onClick     = [this] { step (1); };
        bypass.setTooltip ("Hear the guitar without the capture. Turn Match Level on to compare them equally loud.");
        bypass.onClick = [this] { player.bypassed = ! player.bypassed.load(); refresh(); };
        mute.setTooltip ("Silence. The meters still show the guitar.");
        mute.onClick = [this] { player.muted = ! player.muted.load(); refresh(); };
        for (auto* b : { &previous, &next, &bypass, &mute }) content.addAndMakeVisible (b);

        for (auto* l : { &place, &status, &socketName })
        {
            l->setColour (juce::Label::textColourId, namlook::cream);
            l->setMinimumHorizontalScale (0.7f);
            content.addAndMakeVisible (l);
        }
        socketName.setText ("Guitar in", juce::dontSendNotification);
        place.setJustificationType (juce::Justification::centred);
        refresh();
        startTimerHz (4);
    }
    ~PlayerStrip() override { stopTimer(); setLookAndFeel (nullptr); }

    void step (int by)
    {
        const auto all = player.neighbours();
        const int at = all.indexOf (player.getAssetFile());
        if (all.size() < 2) return;
        const auto f = all[((at < 0 ? 0 : at + by) + all.size()) % all.size()];
        juce::String error;
        wrong = player.loadModel (f, error) ? juce::String() : f.getFileName() + ": " + error;
        listed = juce::File();
        refresh();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace namlook;
        g.fillAll (lacquerDark);
        g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
        const auto r = juce::Rectangle<float> (18, 0, baseW - 36, baseH - 16);
        g.setColour (lacquerDark.darker (0.25f)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (brass); g.drawRoundedRectangle (r.reduced (0.7f), 5.0f, 1.4f);
        g.setColour (brassDark); g.fillRect (r.getX() + 12, 53.0f, r.getWidth() - 24, 1.0f);
    }

    void resized() override
    {
        content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
        content.setBounds (0, 0, baseW, baseH);
        auto r = juce::Rectangle<int> (18, 0, baseW - 36, baseH - 16).reduced (12, 0);
        auto top = r.removeFromTop (53).withSizeKeepingCentre (r.getWidth(), 32);
        socketName.setBounds (top.removeFromLeft (76));
        for (auto& b : in) b.setBounds (top.removeFromLeft (52));
        mute.setBounds (top.removeFromRight (92));
        top.removeFromRight (8);
        bypass.setBounds (top.removeFromRight (100));
        top.removeFromLeft (16); top.removeFromRight (16);
        previous.setBounds (top.removeFromLeft (84));
        next.setBounds (top.removeFromRight (64));
        place.setBounds (top);
        status.setBounds (r);
    }

private:
    void timerCallback() override { refresh(); }

    void refresh()
    {
        const auto now = player.getAssetFile();
        if (now != listed || ++ticks % 20 == 0)                  // look in the folder now and then: new captures arrive
        {
            if (now != listed && listed != juce::File()) wrong = {};
            listed = now;
            const auto all = player.neighbours();
            const int at = all.indexOf (now);
            place.setText (at < 0 ? juce::String ("No folder yet") : juce::String (at + 1) + " of " + juce::String (all.size()), juce::dontSendNotification);
            previous.setEnabled (all.size() > 1); next.setEnabled (all.size() > 1);
        }
        for (int i = 0; i < 3; ++i) in[(size_t) i].setToggleState (player.guitarIn.load() == i, juce::dontSendNotification);
        bypass.setToggleState (player.bypassed.load(), juce::dontSendNotification);
        bypass.setButtonText (player.bypassed ? "Bypassed" : "Bypass");
        mute.setToggleState (player.muted.load(), juce::dontSendNotification);
        mute.setButtonText (player.muted ? "Muted" : "Mute");
        if (const auto t = statusText(); t != status.getText()) status.setText (t, juce::dontSendNotification);
    }

    juce::String statusText() const
    {
        if (wrong.isNotEmpty()) return wrong;
        const auto& h = PlayerHost::get();
        const auto s = h.status != nullptr ? h.status() : PlayerHost::Status();
        if (s.waitingFor.isNotEmpty()) return s.waitingFor + " isn't connected. Plug it in and it starts by itself.";
        if (s.device.isEmpty()) return "No audio interface is running. Plug one in, or press Audio settings.";
        if (player.muted) return "Muted. Press Muted to hear your guitar.";
        if (s.news.isNotEmpty()) return s.news;
        const juce::String dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
        return s.device + dot + juce::String (s.rate / 1000.0, std::fmod (s.rate, 1000.0) > 0 ? 1 : 0) + " kHz" + dot + juce::String (s.block) + " samples"
             + dot + juce::String (s.delayMs, 1) + " ms delay" + dot + "Processor " + juce::String (juce::roundToInt (s.load * 100.0)) + "%";
    }

    NamLook look;                                                // must stay the first member
    PlayerProcessor& player;
    juce::Component content;
    std::array<juce::TextButton, 3> in;
    juce::TextButton previous { "Previous" }, next { "Next" }, bypass { "Bypass" }, mute { "Mute" };
    juce::Label place, status, socketName;
    juce::File listed;
    juce::String wrong;
    int ticks = 0;
};

// ---------------------------------------------------------------------------------------------------------------------
class PlayerEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PlayerEditor (PlayerProcessor& p) : AudioProcessorEditor (&p), panel (p), strip (p)
    {
        setResizable (true, true);
        panel.setResizable (false, false);
        panel.onPanelResized = [this] { fit(); };
        addAndMakeVisible (panel);
        addAndMakeVisible (strip);
        panel.toBack(); strip.toBack();                          // under the window's resize corner
        fit();
    }

    void resized() override
    {
        const int h = juce::roundToInt ((float) getWidth() * PlayerStrip::baseH / (float) PlayerStrip::baseW);
        panel.setBounds (getLocalBounds().withTrimmedBottom (h));
        strip.setBounds (getLocalBounds().withTop (getHeight() - h));
    }

private:
    void fit()                                                   // a section was folded away or opened
    {
        const int w = NamFace::baseW, h = panel.panelHeight() + PlayerStrip::baseH;
        const float scale = getWidth() > 0 ? (float) getWidth() / (float) w : 1.0f;
        getConstrainer()->setFixedAspectRatio ((double) w / (double) h);
        setResizeLimits (w / 2, h / 2, w * 3, h * 3);
        setSize (juce::roundToInt ((float) w * scale), juce::roundToInt ((float) h * scale));
        resized();
    }

    CapturePanel panel;
    PlayerStrip strip;
};
