// NAM Input (Source/effects/nam) with its EQ, its level match and its panel. The amp model is a small one made here: a plain gain.
//   WorkshopNamTest                        the checks
//   WorkshopNamTest --panels DIR [NAM]     pictures of the panel (needs a screen, or xvfb-run)
//   WorkshopNamTest --study NAM            makes the light copies of a capture and says how close they are and what they cost
//   WorkshopNamTest --switch NAM           the same by way of the panel's switch, in the background
//   WorkshopNamTest --render NAM OUT       plays a capture with the EQ and match as they are when new, to compare two builds with cmp
#include "effects/nam/PluginProcessor.h"
#include <cstdio>
#include <random>

namespace
{
int fails = 0;
void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }

constexpr double fs = 48000.0;

juce::AudioBuffer<float> strums (double seconds, float level)
{
    juce::AudioBuffer<float> b (2, (int) (fs * seconds));
    std::mt19937 g (3); std::uniform_real_distribution<float> d (-1, 1);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / fs, at = std::fmod (t, 0.5);
        double s = 0;
        for (int h = 1; h < 12; ++h) s += std::sin (2 * juce::MathConstants<double>::pi * 110.0 * h * t) / h;
        const float v = level * (float) (s * std::exp (-3 * at)) + 1.0e-4f * d (g);
        b.setSample (0, i, v); b.setSample (1, i, v * 0.8f);
    }
    return b;
}

juce::AudioBuffer<float> play (NamFxProcessor& p, const juce::AudioBuffer<float>& in, int block = 512)
{
    juce::AudioBuffer<float> out (in); juce::MidiBuffer midi;
    for (int at = 0; at < in.getNumSamples(); at += block)
    {
        juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, at, juce::jmin (block, in.getNumSamples() - at));
        p.processBlock (part, midi);
    }
    return out;
}

void set (NamFxProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

bool same (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) if (a.getSample (c, i) != b.getSample (c, i)) return false;
    return true;
}

// how much louder a tone comes out, in dB
double toneDb (NamFxProcessor& p, double hz)
{
    juce::AudioBuffer<float> in (2, (int) fs);
    for (int i = 0; i < in.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i, 0.05f * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / fs));
    const auto out = play (p, in);
    const int n = in.getNumSamples() / 2;
    return juce::Decibels::gainToDecibels (out.getRMSLevel (0, n, n) / in.getRMSLevel (0, n, n));
}

