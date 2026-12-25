#include "common/Panel.h"
#include "PluginProcessor.h"

using namespace theusherpedal;
namespace
{
const juce::Colour velvet { 0xff6d1a24 }, shade { 0xff3d0d15 }, night { 0xff1c1216 }, gold { 0xffd9a441 }, cream { 0xfff3e6c6 }, skin { 0xffe9bd92 }, coatRed { 0xffab2c30 };
juce::Font marquee (float h) { static auto t = face (PedalFonts::LimelightRegular_ttf, PedalFonts::LimelightRegular_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }

void curtain (juce::Graphics& g, Box b, int folds)
{
    const float w = b.getWidth() / (float) folds;
    for (int i = 0; i < folds; ++i)
    {
        const Box f (b.getX() + w * (float) i, b.getY(), w + 0.6f, b.getHeight());
        g.setGradientFill (juce::ColourGradient (shade, f.getX(), 0, shade, f.getRight(), 0, false)); juce::ColourGradient c (shade, f.getX(), 0, shade, f.getRight(), 0, false); c.addColour (0.38, velvet.brighter (0.22f)); c.addColour (0.62, velvet); g.setGradientFill (c); g.fillRect (f);
        g.setColour (night.withAlpha (0.55f)); cutLine (g, { f.getX(), f.getY() }, { f.getX(), f.getBottom() }, 1.5f);
    }
}

// the usher, drawn in a 220 x 430 box; the torch is at (206, 176)
void usherFigure (juce::Graphics& g)
{
    const juce::PathStrokeType line (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    auto shape = [&] (const juce::Path& p, juce::Colour c) { g.setColour (c); g.fillPath (p); g.setColour (night); g.strokePath (p, line); };
    juce::Path legs; legs.startNewSubPath (62, 282); legs.lineTo (142, 282); legs.lineTo (146, 432); legs.lineTo (108, 432); legs.lineTo (102, 322); legs.lineTo (95, 432); legs.lineTo (56, 432); legs.closeSubPath(); shape (legs, night.brighter (0.16f));
    g.setColour (gold); g.fillRect (Box (60, 300, 5, 132)); g.fillRect (Box (138, 300, 5, 132));
    juce::Path away; away.startNewSubPath (56, 150); away.quadraticTo (26, 176, 32, 250); away.lineTo (36, 284); away.lineTo (58, 284); away.lineTo (62, 200); away.closeSubPath(); shape (away, coatRed.darker (0.25f));
    juce::Path hand; hand.addEllipse (34, 280, 24, 24); shape (hand, cream);
    juce::Path coat; coat.startNewSubPath (84, 128); coat.lineTo (122, 128); coat.quadraticTo (156, 134, 158, 162); coat.lineTo (148, 238); coat.lineTo (154, 296); coat.quadraticTo (102, 308, 50, 296); coat.lineTo (56, 238); coat.lineTo (46, 162); coat.quadraticTo (50, 134, 84, 128); coat.closeSubPath(); shape (coat, coatRed);
    g.setColour (night.withAlpha (0.75f)); hatch (g, coat, 5.0f, 0.62f, 1.0f, 0.5f);
    g.setColour (gold); for (int i = 0; i < 5; ++i) { const float y = 160.0f + 24.0f * (float) i, in = 2.0f * (float) i; for (float x : { 80.0f + in, 122.0f - in }) { g.setColour (gold); g.fillEllipse (x - 5, y - 5, 10, 10); g.setColour (night); g.drawEllipse (x - 5, y - 5, 10, 10, 1.4f); } g.setColour (gold); cutLine (g, { 86 + in, y }, { 116 - in, y }, 3.0f); }
    juce::Path belt; belt.addRectangle (55.0f, 270.0f, 95.0f, 10.0f); shape (belt, gold);
    for (float x : { 40.0f, 128.0f }) { juce::Path pad; pad.addRoundedRectangle (x, 134.0f, 36.0f, 12.0f, 6.0f); shape (pad, gold); }
    // head in profile, looking along the beam
    juce::Path neck; neck.addRectangle (88.0f, 108.0f, 28.0f, 24.0f); shape (neck, skin); juce::Path collar; collar.addRoundedRectangle (82.0f, 122.0f, 42.0f, 13.0f, 5.0f); shape (collar, gold);
    juce::Path head; head.startNewSubPath (72, 66); head.lineTo (128, 62); head.lineTo (130, 78); head.lineTo (140, 92); head.lineTo (131, 95); head.lineTo (132, 108); head.quadraticTo (128, 120, 112, 119); head.quadraticTo (78, 116, 72, 84); head.closeSubPath(); shape (head, skin);
    juce::Path hair; hair.startNewSubPath (70, 64); hair.lineTo (90, 64); hair.lineTo (88, 92); hair.quadraticTo (74, 98, 72, 84); hair.closeSubPath(); shape (hair, night);
    g.setColour (night); g.fillEllipse (117, 76, 6, 7); cutLine (g, { 112, 70 }, { 127, 69 }, 2.0f); cutLine (g, { 118, 106 }, { 132, 104 }, 1.8f);
    juce::Path strap; strap.startNewSubPath (84, 64); strap.quadraticTo (98, 118, 122, 119); g.strokePath (strap, juce::PathStrokeType (2.4f));
    juce::Path cap; cap.startNewSubPath (68, 66); cap.lineTo (74, 26); cap.quadraticTo (100, 16, 126, 22); cap.lineTo (131, 61); cap.quadraticTo (100, 56, 68, 66); cap.closeSubPath(); shape (cap, coatRed); g.setColour (night.withAlpha (0.75f)); hatch (g, cap, 4.0f, 0.55f, 1.0f, 0.5f);
    juce::Path band; band.startNewSubPath (68, 66); band.lineTo (70, 53); band.quadraticTo (100, 43, 130, 49); band.lineTo (131, 61); band.quadraticTo (100, 56, 68, 66); band.closeSubPath(); shape (band, gold);
    // the arm with the torch
    juce::Path arm; arm.startNewSubPath (132, 146); arm.quadraticTo (160, 148, 178, 164); arm.lineTo (174, 188); arm.quadraticTo (150, 184, 130, 190); arm.closeSubPath(); shape (arm, coatRed.brighter (0.1f));
    juce::Path cuff; cuff.addRoundedRectangle (169.0f, 161.0f, 10.0f, 29.0f, 3.0f); shape (cuff, gold);
    juce::Path torch; torch.startNewSubPath (182, 170); torch.lineTo (198, 169); torch.lineTo (208, 160); torch.lineTo (208, 192); torch.lineTo (198, 184); torch.lineTo (182, 184); torch.closeSubPath(); shape (torch, night.brighter (0.4f));
    juce::Path glove; glove.addRoundedRectangle (177.0f, 164.0f, 18.0f, 25.0f, 8.0f); shape (glove, cream);
}

class UsherPanel final : public Panel
{
public:
    explicit UsherPanel (Processor& p) : Panel (p, 860, 600, { cream, night, velvet })
    {
        picture.setBounds (0, 108, 860, 430); presets->setBounds (410, 38, 412, 32);
        for (int i = 0; i < 4; ++i) knobs[i].draw = [i] (juce::Graphics& g, const Knob& k, P c, float r, float angle)
        {
            const bool small = i == 3; g.setColour (cream);
            for (int n = 0; n <= 10; ++n) { const float a = ((float) n / 5.0f - 1.0f) * Knob::sweep; const auto d = turned (c, a, r + 9.0f); const float s = n % 5 == 0 ? 2.8f : 1.8f; const bool lit = a <= angle + 0.01f; g.setColour (lit ? gold.brighter (0.3f) : cream.withAlpha (0.5f)); g.fillEllipse (d.x - s, d.y - s, s * 2, s * 2); }
            g.setColour (night.withAlpha (0.5f)); g.fillEllipse (c.x - r + 2, c.y - r + 5, r * 2, r * 2);
            juce::Path sun; for (int n = 0; n < 48; ++n) { const float a = juce::MathConstants<float>::twoPi * (float) n / 48.0f + angle; const auto q = turned (c, a, n % 2 ? r * 0.93f : r); if (n) sun.lineTo (q); else sun.startNewSubPath (q); } sun.closeSubPath();
            g.setGradientFill (juce::ColourGradient (gold.brighter (0.45f), c.x - r * 0.6f, c.y - r, gold.darker (0.55f), c.x + r * 0.6f, c.y + r, false)); g.fillPath (sun); g.setColour (night); g.strokePath (sun, juce::PathStrokeType (small ? 1.6f : 2.2f));
            // an art deco face: rays from the bottom of a dark disc
            const float f = r * 0.74f; juce::Path disc; disc.addEllipse (c.x - f, c.y - f, f * 2, f * 2); g.setColour (velvet.darker (0.25f)); g.fillPath (disc);
            { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (disc); g.addTransform (juce::AffineTransform::rotation (angle, c.x, c.y)); g.setColour (gold.withAlpha (0.55f)); for (int n = -3; n <= 3; ++n) { juce::Path ray; const auto o = turned (c, juce::MathConstants<float>::pi, f * 0.9f); const float a = (float) n * 0.27f; ray.addTriangle (o, turned (o, a - 0.05f, f * 2.2f), turned (o, a + 0.05f, f * 2.2f)); g.fillPath (ray); } }
            g.setColour (night); g.drawEllipse (c.x - f, c.y - f, f * 2, f * 2, 1.8f);
            g.drawLine ({ turned (c, angle, r * 0.2f), turned (c, angle, r * 0.92f) }, small ? 6.0f : 9.0f); g.setColour (cream); g.drawLine ({ turned (c, angle, r * 0.24f), turned (c, angle, r * 0.88f) }, small ? 3.0f : 5.0f);
            auto w = k.words(); g.setColour (cream); g.setFont (marquee (small ? 17.0f : 23.0f)); g.drawText (k.getName(), w.removeFromTop (small ? 20.0f : 26.0f), juce::Justification::centred, false);
            g.setFont (label (16.0f)); g.setColour (k.over || k.hasKeyboardFocus (false) ? gold.brighter (0.4f) : cream.withAlpha (0.85f)); g.drawText (const_cast<Knob&> (k).getTextFromValue (k.getValue()), w.removeFromTop (18), juce::Justification::centred, false);
        };
        knobs[0].place (386, 266, 58); knobs[1].place (560, 266, 58); knobs[2].place (734, 266, 58); knobs[3].place (734, 442, 27);
        for (int i = 0; i < 2; ++i)
        {
            voices[i]->setBounds (310 + i * 132, 424, 124, 54);     // ticket stubs
            voices[i]->draw = [] (juce::Graphics& g, Box b, const juce::String& t, bool lit, bool over)
            {
                b = b.reduced (2); juce::Path k; k.addRectangle (b); for (float y : { b.getY(), b.getBottom() }) for (float x : { b.getX(), b.getRight() }) k.addEllipse (x - 8, y - 8, 16, 16); k.setUsingNonZeroWinding (false);
                juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (b.toNearestInt()); g.setColour (lit ? gold.brighter (0.15f) : over ? cream : cream.darker (0.16f)); g.fillPath (k); g.setColour (night); g.strokePath (k, juce::PathStrokeType (2.0f));
                g.drawRect (b.reduced (9, 7), lit ? 2.0f : 1.0f); g.setFont (marquee (19)); g.drawText (t, b, juce::Justification::centred, false);
            };
        }
        on.setBounds (590, 420, 74, 62);
        on.draw = [] (juce::Graphics& g, Box b, const juce::String&, bool lit, bool over)
        {
            b = b.reduced (3); g.setColour (night); g.fillRoundedRectangle (b, 6); g.setColour (lit ? gold.brighter (over ? 0.6f : 0.4f) : cream.withAlpha (over ? 0.8f : 0.5f)); g.drawRoundedRectangle (b.reduced (4), 4, 2.4f);
            g.setFont (marquee (27)); g.drawText (lit ? "On" : "Off", b, juce::Justification::centred, false);
        };
        open();
    }
private:
    void drawBack (juce::Graphics& g) override
    {
        curtain (g, { 0, 100, 860, 446 }, 26);
        g.setColour (night); g.fillRect (0, 538, 860, 62); g.setColour (gold); g.fillRect (0, 538, 860, 4); for (int x = 0; x < 860; x += 20) g.fillEllipse ((float) x + 4, 541, 12, 12); g.setColour (night); g.fillRect (0, 547, 860, 8);
        // the marquee
        g.setColour (night); g.fillRect (0, 0, 860, 108); const Box sign (14, 12, 832, 84); g.setColour (cream); g.fillRoundedRectangle (sign, 6); g.setColour (gold.darker (0.2f)); g.drawRoundedRectangle (sign.reduced (3), 5, 5);
        g.setColour (night); g.setFont (marquee (52)); g.drawText ("The Usher", Box (36, 20, 360, 56), juce::Justification::centredLeft, false);
        g.setFont (labelBold (16)); g.drawText (proc.spec.tagline, Box (39, 70, 340, 18), juce::Justification::centredLeft, false);
        g.setFont (label (16)); g.setColour (cream); drawMaker (g, 28, 562, 26, cream);
    }
    void drawPicture (juce::Graphics& g) override
    {
        // the bulbs under the marquee run while there is music
        for (int i = 0; i < 43; ++i) { const float x = 10.0f + 20.0f * (float) i, lit = juce::jlimit (0.0f, 1.0f, swell * 1.6f) * (0.5f + 0.5f * std::sin (phase * 4.0f - (float) i * 1.26f)); g.setColour (gold.withAlpha (0.25f * lit)); g.fillEllipse (x - 10, -6, 20, 20); g.setColour (gold.interpolatedWith (juce::Colour (0xfffffbe0), 0.25f + 0.75f * lit).darker (0.45f * (1.0f - lit))); g.fillEllipse (x - 4.5f, -0.5f, 9, 9); }
        const P torch (238, 208); const float sway = 6.0f * std::sin (phase * 0.8f);
        const bool lit = get ("bypass") < 0.5f; const float glow = lit ? 0.16f + 0.5f * swell : 0.0f;
        juce::Path beam; beam.startNewSubPath (torch.x, torch.y - 14); beam.lineTo (870, 26 + sway); beam.lineTo (870, 330 + sway); beam.lineTo (torch.x, torch.y + 14); beam.closeSubPath();
        if (glow > 0.0f) { g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff2c4).withAlpha (glow), torch.x, torch.y, juce::Colour (0xfffff2c4).withAlpha (glow * 0.3f), 860, 180, false)); g.fillPath (beam); }
        { juce::Graphics::ScopedSaveState s (g); g.addTransform (juce::AffineTransform::scale (0.985f).translated (33, 28)); usherFigure (g); }
        if (glow > 0.0f) { g.setColour (juce::Colour (0xfffff2c4).withAlpha (0.4f + glow)); g.fillEllipse (torch.x - 5, torch.y - 16, 12, 32); }
    }
};
}

juce::AudioProcessorEditor* theusherpedal::Processor::createEditor() { return new UsherPanel (*this); }

TheUsherProcessor::TheUsherProcessor() : ProcessorFor (Spec { "The Usher", "Blues overdrive in two reels",
        { "Drive", "Tone", "Level" }, { "How hard both stages are pushed. Low is an amp just waking up; high runs both out of volts", "Darker to the left, brighter to the right, flat in the middle", "How loud it leaves the pedal" },
        "Voice", { "Regular", "Fat" }, "Fat takes a little off the very top and moves the tone control lower, for thin pickups",
        { { "Opening Night", 4.5f, 5, 3.2f, 0 }, { "Clean Seats", 1, 5.5f, 5.2f, 0 }, { "Edge of the Aisle", 3, 5, 4.1f, 0 }, { "Matinee Blues", 5.5f, 4.5f, 2.8f, 1 }, { "Double Feature", 7.5f, 5, 2.1f, 0 }, { "Standing Room Only", 10, 4, 1.8f, 1 }, { "Bright Lights", 4, 7, 3.4f, 0 }, { "Late Show", 6.5f, 2.5f, 2.6f, 1 } } }) {}
