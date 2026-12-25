#include "common/Panel.h"
#include "PluginProcessor.h"

using namespace burntumberpedal;
namespace
{
const juce::Colour umberC { 0xff6b3a24 }, deep { 0xff2c1810 }, paper { 0xfff2e6cc }, wood { 0xffcf9f63 }, ochre { 0xffd89a35 }, sienna { 0xffb4532a }, tin { 0xffc9c2b2 };
juce::Font script (float h) { static auto t = face (PedalFonts::YesteryearRegular_ttf, PedalFonts::YesteryearRegular_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
// the paint gets browner the harder it is driven: ochre, sienna, burnt umber
juce::Colour pigment (float t) { return t < 0.5f ? ochre.interpolatedWith (sienna, t * 2.0f) : sienna.interpolatedWith (juce::Colour (0xff5a2a18), t * 2.0f - 1.0f); }

juce::Path palette()                                             // an artist's palette, with the thumb hole left out
{
    juce::Path p; p.startNewSubPath (250, 330); p.cubicTo (240, 226, 380, 186, 560, 190); p.cubicTo (740, 194, 866, 250, 862, 360); p.cubicTo (858, 470, 740, 528, 560, 530);
    p.cubicTo (470, 531, 452, 500, 404, 498); p.cubicTo (350, 496, 330, 520, 296, 486); p.cubicTo (262, 450, 254, 390, 250, 330); p.closeSubPath(); return p;
}

class UmberPanel final : public Panel
{
public:
    explicit UmberPanel (Processor& p) : Panel (p, 900, 580, { paper, deep, sienna })
    {
        picture.setBounds (0, 74, 900, 130); presets->setBounds (446, 22, 424, 32);
        for (int i = 0; i < 4; ++i) knobs[i].draw = [i] (juce::Graphics& g, const Knob& k, P c, float r, float angle)
        {
            const bool small = i == 3; const auto words = small ? paper : deep;
            for (int n = 0; n <= 10; ++n) { const float a = ((float) n / 5.0f - 1.0f) * Knob::sweep; g.setColour (words.withAlpha (a <= angle + 0.01f ? 1.0f : 0.5f)); cutLine (g, turned (c, a, r + 5), turned (c, a, r + (n % 5 == 0 ? 15.0f : 11.0f)), n % 5 == 0 ? 2.6f : 1.8f); }
            // a paint tin seen from above: rim, groove, and the paint inside
            g.setColour (deep.withAlpha (0.45f)); g.fillEllipse (c.x - r + 3, c.y - r + 5, r * 2, r * 2);
            juce::Path rim; rim.addEllipse (c.x - r, c.y - r, r * 2, r * 2); g.setColour (tin); g.fillPath (rim); g.setColour (deep.withAlpha (0.8f)); hatch (g, rim, 3.4f, 0.55f, 1.0f, 0.5f); g.setColour (deep); g.strokePath (rim, juce::PathStrokeType (small ? 1.8f : 2.6f));
            const float q = r * 0.84f; g.setColour (tin.brighter (0.5f)); g.fillEllipse (c.x - q, c.y - q, q * 2, q * 2); g.setColour (deep); g.drawEllipse (c.x - q, c.y - q, q * 2, q * 2, 1.4f);
            const float f = r * 0.74f; const auto paint = i == 0 ? pigment (k.turn()) : i == 1 ? juce::Colour (0xff4a3526).interpolatedWith (juce::Colour (0xffe9c877), k.turn()) : i == 2 ? sienna : ochre;
            juce::Path pool; pool.addEllipse (c.x - f, c.y - f, f * 2, f * 2); g.setColour (paint); g.fillPath (pool);
            { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (pool); g.addTransform (juce::AffineTransform::rotation (angle, c.x, c.y)); for (int n = 0; n < 7; ++n) { const float y = -f * 0.8f + f * 0.27f * (float) n; g.setColour (n % 2 ? paint.darker (0.35f) : paint.brighter (0.35f)); juce::Path l; l.startNewSubPath (c.x - f, c.y + y); l.cubicTo (c.x - f * 0.3f, c.y + y - f * 0.2f, c.x + f * 0.3f, c.y + y + f * 0.2f, c.x + f, c.y + y); g.strokePath (l, juce::PathStrokeType (r * 0.045f)); } }
            g.setColour (deep); g.drawEllipse (c.x - f, c.y - f, f * 2, f * 2, 1.8f);
            const auto a0 = turned (c, angle, r * 0.1f), a1 = turned (c, angle, r * 0.93f); g.drawLine ({ a0, a1 }, small ? 6.5f : 10.0f); g.setColour (paper); g.drawLine ({ turned (c, angle, r * 0.14f), turned (c, angle, r * 0.89f) }, small ? 3.0f : 5.5f);
            auto w = k.words(); g.setColour (words); g.setFont (script (small ? 25.0f : 33.0f)); g.drawText (k.getName(), w.removeFromTop (small ? 24.0f : 31.0f), juce::Justification::centred, false);
            g.setFont (label (16.0f)); g.setColour (words.withAlpha (k.over || k.hasKeyboardFocus (false) ? 1.0f : 0.85f)); g.drawText (const_cast<Knob&> (k).getTextFromValue (k.getValue()), w.removeFromTop (18), juce::Justification::centred, false);
        };
        knobs[0].place (442, 322, 58); knobs[1].place (606, 302, 58); knobs[2].place (764, 330, 58); knobs[3].place (130, 432, 29);
        for (int i = 0; i < 2; ++i)
        {
            voices[i]->setBounds (522 + i * 90, 430, 86, 72);     // two dabs of paint
            voices[i]->draw = [i] (juce::Graphics& g, Box b, const juce::String& t, bool lit, bool over)
            {
                const auto c = b.withHeight (44).getCentre(); juce::Path dab;
                for (int n = 0; n <= 40; ++n) { const float a = juce::MathConstants<float>::twoPi * (float) n / 40.0f, q = 1.0f + 0.08f * std::sin (a * 3 + (float) i) + 0.05f * std::sin (a * 5 + 1); const P d (c.x + std::cos (a) * 24 * q, c.y + std::sin (a) * 17 * q); if (n) dab.lineTo (d); else dab.startNewSubPath (d); }
                dab.closeSubPath(); g.setColour (lit ? sienna : wood.darker (over ? 0.28f : 0.14f)); g.fillPath (dab); g.setColour (deep.withAlpha (lit ? 1.0f : 0.55f)); g.strokePath (dab, juce::PathStrokeType (lit ? 2.6f : 1.6f));
                if (lit) { g.setColour (paper.withAlpha (0.75f)); cutLine (g, { c.x - 13, c.y - 5 }, { c.x + 5, c.y - 10 }, 3.0f); }
                g.setColour (deep.withAlpha (lit ? 1.0f : 0.8f)); g.setFont (lit ? labelBold (16) : label (16)); g.drawText (t, b.withTop (46), juce::Justification::centredTop, false);
            };
        }
        on.setBounds (283, 392, 84, 76);                         // the thumb hole
        on.draw = [] (juce::Graphics& g, Box b, const juce::String&, bool lit, bool over)
        {
            b = b.reduced (4); g.setColour (lit ? umberC.darker (0.5f) : umberC.darker (0.2f)); g.fillEllipse (b); g.setColour (deep); g.drawEllipse (b, 3.0f);
            const auto lamp = b.withSizeKeepingCentre (14, 14).translated (0, -13); g.setColour (lit ? juce::Colour (0xffffc24a) : deep); g.fillEllipse (lamp); if (lit) { g.setColour (juce::Colour (0x44ffc24a)); g.fillEllipse (lamp.expanded (6)); } g.setColour (deep); g.drawEllipse (lamp, 1.5f);
            g.setColour (paper.withAlpha (over ? 1.0f : 0.92f)); g.setFont (script (28)); g.drawText (lit ? "On" : "Off", b.translated (0, 12), juce::Justification::centred, false);
        };
        open();
    }
private:
    void drawBack (juce::Graphics& g) override
    {
        g.fillAll (umberC); juce::Random rng (7);                // brushed-on ground colour
        for (int i = 0; i < 420; ++i) { const float x = rng.nextFloat() * 900 - 60, y = rng.nextFloat() * 580, l = 60 + rng.nextFloat() * 180; g.setColour ((i % 2 ? umberC.darker (0.35f) : umberC.brighter (0.18f)).withAlpha (0.35f)); cutLine (g, { x, y }, { x + l, y + rng.nextFloat() * 4 - 2 }, 1.0f + rng.nextFloat() * 1.8f); }
        const auto board = palette(); g.setColour (deep.withAlpha (0.5f)); g.fillPath (board, juce::AffineTransform::translation (5, 8)); g.setColour (wood); g.fillPath (board);
        { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (board); for (int i = 0; i < 42; ++i) { const float y = 180.0f + 9.0f * (float) i; juce::Path l; l.startNewSubPath (230, y + 10); l.cubicTo (420, y - 22 + rng.nextFloat() * 10, 640, y + 26, 880, y - 6 + rng.nextFloat() * 10); g.setColour (wood.darker (0.3f).withAlpha (0.35f)); g.strokePath (l, juce::PathStrokeType (0.8f + rng.nextFloat())); } }
        g.setColour (deep); g.strokePath (board, juce::PathStrokeType (3.2f));
        g.setColour (paper); g.setFont (script (66)); g.drawText ("Burnt Umber", Box (30, 6, 400, 66), juce::Justification::centredLeft, false);
        g.setFont (label (17)); g.drawFittedText (proc.spec.tagline, 36, 238, 190, 70, juce::Justification::topLeft, 3); drawMaker (g, 30, 536, 26, paper);
    }
    void drawPicture (juce::Graphics& g) override
    {
        // a tube of paint, and the stroke it leaves: longer and heavier as you dig in, browner as the drive goes up
        const bool lit = get ("bypass") < 0.5f; const float drive = get ("drive") * 0.1f, much = lit ? 0.12f + 0.88f * swell : 0.0f; const auto paint = pigment (drive);
        const float x0 = 214, x1 = x0 + 70 + 530 * much, mid = 62;
        if (lit)
        {
            juce::Path s; const int n = 150; juce::Array<P> low;
            auto rough = [] (float v, float seed) { return std::sin (v * 41 + seed) * 0.5f + std::sin (v * 97 + seed * 2) * 0.3f + std::sin (v * 211 + seed * 3) * 0.2f; };
            for (int i = 0; i <= n; ++i)                         // straight and thick, with a dry, ragged edge
            {
                const float t = (float) i / (float) n, x = x0 + (x1 - x0) * t, y = mid + 9 * std::sin (t * 7 + phase * 0.5f) * t, w = 9 + 27 * much * std::pow (std::sin (juce::jmin (1.0f, 0.05f + t * 2.2f) * 1.571f), 0.7f), dry = 0.4f + 3.2f * t * t;
                if (i) s.lineTo (x, y - w - dry * rough (t, 1)); else s.startNewSubPath (x, y - w);
                low.add ({ x, y + w + dry * rough (t, 4) });
            }
            {   // the far end, where the bristles lifted off one by one
                const float y = mid + 9 * std::sin (7 + phase * 0.5f), w = 9 + 27 * much; const int tips = 9;
                for (int k = 0; k < tips; ++k) { const float v = -1 + 2 * ((float) k + 0.5f) / (float) tips, out = (12 + 46 * much) * (0.55f + 0.45f * std::sin ((float) k * 2.4f + 0.7f)) * (1 - 0.45f * v * v), half = w / (float) tips; s.lineTo (x1 + out * 0.55f, y + v * w - half * 0.7f); s.lineTo (x1 + out, y + v * w); s.lineTo (x1 + out * 0.5f, y + v * w + half * 0.7f); if (k < tips - 1) s.lineTo (x1 + 2, y + v * w + half); }
            }
            for (int i = low.size(); --i >= 0;) s.lineTo (low[i]);
            s.closeSubPath(); g.setColour (deep.withAlpha (0.45f)); g.fillPath (s, juce::AffineTransform::translation (2, 6)); g.setColour (paint); g.fillPath (s);
            { juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (s); for (int k = 0; k < 13; ++k) { juce::Path l; const float from = 0.03f * (float) (k * 5 % 7), to = 1.0f + 0.05f * (float) (k * 3 % 5); for (int i = 0; i <= n; ++i) { const float t = from + (to - from) * (float) i / (float) n, x = x0 + (x1 - x0) * t, y = mid + 9 * std::sin (t * 7 + phase * 0.5f) * t + ((float) k - 6) * (1.6f + 4.2f * much) + 0.9f * std::sin (t * 13 + (float) k); if (i) l.lineTo (x, y); else l.startNewSubPath (x, y); } g.setColour ((k % 2 ? paint.darker (0.5f) : paint.brighter (0.4f)).withAlpha (0.7f)); g.strokePath (l, juce::PathStrokeType (0.8f + (k % 3 == 0 ? 2.0f : 0.8f) * much)); } }
            g.setColour (deep); g.strokePath (s, juce::PathStrokeType (2.0f));
        }
        juce::Path body; body.startNewSubPath (24, 26); body.lineTo (24, 98); body.quadraticTo (110, 104, 168, 90); body.lineTo (182, 78); body.lineTo (182, 46); body.lineTo (168, 34); body.quadraticTo (110, 20, 24, 26); body.closeSubPath();
        g.setColour (tin); g.fillPath (body); g.setColour (deep.withAlpha (0.7f)); hatch (g, body, 4, 0.0f, 0.22f, 0.4f); juce::Path wrap; wrap.startNewSubPath (58, 24); wrap.quadraticTo (110, 22, 156, 32); wrap.lineTo (156, 92); wrap.quadraticTo (110, 102, 58, 100); wrap.closeSubPath(); g.setColour (paper); g.fillPath (wrap); g.setColour (deep); g.strokePath (wrap, juce::PathStrokeType (1.6f)); g.strokePath (body, juce::PathStrokeType (2.8f));
        g.setColour (paint); g.fillRect (59, 70, 96, 18); g.setColour (deep); g.setFont (labelBold (15)); g.drawText ("Oil Colour", Box (58, 36, 98, 16), juce::Justification::centred, false); g.setFont (label (14)); g.drawText ("No. 41", Box (58, 52, 98, 15), juce::Justification::centred, false);
        juce::Path fold; fold.addRoundedRectangle (14.0f, 20.0f, 14.0f, 84.0f, 3.0f); g.setColour (tin.darker (0.2f)); g.fillPath (fold); g.setColour (deep); g.strokePath (fold, juce::PathStrokeType (2.4f));
        juce::Path neck; neck.addRoundedRectangle (182.0f, 49.0f, 34.0f, 26.0f, 3.0f); g.setColour (tin.brighter (0.3f)); g.fillPath (neck); g.setColour (deep); g.strokePath (neck, juce::PathStrokeType (2.4f)); for (float x : { 190.0f, 198.0f, 206.0f }) g.drawLine (x, 50, x, 74, 1.6f);
    }
};
}

juce::AudioProcessorEditor* burntumberpedal::Processor::createEditor() { return new UmberPanel (*this); }

BurntUmberProcessor::BurntUmberProcessor() : ProcessorFor (Spec { "Burnt Umber", "A warm overdrive that keeps your guitar in the middle of the picture",
        { "Drive", "Tone", "Level" }, { "How much paint. Even at 0 there is some grit; your clean guitar always stays underneath", "Darker to the left, brighter to the right", "How loud it leaves the pedal. Turn it up with little drive to push an amp" },
        "Lows", { "Classic", "More Lows" }, "Classic trims the low strings before the grit, which keeps it tight. More Lows lets them through",
        { { "First Coat", 4, 5, 7.0f, 0 }, { "Primer", 0.5f, 5.5f, 7.6f, 0 }, { "Raw Sienna", 3, 5, 6.2f, 1 }, { "Tighten the Amp", 1, 6, 8.4f, 0 }, { "Thick Impasto", 7, 4, 5.8f, 1 }, { "Lead in Oils", 8.5f, 5, 6.3f, 0 }, { "Dark Varnish", 6, 2, 6.1f, 1 }, { "All the Paint", 10, 5, 6.2f, 0 } } }) {}
