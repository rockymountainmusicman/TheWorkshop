#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../raq/RaqFonts.h"

// NAM Input's look: a 1930s table radio. Oxblood lacquer, brass trim, a cream dial and Bakelite knobs.
namespace namlook
{
    const juce::Colour lacquer { 0xff571b1e }, lacquerDark { 0xff351013 }, brass { 0xffc9a04e }, brassDark { 0xff7d5d22 },
                       cream { 0xfff3e6c8 }, creamDark { 0xffd9c69c }, ink { 0xff22150f }, bakelite { 0xff2a1a14 },
                       green { 0xff7ed957 }, amber { 0xfff0a830 }, red { 0xffe5412d };

    struct Fonts
    {
        Fonts()
            : limelight (juce::Typeface::createSystemTypefaceFor (raq::fontdata::limelight, sizeof (raq::fontdata::limelight))),
              barlow (juce::Typeface::createSystemTypefaceFor (raq::fontdata::barlow, sizeof (raq::fontdata::barlow))) {}
        juce::Typeface::Ptr limelight, barlow;
        juce::Font title (float h) const { return juce::Font (juce::FontOptions (limelight).withHeight (h)); }
        juce::Font text (float h) const  { return juce::Font (juce::FontOptions (barlow).withHeight (h)); }
    };
}

class NamLook : public juce::LookAndFeel_V4
{
public:
    NamLook()
    {
        using namespace namlook;
        setColour (juce::Slider::textBoxTextColourId, ink);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, ink);
        setColour (juce::TextEditor::textColourId, ink);
        setColour (juce::TextEditor::backgroundColourId, cream);
        setColour (juce::TextEditor::highlightColourId, brass);
        setColour (juce::TextEditor::highlightedTextColourId, ink);
        setColour (juce::TextEditor::focusedOutlineColourId, brassDark);
        setColour (juce::CaretComponent::caretColourId, ink);
    }

    const namlook::Fonts fonts;

    juce::Font getLabelFont (juce::Label& l) override { return l.getProperties().contains ("big") ? fonts.text (20.0f) : fonts.text (16.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return fonts.text (16.0f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace namlook;
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool lit = b.getToggleState();
        juce::Path p;
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 5.0f, 5.0f,
                               ! b.isConnectedOnLeft(), ! b.isConnectedOnRight(), ! b.isConnectedOnLeft(), ! b.isConnectedOnRight());
        auto top = lit ? brass.brighter (0.25f) : cream, bottom = lit ? brass : creamDark;
        if (over) { top = top.brighter (0.1f); bottom = bottom.brighter (0.1f); }
        if (down) std::swap (top, bottom);
        const float alpha = b.isEnabled() ? 1.0f : 0.45f;
        g.setGradientFill (juce::ColourGradient (top.withMultipliedAlpha (alpha), 0, r.getY(), bottom.withMultipliedAlpha (alpha), 0, r.getBottom(), false));
        g.fillPath (p);
        g.setColour (ink.withAlpha (0.8f * alpha));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (fonts.text (16.0f));
        g.setColour (namlook::ink.withAlpha (b.isEnabled() ? 1.0f : 0.45f));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float a0, float a1, juce::Slider& s) override
    {
        using namespace namlook;
        const auto b = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float radius = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float angle = a0 + pos * (a1 - a0);

        for (int i = 0; i <= 10; ++i)                                       // dial marks
        {
            const float a = a0 + (float) i / 10.0f * (a1 - a0);
            g.setColour (ink.withAlpha (i == 5 ? 1.0f : 0.6f));
            g.drawLine ({ c.getPointOnCircumference (radius * 0.86f, a), c.getPointOnCircumference (radius * (i == 5 ? 1.02f : 0.97f), a) }, i == 5 ? 2.2f : 1.4f);
        }
        const float k = radius * 0.78f;
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.fillEllipse (juce::Rectangle<float> (k * 2, k * 2).withCentre (c.translated (0, 2.5f)));

        juce::Path knob;                                                    // a fluted Bakelite knob
        constexpr int flutes = 20;
        for (int i = 0; i <= flutes * 6; ++i)
        {
            const float a = (float) i / (flutes * 6.0f) * juce::MathConstants<float>::twoPi;
            const auto p = c.getPointOnCircumference (k * (0.965f + 0.035f * std::cos (a * flutes)), a + angle);
            if (i == 0) knob.startNewSubPath (p); else knob.lineTo (p);
        }
        g.setGradientFill (juce::ColourGradient (bakelite.brighter (0.35f), c.x, c.y - k, bakelite.darker (0.6f), c.x, c.y + k, false));
        g.fillPath (knob);
        const float cap = k * 0.66f;
        g.setGradientFill (juce::ColourGradient (bakelite.brighter (0.55f), c.x, c.y - cap, bakelite, c.x, c.y + cap, false));
        g.fillEllipse (juce::Rectangle<float> (cap * 2, cap * 2).withCentre (c));
        g.setColour (brass);
        g.drawEllipse (juce::Rectangle<float> (cap * 2, cap * 2).withCentre (c), 1.6f);

        g.setColour (s.isEnabled() ? cream : creamDark);
        g.drawLine ({ c.getPointOnCircumference (k * 0.3f, angle), c.getPointOnCircumference (k * 0.94f, angle) }, 3.4f);
    }
};
