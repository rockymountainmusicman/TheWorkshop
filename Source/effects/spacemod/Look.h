#pragma once
// Space Mod's face: a night sky as printed in the 1930s, with the wheel as an orrery. Ivory and one yellow lamp on midnight blue.
#include "PrintLook.h"
#include "SpaceModArt.h"
#include "dsp/ModEngines.h"

namespace spacemod
{
const juce::Colour ink { 0xff1f2d40 }, ivory { 0xffe2dcc7 }, paper { 0xffd3cdb8 }, yellow { 0xfff0b848 }, rust { 0xffb25434 };

// Each movement has a figure of its own, drawn within a circle of radius 1.
inline juce::Path figurePath (int type)
{
    juce::Path p;
    auto wave = [&p] (float x0, float x1, float y, float height, float turns, float shift)
    {
        for (int i = 0; i <= 48; ++i)
        {
            const float t = (float) i / 48.0f, x = x0 + (x1 - x0) * t, v = y - height * std::sin (juce::MathConstants<float>::twoPi * (t * turns + shift));
            if (i == 0) p.startNewSubPath (x, v); else p.lineTo (x, v);
        }
    };
    auto circle = [&p] (float x, float y, float r) { p.addEllipse (x - r, y - r, r * 2.0f, r * 2.0f); };
    auto line = [&p] (float x0, float y0, float x1, float y1) { p.startNewSubPath (x0, y0); p.lineTo (x1, y1); };
    switch (type)
    {
        case mods::chorus:      // three voices, not quite together
            for (int k = 0; k < 3; ++k) wave (-0.66f, 0.66f, -0.34f + 0.34f * (float) k, 0.17f, 1.5f, 0.14f * (float) k);
            break;
        case mods::flange:      // the comb, closing up
            for (int k = 0; k < 8; ++k)
            {
                const float x = -0.66f + 1.32f * std::pow ((float) k / 7.0f, 0.62f);
                const float h = std::sqrt (juce::jmax (0.0f, 0.58f - x * x)) + 0.08f;
                line (x, -h, x, h);
            }
            break;
        case mods::tapeFlange:  // two reels and the tape between them
            for (float x : { -0.36f, 0.36f })
            {
                circle (x, -0.12f, 0.31f); circle (x, -0.12f, 0.07f);
                for (int k = 0; k < 3; ++k)
                {
                    const float a = juce::MathConstants<float>::twoPi * (float) k / 3.0f + x;
                    line (x + 0.12f * std::sin (a), -0.12f - 0.12f * std::cos (a), x + 0.27f * std::sin (a), -0.12f - 0.27f * std::cos (a));
                }
            }
            p.startNewSubPath (-0.62f, 0.06f); p.lineTo (-0.3f, 0.5f); p.lineTo (0.3f, 0.5f); p.lineTo (0.62f, 0.06f);
            break;
        case mods::tremolo:     // loud and soft
            for (int k = 0; k < 9; ++k)
            {
                const float x = -0.64f + 0.16f * (float) k, h = 0.12f + 0.42f * (0.5f + 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / 4.0f));
                line (x, -h, x, h);
            }
            break;
        case mods::vibrato:     // one string, bending
            wave (-0.72f, 0.72f, 0.0f, 0.42f, 2.5f, 0.0f);
            break;
        case mods::rotary:      // the horn and its turn
        {
            p.startNewSubPath (-0.1f, -0.09f); p.quadraticTo (0.2f, -0.1f, 0.42f, -0.34f); p.lineTo (0.42f, 0.34f); p.quadraticTo (0.2f, 0.1f, -0.1f, 0.09f); p.closeSubPath();
            circle (-0.2f, 0.0f, 0.1f);
            p.addCentredArc (0.0f, 0.0f, 0.72f, 0.72f, 0.0f, 2.2f, 4.2f, true);
            p.addCentredArc (0.0f, 0.0f, 0.72f, 0.72f, 0.0f, 5.2f, 7.4f, true);
            const juce::Point<float> tip (0.72f * std::sin (7.4f), -0.72f * std::cos (7.4f));
            p.startNewSubPath (tip.x - 0.2f, tip.y - 0.06f); p.lineTo (tip.x, tip.y); p.lineTo (tip.x + 0.05f, tip.y - 0.22f);
            break;
        }
        case mods::microPitch:  // the same thing, a hair to either side
            for (float x : { -0.17f, 0.0f, 0.17f }) circle (x, 0.0f, 0.48f);
            break;
        default:                // phaser: light bent through a prism
            p.startNewSubPath (0.0f, -0.5f); p.lineTo (0.46f, 0.32f); p.lineTo (-0.46f, 0.32f); p.closeSubPath();
            line (-0.8f, 0.16f, -0.26f, -0.03f);
            for (int k = 0; k < 4; ++k) line (0.24f, -0.05f + 0.05f * (float) k, 0.8f, 0.0f + 0.15f * (float) k);
            break;
    }
    return p;
}

