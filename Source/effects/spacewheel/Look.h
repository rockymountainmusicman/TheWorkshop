#pragma once
// SpaceWheel's face: the engraved panel of the Umberfield brand set. Black ink on zinc, and one yellow lamp.
#include "PrintLook.h"
#include "SpaceWheelArt.h"

namespace spacewheel
{
const juce::Colour ink { 0xff21242a }, ivory { 0xffe2e4db }, zinc { 0xffbbc0bf }, yellow { 0xfff5c152 }, oxide { 0xffa8402c };

// a slot's figure on its round plate, lit by how much of it is heard
inline void drawFigure (juce::Graphics& g, int slot, juce::Point<float> c, float r, float lit)
{
    static const auto image = juce::ImageCache::getFromMemory (SpaceWheelArt::nodes_png, SpaceWheelArt::nodes_pngSize);
    const int size = image.getWidth() / 5;
    const auto to = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c).toNearestInt();
    juce::Graphics::ScopedSaveState s (g);
    if (lit < 1.0f)
    {
        g.setOpacity (1.0f);
        g.drawImage (image, to.getX(), to.getY(), to.getWidth(), to.getHeight(), slot * size, size, size, size);
    }
    if (lit > 0.004f)
    {
        g.setOpacity (juce::jmin (1.0f, lit));
        g.drawImage (image, to.getX(), to.getY(), to.getWidth(), to.getHeight(), slot * size, 0, size, size);
    }
}

class Look : public spaceprint::Look
{
public:
    Look() : spaceprint::Look ({ ink, ivory, ink, yellow },
                               juce::Typeface::createSystemTypefaceFor (SpaceWheelArt::OldStandardBold_ttf, SpaceWheelArt::OldStandardBold_ttfSize),
                               juce::Typeface::createSystemTypefaceFor (SpaceWheelArt::BarlowCondensedSemiBold_ttf, SpaceWheelArt::BarlowCondensedSemiBold_ttfSize))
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

    // a turned metal knob with a milled edge, like the ones in the drawing
    void drawKnob (juce::Graphics& g, spaceprint::P c, float r, float angle) override
    {
        juce::Path edge;
        const int teeth = 28;
        for (int i = 0; i < teeth * 2; ++i)
        {
            const auto p = spaceprint::turned (c, angle + juce::MathConstants<float>::pi * (float) i / (float) teeth, i % 2 == 0 ? r : r * 0.91f);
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
        const juce::Line<float> hand (spaceprint::turned (c, angle, r * 0.12f), spaceprint::turned (c, angle, r * 0.93f));
        g.setColour (ivory); g.drawLine (hand, juce::jmax (5.0f, r * 0.26f));
        g.setColour (ink);   g.drawLine (hand, juce::jmax (2.6f, r * 0.13f));
    }
};
}
