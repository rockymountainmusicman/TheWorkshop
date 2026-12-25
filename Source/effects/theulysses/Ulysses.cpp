#include "common/Panel.h"
#include "PluginProcessor.h"

using namespace theulyssespedal;
namespace
{
const juce::Colour ink { 0xff12303a }, paper { 0xffece3cb }, sky { 0xffc3cfc4 }, water { 0xff2f6169 }, wax { 0xffb23a2a }, sail { 0xfff7efd9 };
juce::Font fell (float h) { static auto t = face (PedalFonts::IMFellEnglishSC_ttf, PedalFonts::IMFellEnglishSC_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }

class UlyssesPanel final : public Panel
{
public:
    explicit UlyssesPanel (Processor& p) : Panel (p, 780, 690, { paper, ink, wax })
    {
        picture.setBounds (20, 74, 740, 250); presets->setBounds (358, 24, 402, 32);
        for (int i = 0; i < 4; ++i) knobs[i].draw = [i] (juce::Graphics& g, const Knob& k, P c, float r, float angle)
        {
            const bool small = i == 3; g.setColour (ink);
            for (int n = 0; n <= 40; ++n) { const float a = ((float) n / 20.0f - 1.0f) * Knob::sweep; if (small && n % 4) continue; g.setColour (a <= angle + 0.01f ? wax : ink.withAlpha (0.55f)); g.drawLine ({ turned (c, a, r + 4), turned (c, a, r + (n % 20 == 0 ? 14.0f : n % 4 == 0 ? 11.0f : 7.5f)) }, n % 4 == 0 ? 2.0f : 1.1f); }
            // a compass: the card stays, the needle turns
            juce::Path disc; disc.addEllipse (c.x - r, c.y - r, r * 2, r * 2); g.setColour (ink.withAlpha (0.35f)); g.fillPath (disc, juce::AffineTransform::translation (3, 5)); g.setColour (sail); g.fillPath (disc); g.setColour (ink); hatch (g, disc, small ? 3.0f : 3.8f, 0.52f, 1.0f, 0.55f);
            const float f = r * 0.80f; g.setColour (sail); g.fillEllipse (c.x - f, c.y - f, f * 2, f * 2); g.setColour (ink); g.drawEllipse (c.x - f, c.y - f, f * 2, f * 2, 1.4f); g.strokePath (disc, juce::PathStrokeType (small ? 1.8f : 2.6f));
            for (int n = 0; n < 8; ++n) { const float a = juce::MathConstants<float>::pi * (float) n / 4.0f, l = n % 2 ? f * 0.56f : f * 0.9f; const auto tip = turned (c, a, l); juce::Path half, whole; half.addTriangle (c, tip, turned (c, a + 0.785f, f * 0.24f)); whole.addTriangle (turned (c, a - 0.785f, f * 0.24f), tip, turned (c, a + 0.785f, f * 0.24f)); g.setColour (sail); g.fillPath (whole); g.setColour (ink.withAlpha (0.45f)); g.fillPath (half); g.strokePath (whole, juce::PathStrokeType (0.8f)); }
            juce::Path needle; const float w = small ? 4.0f : 7.0f; needle.startNewSubPath (turned (c, angle, r * 0.97f)); needle.lineTo (turned (c, angle + 1.571f, w)); needle.lineTo (turned (c, angle + 3.1416f, r * 0.34f)); needle.lineTo (turned (c, angle - 1.571f, w)); needle.closeSubPath(); g.setColour (wax); g.fillPath (needle); g.setColour (ink); g.strokePath (needle, juce::PathStrokeType (1.6f)); g.fillEllipse (c.x - w * 0.5f, c.y - w * 0.5f, w, w);
            auto t = k.words(); g.setFont (fell (small ? 20.0f : 27.0f)); g.drawText (k.getName(), t.removeFromTop (small ? 21.0f : 27.0f), juce::Justification::centred, false);
            g.setFont (label (16.0f)); g.setColour (ink.withAlpha (k.over || k.hasKeyboardFocus (false) ? 1.0f : 0.85f)); g.drawText (const_cast<Knob&> (k).getTextFromValue (k.getValue()), t.removeFromTop (18), juce::Justification::centred, false);
        };
        knobs[0].place (150, 418, 56); knobs[1].place (390, 418, 56); knobs[2].place (630, 418, 56); knobs[3].place (664, 578, 22);
        for (int i = 0; i < 3; ++i)
        {
            voices[i]->setBounds (34 + i * 134, 584, 130, 38);
            voices[i]->draw = [] (juce::Graphics& g, Box b, const juce::String& t, bool lit, bool over)
            {
                b = b.reduced (2); juce::Path flag; flag.startNewSubPath (b.getX(), b.getY()); flag.lineTo (b.getRight(), b.getY()); flag.lineTo (b.getRight() - 12, b.getCentreY()); flag.lineTo (b.getRight(), b.getBottom()); flag.lineTo (b.getX(), b.getBottom()); flag.closeSubPath();      // signal flags
                g.setColour (lit ? water.darker (0.3f) : over ? sail : paper.darker (0.06f)); g.fillPath (flag); g.setColour (ink); g.strokePath (flag, juce::PathStrokeType (lit ? 2.4f : 1.5f)); g.setColour (lit ? sail : ink); g.setFont (fell (21)); g.drawText (t, b.withTrimmedRight (10), juce::Justification::centred, false);
            };
        }
        on.setBounds (482, 562, 78, 78);                         // a wax seal
        on.draw = [] (juce::Graphics& g, Box b, const juce::String&, bool lit, bool over)
        {
            const auto c = b.getCentre(); juce::Path seal; for (int n = 0; n <= 60; ++n) { const float a = juce::MathConstants<float>::twoPi * (float) n / 60.0f, r = 33 + 1.8f * std::sin (a * 5) + 1.2f * std::sin (a * 8 + 1); const auto q = turned (c, a, r); if (n) seal.lineTo (q); else seal.startNewSubPath (q); } seal.closeSubPath();
            const auto col = lit ? wax.brighter (over ? 0.15f : 0.0f) : juce::Colour (0xff8a8a7c).darker (over ? 0.0f : 0.15f); g.setColour (col); g.fillPath (seal); g.setColour (ink); g.strokePath (seal, juce::PathStrokeType (2.2f)); g.setColour (col.darker (0.45f)); g.drawEllipse (c.x - 25, c.y - 25, 50, 50, 2.2f);
            g.setColour (sail); g.setFont (fell (27)); g.drawText (lit ? "On" : "Off", b, juce::Justification::centred, false);
        };
        open();
    }
private:
    void drawBack (juce::Graphics& g) override
    {
        g.fillAll (paper); g.setColour (water.withAlpha (0.16f));  // a sea chart: bearings out of one corner
        for (int i = 0; i < 24; ++i) { const float a = juce::MathConstants<float>::twoPi * (float) i / 24.0f; g.drawLine ({ P (390, 418), turned ({ 390, 418 }, a, 700) }, 1.0f); }
        g.setColour (ink); g.drawRect (Box (8, 8, 764, 674), 2.0f); g.drawRect (Box (13, 13, 754, 664), 0.9f); for (int i = 0; i < 38; ++i) if (i % 2) { g.fillRect (Box (10.0f + 20.0f * (float) i, 9, 20, 4)); g.fillRect (Box (10.0f + 20.0f * (float) i, 677, 20, 4)); }
        g.setFont (fell (46)); g.drawText ("The Ulysses", Box (30, 14, 320, 52), juce::Justification::centredLeft, false);
        g.setFont (fell (20)); g.drawText (proc.spec.voice, Box (34, 552, 300, 24), juce::Justification::centredLeft, false); drawMaker (g, 30, 640, 24, ink);
    }

    // height of the sea at x for one of the rows of waves; the louder you play, the higher it runs
    float sea (float x, int row) const { const float a = (3.0f + 25.0f * swell) * (0.55f + 0.2f * (float) row), p = phase * (1.1f + 0.25f * (float) row); return 146.0f + 24.0f * (float) row + a * (std::sin (x * 0.013f + p + (float) row * 2.1f) * 0.75f + std::sin (x * 0.031f - p * 0.7f + (float) row) * 0.3f); }

    void drawPicture (juce::Graphics& g) override
    {
        const float w = 740, h = 250; juce::Path frame; frame.addRectangle (0.0f, 0.0f, w, h); g.reduceClipRegion (0, 0, 740, 250); g.setColour (sky.interpolatedWith (juce::Colour (0xff7f958f), swell * 0.8f)); g.fillPath (frame);
        g.setColour (ink.withAlpha (0.5f)); for (int i = 0; i < 30; ++i) { const float y = 4.0f + 5.6f * (float) i; for (int k = 0; k < 4; ++k) { const float x = -60.0f + 215.0f * (float) k + 47.0f * std::sin ((float) (i * 7 + k * 3)); cutLine (g, { x, y }, { x + 200, y + 3 * std::sin ((float) i) }, (0.5f + 1.1f * swell) * (1.5f - 0.03f * (float) i)); } }
        // clouds, scalloped and shaded
        for (int c = 0; c < 3; ++c) { const float x = 60.0f + 270.0f * (float) c + 9 * std::sin (phase * 0.3f + (float) c), y = 26.0f + 14.0f * (float) (c % 2); juce::Path cloud; for (int k = 0; k < 5; ++k) cloud.addEllipse (x + 28.0f * (float) k, y + 9 * std::sin ((float) (k * 2 + c)), 52, 38); g.setColour (ink); g.strokePath (cloud, juce::PathStrokeType (3.6f)); g.setColour (paper.interpolatedWith (juce::Colour (0xff8fa29c), swell)); g.fillPath (cloud); g.setColour (ink); hatch (g, cloud, 4.4f, 0.35f, 1.0f, 0.3f + 0.3f * swell); }
        if (swell > 0.8f)                                        // only the hardest chords bring lightning
        {
            juce::Path bolt; bolt.startNewSubPath (642, 62); bolt.lineTo (618, 98); bolt.lineTo (634, 100); bolt.lineTo (606, 146); bolt.lineTo (660, 90); bolt.lineTo (642, 88); bolt.lineTo (662, 62); bolt.closeSubPath(); g.setColour (sail); g.fillPath (bolt); g.setColour (ink); g.strokePath (bolt, juce::PathStrokeType (2.0f));
        }
        auto waves = [&] (int row)
        {
            juce::Path s; s.startNewSubPath (-10, h + 10); for (float x = -10; x <= w + 10; x += 6) s.lineTo (x, sea (x, row)); s.lineTo (w + 10, h + 10); s.closeSubPath();
            g.setColour (water.interpolatedWith (sky, 0.45f - 0.13f * (float) row)); g.fillPath (s); juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (s);
            for (int k = 0; k < 5; ++k) for (float x = -30.0f + 23.0f * (float) (k % 3); x < w; x += 68) { const float y = 5.0f + 7.5f * (float) k; g.setColour (k == 0 ? sail : ink.withAlpha (0.75f)); cutLine (g, { x, sea (x, row) + y }, { x + 52, sea (x + 52, row) + y }, k == 0 ? 1.6f : 1.5f); }
            g.setColour (ink); juce::Path top; for (float x = -10; x <= w + 10; x += 6) { if (x < -5) top.startNewSubPath (x, sea (x, row)); else top.lineTo (x, sea (x, row)); } g.strokePath (top, juce::PathStrokeType (2.6f));
        };
        waves (0);
        {   // the galley, riding the second row
            const float x = 350, slope = (sea (x + 70, 1) - sea (x - 70, 1)) / 140.0f; juce::Graphics::ScopedSaveState save (g); g.addTransform (juce::AffineTransform::rotation (std::atan (slope) * 0.8f).translated (x, sea (x, 1) - 2));
            const juce::PathStrokeType line (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour (ink); g.fillRect (Box (-4, -140, 7, 126)); g.drawLine (0, -138, 118, -18, 1.4f); g.drawLine (0, -138, -118, -22, 1.4f);
            const float fill = 12 + 22 * swell; juce::Path cloth; cloth.startNewSubPath (-62, -128); cloth.lineTo (66, -128); cloth.quadraticTo (66 + fill, -84, 58, -44); cloth.quadraticTo (0, -30 + fill * 0.3f, -56, -44); cloth.quadraticTo (-62 + fill * 0.8f, -86, -62, -128); cloth.closeSubPath();
            g.setColour (sail); g.fillPath (cloth); { juce::Graphics::ScopedSaveState c (g); g.reduceClipRegion (cloth); g.setColour (wax); for (float sx : { -46.0f, -8.0f, 30.0f }) g.fillRect (Box (sx + fill * 0.35f, -130, 17, 100)); } g.setColour (ink); hatch (g, cloth, 4.6f, 0.5f, 1.05f, 0.45f); g.strokePath (cloth, line); g.fillRoundedRectangle (-70, -133, 142, 7, 3);
            juce::Path hull; hull.startNewSubPath (-112, -26); hull.quadraticTo (-138, -46, -128, -72); hull.quadraticTo (-116, -74, -112, -62); hull.quadraticTo (-116, -44, -92, -24); hull.lineTo (92, -24); hull.quadraticTo (116, -30, 122, -56); hull.lineTo (134, -58); hull.quadraticTo (134, -20, 118, -2); hull.lineTo (142, 8); hull.quadraticTo (110, 24, 60, 26); hull.lineTo (-60, 26); hull.quadraticTo (-104, 18, -112, -26); hull.closeSubPath();
            g.setColour (juce::Colour (0xffa9743f)); g.fillPath (hull); g.setColour (ink); hatch (g, hull, 4.4f, 0.1f, 1.0f, 0.5f); g.strokePath (hull, line); g.setColour (wax); g.fillRect (Box (-96, -24, 192, 6)); g.setColour (ink); g.drawRect (Box (-96, -24, 192, 6), 1.2f);
            g.setColour (sail); g.fillEllipse (90, -16, 20, 13); g.setColour (ink); g.drawEllipse (90, -16, 20, 13, 1.8f); g.fillEllipse (97, -14, 8, 8);     // the painted eye
            for (int i = 0; i < 7; ++i) { const float ox = -76.0f + 24.0f * (float) i, reach = 12 * std::sin (phase * 1.6f); cutLine (g, { ox, -8 }, { ox - 20 + reach, 40 }, 3.2f); }
        }
        waves (1); waves (2);
        g.setColour (ink); g.drawRect (Box (0, 0, w, h), 4.5f);
    }
};
}

juce::AudioProcessorEditor* theulyssespedal::Processor::createEditor() { return new UlyssesPanel (*this); }

TheUlyssesProcessor::TheUlyssesProcessor() : ProcessorFor (Spec { "The Ulysses", "Hard distortion",
        { "Distortion", "Filter", "Level" }, { "From a rough edge to a full storm", "Works backwards, like the original: turn it up to make the sound darker", "How loud it leaves the pedal" },
        "What it clips on", { "Silicon", "Germanium", "LEDs" }, "Silicon is the original. Germanium folds sooner and softer. LEDs stay open and punchy",
        { { "Set Sail", 4.5f, 4, 4.1f, 0 }, { "Calm Harbour", 1, 3, 5.8f, 0 }, { "Rough Water", 3, 4, 3.0f, 2 }, { "The Sirens", 7, 5, 3.8f, 0 }, { "One-Eyed Giant", 9, 6, 2.1f, 2 }, { "Old Ithaca", 5, 6.5f, 5.7f, 1 }, { "Open Sea", 6, 2, 2.2f, 2 }, { "Twenty Years Out", 10, 5, 3.7f, 0 } } }) {}