struct Player
{
    explicit Player (const juce::File& nam, double rate = fs) { p.prepareToPlay (rate, 512); juce::String e; if (! p.loadModel (nam, e)) { std::printf ("FAIL  %s\n", e.toRawUTF8()); ++fails; } }
    NamFxProcessor p;
};
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto arg = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[i])); };

    if (argc > 3 && juce::String (argv[1]) == "--render")
    {
        arg (3).deleteFile();
        juce::FileOutputStream f (arg (3));
        for (float gain : { 0.0f, 7.0f })
        {
            Player a (arg (2)); set (a.p, "ingain", gain); set (a.p, "outgain", -gain);
            const auto out = play (a.p, strums (4.0, 0.2f), 480);
            for (int c = 0; c < 2; ++c) f.write (out.getReadPointer (c), (size_t) out.getNumSamples() * sizeof (float));
        }
        return 0;
    }
   #ifndef NAM_TEST_RENDER_ONLY
    if (argc > 2 && juce::String (argv[1]) == "--switch")        // the whole way: the panel's switch, the study, the file in the Light NAMs folder
    {
        Player a (arg (2)); set (a.p, "version", 1); juce::String last;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        while (! last.startsWith ("Light copy") && ! last.startsWith ("No copy") && juce::Time::getMillisecondCounterHiRes() - t0 < 900e3)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
            if (const auto n = a.p.versionNote(); n != last) last = n;
        }
        std::printf ("%.0f s: %s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000, last.toRawUTF8());
        return last.startsWith ("Light copy") ? 0 : 1;
    }
    if (argc > 2 && juce::String (argv[1]) == "--study")
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto c = lightnam::LightLibrary::copy (arg (2), [] (float) { return true; });
        std::printf ("%.0f s; light %.2f%% off, coded %.2f%% off, %d characters\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000, c.light.off * 100, c.coded.off * 100, c.toText().length());
        lightnam::VersionedNam m (lightnam::openCapture (arg (2)));
        m.give (c);
        for (int v = 0; v < 3; ++v)
        {
            m.want (v); m.Reset (fs, 256);
            const auto x = lightamp::testSignal (10.0); std::vector<float> y (256);
            const auto t = juce::Time::getMillisecondCounterHiRes();
            for (size_t i = 0; i + 256 <= x.size(); i += 256) { float* in[1] = { const_cast<float*> (x.data() + i) }; float* out[1] = { y.data() }; m.process (in, out, 256); }
            std::printf ("version %d: %.2f%% of one core\n", v, (juce::Time::getMillisecondCounterHiRes() - t) / 100.0);
        }
        return c.ok() ? 0 : 1;
    }
    juce::TemporaryFile loud (".nam");
    loud.getFile().replaceWithText (R"({"version":"0.5.4","architecture":"Linear","config":{"receptive_field":1,"bias":false},"weights":[4.0],"sample_rate":48000})");

    if (argc > 2 && juce::String (argv[1]) == "--panels")
    {
        arg (2).createDirectory();
        Player a (argc > 3 ? arg (3) : loud.getFile());
        std::unique_ptr<juce::AudioProcessorEditor> ed (a.p.createEditor());
        ed->setVisible (true);
        auto shot = [&] (const char* name, float level)
        {
            for (int i = 0; i < 12; ++i) { play (a.p, strums (0.05, level)); juce::MessageManager::getInstance()->runDispatchLoopUntil (45); }
            juce::FileOutputStream f (arg (2).getChildFile (name)); f.setPosition (0); f.truncate();
            juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), f);
        };
        set (a.p, "prebass", -4); set (a.p, "pretreble", 3); set (a.p, "postbass", 2); set (a.p, "posttreble", -5);
        shot ("both.png", 0.15f);
        set (a.p, "version", 1); shot ("light.png", 0.15f); set (a.p, "version", 0);
        set (a.p, "eqplace", NamFxProcessor::eqBefore); shot ("before-hot.png", 0.8f);
        set (a.p, "eqplace", NamFxProcessor::eqOff);    shot ("off-quiet.png", 0.01f);
        set (a.p, "eqplace", NamFxProcessor::eqBoth);
        a.p.levelsFolded = a.p.eqFolded = true; a.p.sendChangeMessage(); shot ("folded.png", 0.15f);
        a.p.editorBeingDeleted (ed.get());
        return 0;
    }

    const auto in = strums (6.0, 0.1f);
    {
        Player a (loud.getFile());
        const auto out = play (a.p, in);
        bool exact = true;
        for (int i = 0; i < in.getNumSamples(); ++i) exact = exact && out.getSample (0, i) == (in.getSample (0, i) + in.getSample (1, i)) / 2.0f * 4.0f;
        check (exact, "new knobs untouched: the sound is the bare model, bit for bit");
    }
    {
        Player a (loud.getFile()); set (a.p, "prebass", 6); set (a.p, "postbass", 6); set (a.p, "pretreble", -6);
        const double unity = 20 * std::log10 (4.0);
        set (a.p, "eqplace", NamFxProcessor::eqBoth);   const double both = toneDb (a.p, 30) - unity;
        set (a.p, "eqplace", NamFxProcessor::eqBefore); const double before = toneDb (a.p, 30) - unity, top = toneDb (a.p, 16000) - unity;
        set (a.p, "eqplace", NamFxProcessor::eqAfter);  const double after = toneDb (a.p, 30) - unity, flat = toneDb (a.p, 16000) - unity;
        set (a.p, "eqplace", NamFxProcessor::eqOff);    const double off = toneDb (a.p, 30) - unity;
        check (std::abs (before - 6) < 0.6 && std::abs (after - 6) < 0.6 && std::abs (both - before - after) < 0.05,
               "bass +6 before, after, both: " + juce::String (before, 2) + ", " + juce::String (after, 2) + ", " + juce::String (both, 2) + " dB");
        check (std::abs (top + 6) < 0.6 && std::abs (flat) < 0.05, "before and after have their own treble knobs");
        check (std::abs (off) < 1e-3, "off is off");
    }
    {   // before the model means it is what the model and the input meter get
        Player a (loud.getFile()), b (loud.getFile()); set (b.p, "prebass", 12); set (b.p, "postbass", 0);
        play (a.p, in); play (b.p, in);
        check (b.p.inPeak > a.p.inPeak * 1.2f, "the input light sees the EQ before the amp");
    }
    {
        Player a (loud.getFile()); set (a.p, "match", 1);
        play (a.p, in);
        check (! a.p.isMatching(), "Match Level has heard enough after a few seconds");
        const auto out = play (a.p, in);
        auto level = [] (const juce::AudioBuffer<float>& b) { return 10 * std::log10 ((std::pow (b.getRMSLevel (0, 0, b.getNumSamples()), 2.0) + std::pow (b.getRMSLevel (1, 0, b.getNumSamples()), 2.0)) / 2); };
        check (std::abs (level (out) - level (in)) < 0.2, "and the amp is as loud as bypass: " + juce::String (level (out) - level (in), 2) + " dB");
        play (a.p, strums (2.0, 0.02f));
        check (! a.p.isMatching(), "softer playing does not move it");

        juce::MemoryBlock state; a.p.getStateInformation (state);
        NamFxProcessor b; b.prepareToPlay (fs, 512); b.setStateInformation (state.getData(), (int) state.getSize());
        b.prepareToPlay (fs, 512); a.p.prepareToPlay (fs, 512);
        const auto x = play (a.p, in), y = play (b, in);
        check (! b.isMatching() && same (x, y), "a saved session comes back with the same sound, without listening again");

        set (a.p, "outgain", 3); play (a.p, strums (0.1, 0.1f)); check (! a.p.isMatching(), "Output Level works on top of it");
        set (a.p, "ingain", 6);  play (a.p, strums (0.1, 0.1f)); check (a.p.isMatching(), "Input Gain makes it listen again");
        play (a.p, strums (5.0, 0.0f)); check (a.p.isMatching(), "and it waits through a rest");
    }
    {   // a session saved before the EQ was there
        Player a (loud.getFile()); juce::MemoryBlock state; a.p.getStateInformation (state);
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        for (auto* c = xml->getFirstChildElement(); c != nullptr;)
        {
            auto* next = c->getNextElement(); const auto id = c->getStringAttribute ("id");
            if (id != "ingain" && id != "outgain") xml->removeChildElement (c, true);
            c = next;
        }
        for (auto* n : { "levelsFolded", "eqFolded", "matchDb" }) xml->removeAttribute (n);
        juce::AudioProcessor::copyXmlToBinary (*xml, state);
        Player b (loud.getFile()); set (b.p, "prebass", 9); set (b.p, "match", 1); play (b.p, in);
        b.p.setStateInformation (state.getData(), (int) state.getSize());
        b.p.prepareToPlay (fs, 512); a.p.prepareToPlay (fs, 512);
        check (same (play (a.p, in), play (b.p, in)), "a session from before the EQ sounds as it did");
    }
    {   // moving everything while it plays
        Player a (loud.getFile()); std::mt19937 g (1); float worst = 0; juce::MidiBuffer midi;
        const auto src = strums (4.0, 0.1f);
        for (int at = 0; at + 700 < src.getNumSamples(); at += 700)
        {
            for (auto* id : { "prebass", "premid", "pretreble", "postbass", "postmid", "posttreble" }) set (a.p, id, (float) (g() % 25) - 12.0f);
            set (a.p, "eqplace", (float) (g() % 4)); set (a.p, "match", (float) (g() % 2));
            juce::AudioBuffer<float> b (2, 700); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, src, c, at, 700);
            a.p.processBlock (b, midi);
            worst = juce::jmax (worst, b.getMagnitude (0, 700));
        }
        check (std::isfinite (worst) && worst < 60.0f, "every knob thrown about while playing: stays sane");
    }
    {   // the light copies: studied (briefly here), saved with the session, and switched to while playing
        const auto copies = lightnam::LightLibrary::copy (loud.getFile(), [] (float) { return true; }, 300);
        check (copies.ok() && copies.light.off < 0.05f && copies.coded.off < 0.05f, "a short study comes close: " + juce::String (copies.light.off * 100, 2) + "% and " + juce::String (copies.coded.off * 100, 2) + "% off");
        const auto text = copies.toText(), back = lightnam::Copies::fromText (text).toText();
        check (text == back, "copies read back as written");
        check (! lightnam::Copies::fromText (text.replace ("\"rows\":8", "\"rows\":9").replace ("\"rows\": 8", "\"rows\": 9")).ok() && ! lightnam::Copies::fromText ("junk").ok(), "damaged copies are refused");

        Player a (loud.getFile()); juce::MemoryBlock state; a.p.getStateInformation (state);
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        check (! xml->hasAttribute ("lightCopies"), "a session on the full capture carries no copies");
        xml->setAttribute ("lightCopies", text); xml->getChildByAttribute ("id", "version")->setAttribute ("value", 1);
        juce::AudioProcessor::copyXmlToBinary (*xml, state);
        auto open = [&] (NamFxProcessor& p) { p.prepareToPlay (fs, 512); p.setStateInformation (state.getData(), (int) state.getSize()); p.prepareToPlay (fs, 512); };
        NamFxProcessor b, c; open (b); open (c);
        a.p.prepareToPlay (fs, 512);
        const auto full = play (a.p, in), one = play (b, in), two = play (c, in);
        juce::AudioBuffer<float> diff (full); for (int i = 0; i < 2; ++i) diff.addFrom (i, 0, one, i, 0, one.getNumSamples(), -1.0f);
        const float off = diff.getRMSLevel (0, 0, diff.getNumSamples()) / full.getRMSLevel (0, 0, full.getNumSamples());
        check (same (one, two) && ! same (one, full) && off < 0.3f, "a session with its copies plays Light from the first note, the same each time (" + juce::String (off, 3) + ")");
        juce::MemoryBlock again; b.getStateInformation (again);
        check (juce::AudioProcessor::getXmlFromBinary (again.getData(), (int) again.getSize())->getStringAttribute ("lightCopies") == text, "and saves them again");

        set (b, "version", 0); play (b, strums (1.0, 0.1f)); a.p.prepareToPlay (fs, 512);
        const auto x = play (a.p, in), y = play (b, in);
        check (same (x, y), "back on Full it is the bare model again, bit for bit");
        juce::AudioBuffer<float> flat (2, 48000); for (int i = 0; i < 48000; ++i) for (int k = 0; k < 2; ++k) flat.setSample (k, i, 0.1f * (float) std::sin (0.01 * i));
        play (b, flat); set (b, "version", 2); const auto moved = play (b, flat);
        float step = 0; for (int i = 1; i < 48000; ++i) step = juce::jmax (step, std::abs (moved.getSample (0, i) - moved.getSample (0, i - 1)));
        check (step < 0.03f, "switching while a note sounds makes no click: largest step " + juce::String (step, 4));
    }
    {   // closing the plugin in the middle of a study
        const auto t0 = juce::Time::getMillisecondCounter();
        {
            Player a (loud.getFile()); set (a.p, "version", 1);
            for (int i = 0; i < 20; ++i) { play (a.p, strums (0.05, 0.1f)); juce::MessageManager::getInstance()->runDispatchLoopUntil (50); }
            check (a.p.versionNote().startsWith ("Studying"), "asking for a copy starts the study: " + a.p.versionNote());
        }
        check (juce::Time::getMillisecondCounter() - t0 < 6000, "and closing in the middle of it does not hang");
    }
    std::printf (fails == 0 ? "All NAM Input checks passed\n" : "%d failed\n", fails);
   #endif
    return fails != 0;
}