// a movement's figure on its round plate, lit by how much of it is heard
inline void drawFigure (juce::Graphics& g, int type, juce::Point<float> c, float r, float lit)
{
    const auto plate = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
    lit = juce::jlimit (0.0f, 1.0f, lit);
    if (lit > 0.004f)
    {
        g.setGradientFill (juce::ColourGradient (yellow.withAlpha (0.55f * lit), c, yellow.withAlpha (0.0f), c.translated (r * 1.4f, 0.0f), true));
        g.fillEllipse (plate.expanded (r * 0.4f));
    }
    g.setColour (ink); g.fillEllipse (plate);
    g.setColour (yellow.withAlpha (lit)); g.fillEllipse (plate);
    g.setColour (ink); g.drawEllipse (plate, r * 0.05f);
    g.setColour (ivory.interpolatedWith (ink, lit > 0.45f ? 1.0f : lit * 0.4f));
    g.strokePath (figurePath (type), juce::PathStrokeType (r * (type == mods::microPitch ? 0.055f : 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::scale (r * 0.92f).translated (c));
}

class Look : public spacemodprint::Look
{
public:
    Look() : spacemodprint::Look ({ ink, ivory, ink, yellow },
                               juce::Typeface::createSystemTypefaceFor (SpaceModArt::OldStandardBold_ttf, SpaceModArt::OldStandardBold_ttfSize),
                               juce::Typeface::createSystemTypefaceFor (SpaceModArt::BarlowCondensedSemiBold_ttf, SpaceModArt::BarlowCondensedSemiBold_ttfSize))
    {
        markOn = ink;
        markOff = ink.withAlpha (0.35f);
        setColour (juce::Slider::textBoxTextColourId, ink);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return labelFont (15.0f); }

    // plain cut paper with an ink edge
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const float a = b.isEnabled() ? 1.0f : 0.4f;
        g.setColour ((down ? yellow : over ? ivory.brighter (0.4f) : ivory).withMultipliedAlpha (a));
        g.fillRect (r);
        g.setColour (ink.withAlpha (a));
        g.drawRect (r, over && b.isEnabled() ? 2.0f : 1.4f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (1.0f);
        const float a = box.isEnabled() ? 1.0f : 0.4f;
        g.setColour (ivory.withMultipliedAlpha (a));
        g.fillRect (r);
        g.setColour (ink.withAlpha (a));
        g.drawRect (r, box.hasKeyboardFocus (true) ? 2.2f : 1.4f);
        juce::Path p;
        const float x = r.getRight() - 12.0f, y = r.getCentreY();
        p.addTriangle (x - 5.0f, y - 3.0f, x + 5.0f, y - 3.0f, x, y + 4.0f);
        g.fillPath (p);
    }

    // a turned metal knob with a milled edge, the same as on SpaceWheel
    void drawKnob (juce::Graphics& g, spacemodprint::P c, float r, float angle) override
    {
        juce::Path edge;
        const int teeth = 28;
        for (int i = 0; i < teeth * 2; ++i)
        {
            const auto p = spacemodprint::turned (c, angle + juce::MathConstants<float>::pi * (float) i / (float) teeth, i % 2 == 0 ? r : r * 0.91f);
            if (i == 0) edge.startNewSubPath (p); else edge.lineTo (p);
        }
        edge.closeSubPath();
        g.setColour (ink);
        g.fillPath (edge, juce::AffineTransform::translation (r * 0.05f, r * 0.09f));
        g.fillPath (edge);

        const float cap = r * 0.76f;
        juce::Path dome;
        dome.addEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f);
        g.setColour (ivory); g.fillPath (dome);
        g.setColour (ink);
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (dome);
            for (float q = cap * 0.22f; q < cap * 0.98f; q += juce::jmax (2.0f, cap * 0.13f))      // rings, heavier away from the light
            {
                juce::Path a, b;
                a.addCentredArc (c.x, c.y, q, q, 0.0f, 0.9f, 3.9f, true);
                b.addCentredArc (c.x, c.y, q, q, 0.0f, 4.6f, 6.3f, true);
                g.strokePath (a, juce::PathStrokeType (juce::jmax (1.0f, cap * 0.075f)));
                g.strokePath (b, juce::PathStrokeType (juce::jmax (0.5f, cap * 0.025f)));
            }
        }
        const juce::Line<float> hand (spacemodprint::turned (c, angle, r * 0.12f), spacemodprint::turned (c, angle, r * 0.93f));
        g.setColour (ivory); g.drawLine (hand, juce::jmax (5.0f, r * 0.26f));
        g.setColour (ink);   g.drawLine (hand, juce::jmax (2.6f, r * 0.13f));
    }
};
}
