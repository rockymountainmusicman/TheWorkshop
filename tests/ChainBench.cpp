// What The Workshop's chain costs, and whether a change to it changed the sound.
//   WorkshopChainBench                 CPU of an empty Workshop, common chains and every effect, at 44.1 kHz / 1024
//   WorkshopChainBench --effect ID [SECONDS]   one effect only, for a profiler
//   WorkshopChainBench --windows       CPU of the open window with each effect showing (needs a screen, or xvfb-run)
//   WorkshopChainBench --panels [DIR [ID]]  checks that every effect's panel shows in the window (needs a screen); pictures into DIR
//   WorkshopChainBench --rest DIR      each effect's output around a 100 s silence, to check that resting is not heard
//   WorkshopChainBench --effects DIR   each effect's output by itself, to compare two builds
//   WorkshopChainBench --state [SECONDS]   plays a chain while its settings are read, as a host's undo and auto save do; fails if a block
//                                      came out without its effects
//   WorkshopChainBench --patchbay DIR  checks the routing the patchbay makes, and draws it into DIR (needs a screen)
//   WorkshopChainBench --renamed VST3  a session that knows this VST3 by an old name still loads it (not The Workshop itself)
//   WorkshopChainBench --mute [DIR]    checks the Mute button: silent, no click, and back bit for bit; a picture into DIR (needs a screen)
//   WorkshopChainBench --irs DIR       a session with five IRs in SpaceWheel: makes DIR/session.bin if it is not there, then opens it and
//                                      writes how it sounds as DIR/opened.f32. Make the session with an old build, open it with a new one
//   WorkshopChainBench --render DIR    writes the output of a set of rigs as raw floats; compare two builds with cmp
#include "PluginProcessor.h"
#include "PatchbayView.h"
#include "effects/spacewheel/PluginProcessor.h"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <random>
#include <set>
#include <thread>

namespace
{
constexpr double kRate = 44100.0;

juce::AudioBuffer<float> material (int n)          // plucked notes with pauses, a different one on each side, and a little noise
{
    juce::AudioBuffer<float> b (2, n);
    std::mt19937 g (7); std::uniform_real_distribution<float> d (-1, 1);
    for (int c = 0; c < 2; ++c)
    {
        double ph = 0;
        for (int i = 0; i < n; ++i)
        {
            const int step = (int) (kRate * 0.3), k = i / step, at = i % step;
            const double f = 82.4 * std::pow (2.0, ((k * 5 + c * 7) % 24) / 12.0);
            ph += f / kRate;
            const double env = k % 8 == 7 ? 0.0 : std::exp (-at / (kRate * 0.12));
            const double s = 2.0 * (ph - std::floor (ph)) - 1.0;
            b.setSample (c, i, (float) (0.35 * env * s) + 0.0005f * d (g));
        }
    }
    return b;
}

// microseconds per block over the middle of the run, best of three
double cost (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in, int block, double seconds)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> b (2, block);
    double best = 1e9;
    for (int run = 0; run < 3; ++run)
    {
        const int blocks = (int) (seconds * kRate / block);
        double total = 0;
        for (int i = 0; i < blocks; ++i)
        {
            const int at = (i * block) % (in.getNumSamples() - block);
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, at, block);
            const auto t0 = std::chrono::steady_clock::now();
            p.processBlock (b, midi);
            total += std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count();
        }
        best = std::min (best, total / blocks);
    }
    return best;
}

void line (const juce::String& name, double us, int block)
{
    std::printf ("%-44s %9.2f us  %7.3f %%\n", name.toRawUTF8(), us, 100.0 * us / (block / kRate * 1e6));
    std::fflush (stdout);
}

// Some effects open differently than they used to. This gives one the settings it opened with before, written the way they were
// saved then, so builds can be compared and old rigs are checked at the same time.
void openAsBefore (juce::AudioProcessor& p, const juce::String& id)
{
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
    if (xml == nullptr) return;
    auto value = [&] (const char* name, double v) { if (auto* e = xml->getChildByAttribute ("id", name)) e->setAttribute ("value", v); };
    if (id == "uf76")               // had only the optical circuit
    {
        for (auto* gone : { "model", "allbuttons", "coloronly" }) xml->removeChildElement (xml->getChildByAttribute ("id", gone), true);
        value ("color", 0.3);
    }
    else if (id == "king")          // had a louder volume knob
    {
        for (auto* gone : { "volumescale", "kept1", "kept2" }) xml->removeAttribute (gone);
        value ("vol1", 0.5); value ("vol2", 0.5);
    }
    else if (id == "horseman") value ("volume", 0.7);
    else return;
    juce::AudioProcessor::copyXmlToBinary (*xml, mb);
    p.setStateInformation (mb.getData(), (int) mb.getSize());
}

int add (WorkshopProcessor& w, int chain, const char* id)
{
    EffectType t; if (! effectFromId (id, t)) { std::printf ("no effect %s\n", id); std::exit (1); }
    const int at = w.addEffect (chain, t);
    if (auto* s = w.getSlot (chain, at)) openAsBefore (*s->proc, id);
    return at;
}
void param (WorkshopProcessor& w, const char* id, float v) { auto* p = w.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); }

// The rigs below were written when every lane started on the input and sent before its fader; this keeps them comparable.
void allOnInput (WorkshopProcessor& w) { for (int i = 0; i < wslane::kNumLanes; ++i) { w.getLane (i).from = wslane::kFromInput; w.getLane (i).postFader = false; } }

using Setup = std::function<void (WorkshopProcessor&)>;
struct Rig { const char* name; Setup setup; };
const std::vector<Rig>& rigs()
{
    static const std::vector<Rig> r {
        { "empty", [] (auto&) {} },
        { "empty-gate", [] (auto& w) { param (w, "gate", 1); } },
        { "empty-master-6", [] (auto& w) { param (w, "master", -6); } },
        { "empty-mix50", [] (auto& w) { param (w, "mix", 50); } },
        { "empty-bypass", [] (auto& w) { param (w, "bypass", 1); } },
        { "empty-laneA-pan", [] (auto& w) { w.getLane (0).pan = 0.5f; w.getLane (0).levelDb = -3.0f; } },
        { "empty-laneA-align", [] (auto& w) { w.getLane (0).alignMs = 5.0f; } },
        { "empty-laneA-muted", [] (auto& w) { w.getLane (0).mute = true; } },
        { "empty-laneB-to-mix", [] (auto& w) { w.getLane (1).out = wslane::outMix; } },
        { "one-king", [] (auto& w) { add (w, 0, "king"); } },
        { "one-king-bypassed", [] (auto& w) { w.setSlotBypass (0, add (w, 0, "king"), true); } },
        { "all-bypassed", [] (auto& w) { for (auto* id : { "king", "quiet", "the80s", "darkone" }) w.setSlotBypass (0, add (w, 0, id), true); w.setSlotBypass (1, add (w, 1, "steward"), true); } },
        // no tuner in here: it opens muted, and the effects after it would only be measured on silence
        { "guitar-chain", [] (auto& w) { for (auto* id : { "king", "bulbs", "g7", "the80s" }) add (w, 0, id); add (w, 1, "darkone"); add (w, 1, "steward"); } },
        { "lanes-split", [] (auto& w)
            {
                add (w, 0, "king");
                add (w, 2, "bulbs"); add (w, 3, "quiet"); add (w, 4, "wyde"); add (w, 1, "steward");
                for (int k : { 1, 2 }) { w.getLane (k).from = wslane::fromLane (0); w.getLane (k).pan = k == 1 ? -0.64f : 0.64f; w.getLane (k).postFader = true; }
                w.getLane (3).from = wslane::fromLane (1) | wslane::fromLane (2);
            } },
        { "sides", [] (auto& w) { const int a = add (w, 0, "quiet"); w.setSlotSide (0, a, wsroute::leftOnly); const int b = add (w, 0, "king"); w.setSlotSide (0, b, wsroute::monoPan); w.setSlotPan (0, b, 0.3f); w.setSlotAlign (0, b, 3.0f); w.setSlotInvert (0, b, true); } },
        { "bus-off", [] (auto& w) { add (w, 0, "king"); add (w, 1, "quiet"); param (w, "buson", 0); } },
    };
    return r;
}
}

// sound, a long silence (effects rest), and sound again
juce::AudioBuffer<float> withSilence (const juce::AudioBuffer<float>& a)
{
    const int n = a.getNumSamples(), gap = (int) (kRate * 100);
    juce::AudioBuffer<float> b (2, 2 * n + gap); b.clear();
    for (int c = 0; c < 2; ++c) { b.copyFrom (c, 0, a, c, 0, n); b.copyFrom (c, n + gap, a, c, 0, n); }
    return b;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const int block = 1024;
    const auto audio = material ((int) (kRate * 6));

    if (argc > 2 && juce::String (argv[1]) == "--render")
    {
        const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        dir.createDirectory();
        for (auto& rig : rigs())
        {
            WorkshopProcessor w;
            w.setPlayConfigDetails (2, 2, kRate, block);
            allOnInput (w); rig.setup (w);
            w.prepareToPlay (kRate, block);
            juce::MidiBuffer midi;
            auto out = audio;
            const int sizes[] = { 1024, 1024, 64, 333, 1024, 1, 2500 };      // hosts vary their blocks; one is over the prepared size
            for (int at = 0, k = 0; at < out.getNumSamples(); ++k)
            {
                const int n = juce::jmin (sizes[k % 7], out.getNumSamples() - at);
                float* p[2] = { out.getWritePointer (0, at), out.getWritePointer (1, at) };
                juce::AudioBuffer<float> b (p, 2, n);
                w.processBlock (b, midi);
                if (k == 90) { w.getLane (0).levelDb = w.getLane (0).levelDb.load() - 4.0f; }                 // moves while playing
                if (k == 140) w.getLane (0).levelDb = w.getLane (0).levelDb.load() + 4.0f;
                if (k == 180) add (w, 0, "wyde");                                                            // an effect goes in, and out again
                if (k == 220) w.removeSlot (0, w.getNumSlots (0) - 1);
                at += n;
            }
            auto f = dir.getChildFile (juce::String (rig.name) + ".f32");
            f.deleteFile();
            juce::FileOutputStream o (f);
            for (int c = 0; c < 2; ++c) o.write (out.getReadPointer (c), sizeof (float) * (size_t) out.getNumSamples());
        }
        return 0;
    }

    if (argc > 1 && juce::String (argv[1]) == "--blend")      // --blend: the dry / wet blend, with and without Bookends
    {
        int bad = 0;
        auto check = [&] (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); bad += ok ? 0 : 1; };
        auto run = [&] (const std::vector<const char*>& ids, float wet, bool bookends, float master, int& latency, int inputs = 2)
        {
            WorkshopProcessor w;
            w.setPlayConfigDetails (inputs, 2, kRate, block);
            for (auto* id : ids) add (w, 0, id);
            param (w, "mix", wet); param (w, "master", master); param (w, umberfield::Bookends::switchId, bookends ? 1.0f : 0.0f);
            w.prepareToPlay (kRate, block);
            latency = w.getLatencySamples();
            juce::MidiBuffer midi; juce::AudioBuffer<float> out (2, block * 200);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, audio, inputs == 1 ? 0 : c, 0, out.getNumSamples());
            for (int at = 0; at < out.getNumSamples(); at += block)
            {
                float* p[2] = { out.getWritePointer (0, at), out.getWritePointer (1, at) };
                juce::AudioBuffer<float> b (p, 2, block); w.processBlock (b, midi);
            }
            return out;
        };
        const int from = block * 40, to = block * 200;
        auto worst = [&] (auto&& a, auto&& b) { float d = 0; for (int c = 0; c < 2; ++c) for (int i = from; i < to; ++i) d = juce::jmax (d, std::abs (a (c, i) - b (c, i))); return d; };
        for (int k = 0; k < kNumEffects; ++k)
        {
            const char* id = effectInfo ((EffectType) k).id;
            const std::vector<const char*> rig { id };
            int late = 0;
            const auto wet = run (rig, 100, false, -3, late), dry = run (rig, 0, false, -3, late);
            const float g = juce::Decibels::decibelsToGain (-3.0f);
            const float off = worst ([&] (int c, int i) { return dry.getSample (c, i); }, [&] (int c, int i) { return g * audio.getSample (c, i - late); });
            // how far the plugin's sound sits from where it says it is: the peak of the cross-correlation
            double top = 0; int lag = 0;
            for (int d = -64; d <= 64; ++d)
            {
                double s = 0; for (int i = from; i < to - 64; ++i) s += (double) wet.getSample (0, i + d) * dry.getSample (0, i);
                if (std::abs (s) > top) { top = std::abs (s); lag = d; }
            }
            check (off < 1e-6f, juce::String (id) + ": 0 % is the dry input, " + juce::String (late) + " samples later like the plugin; the plugin's own sound is at " + juce::String (lag));
        }
        for (int inputs : { 2, 1 }) for (const bool empty : { true, false })
        {
            const std::vector<const char*> rig = empty ? std::vector<const char*> {} : std::vector<const char*> { "king", "wyde" };
            const juce::String name = juce::String (empty ? "empty rack" : "two effects") + (inputs == 1 ? ", mono in" : "") + ", Bookends on: ";
            int late = 0;
            const auto wet = run (rig, 100, true, 0, late, inputs), dry = run (rig, 0, true, 0, late, inputs), half = run (rig, 50, true, 0, late, inputs);
            const int src = inputs == 1 ? 0 : 1;
            const float off = worst ([&] (int c, int i) { return dry.getSample (c, i); }, [&] (int c, int i) { return audio.getSample (c * src, i - late - 1); });
            check (off < 1e-6f, name + "0 % is the untouched input");
            check (worst ([&] (int c, int i) { return half.getSample (c, i); }, [&] (int c, int i) { return 0.5f * (wet.getSample (c, i) + dry.getSample (c, i)); }) < 1e-5f, name + "50 % is half of each");
            if (! empty) continue;
            check (worst ([&] (int c, int i) { return wet.getSample (c, i); }, [&] (int c, int i) { return dry.getSample (c, i); }) > 1e-4f, name + "100 % goes through Bookends");
            // treble kept in the blend: the energy around a quarter of the sample rate (11 kHz) against the dry's
            double a = 0, b = 0; for (int i = from; i < to; ++i) { a += std::pow (half.getSample (0, i) - half.getSample (0, i - 2), 2); b += std::pow (dry.getSample (0, i) - dry.getSample (0, i - 2), 2); }
            check (std::abs (10 * std::log10 (a / b)) < 0.3, name + "the blend keeps its treble (" + juce::String (10 * std::log10 (a / b), 2) + " dB)");
        }
        return bad == 0 ? 0 : 1;
    }

    if (argc > 1 && juce::String (argv[1]) == "--mute")
    {
        int bad = 0;
        auto check = [&] (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); bad += ok ? 0 : 1; };
        auto settle = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (300); };
        for (const char* setup : { "empty", "king", "bypass all" })
        {
            // a and b play the same; only b is muted, in the middle
            WorkshopProcessor a, b;
            for (auto* w : { &a, &b })
            {
                w->setPlayConfigDetails (2, 2, kRate, block);
                if (juce::String (setup) != "empty") add (*w, 0, "king");
                if (juce::String (setup) == "bypass all") param (*w, "bypass", 1.0f);
                w->prepareToPlay (kRate, block);
            }
            juce::MidiBuffer midi;
            bool silent = true, same = true, inputSeen = false; float jump = 0.0f, jumpRef = 0.0f, lastA = 0.0f, lastB = 0.0f;
            const int blocks = 120, on = 40, off = 80;
            for (int k = 0; k < blocks; ++k)
            {
                if (k == on) param (b, "mute", 1.0f);
                if (k == off) param (b, "mute", 0.0f);
                juce::AudioBuffer<float> x (2, block);
                for (int c = 0; c < 2; ++c)       // a steady 110 Hz, so a step in the output is a click
                    for (int i = 0; i < block; ++i)
                        x.setSample (c, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 110.0 * (k * block + i) / kRate));
                juce::AudioBuffer<float> y (x);
                a.processBlock (x, midi);
                b.inPeak1 = 0.0f; b.processBlock (y, midi);
                if (k > on && k < off) { silent = silent && y.getMagnitude (0, block) == 0.0f; inputSeen = b.inPeak1.load() > 0.1f; }
                if (k < on || k > off + 1)
                    for (int c = 0; c < 2; ++c)
                        same = same && std::memcmp (x.getReadPointer (c), y.getReadPointer (c), sizeof (float) * (size_t) block) == 0;
                for (int i = 0; i < block; ++i)
                {
                    jumpRef = juce::jmax (jumpRef, std::abs (x.getSample (0, i) - lastA)); lastA = x.getSample (0, i);
                    jump    = juce::jmax (jump,    std::abs (y.getSample (0, i) - lastB)); lastB = y.getSample (0, i);
                }
            }
            const juce::String n = juce::String (setup) + ": ";
            check (silent, n + "silent while muted");
            check (inputSeen, n + "the input meter still moves");
            check (same, n + "the same samples before and after");
            check (jump <= jumpRef * 1.05f, n + "no click (largest step " + juce::String (jump, 4) + ", unmuted " + juce::String (jumpRef, 4) + ")");
        }
        {
            auto muted = [] (WorkshopProcessor& w) { return w.apvts.getRawParameterValue ("mute")->load() > 0.5f; };
            WorkshopProcessor w; param (w, "mute", 1.0f); param (w, "master", -6.0f);
            juce::MemoryBlock session; w.getStateInformation (session);
            juce::TemporaryFile rig (".wrig"); w.saveRigFile (rig.getFile());
            WorkshopProcessor s; s.setStateInformation (session.getData(), (int) session.getSize()); settle();
            check (muted (s), "a session keeps Mute on");
            WorkshopProcessor r; r.loadRigFile (rig.getFile()); settle();
            check (! muted (r) && std::abs (r.apvts.getRawParameterValue ("master")->load() + 6.0f) < 0.06f, "a rig saved while muted loads sounding, with its other settings");
            WorkshopProcessor plain; plain.saveRigFile (rig.getFile());
            auto old = rig.getFile().loadFileAsString();               // a rig from before there was a Mute
            const int at = old.indexOf ("<PARAM id=\"mute\"");
            check (at >= 0, "the rig file holds the settings");
            if (at >= 0) rig.getFile().replaceWithText (old.substring (0, at) + old.substring (at).fromFirstOccurrenceOf ("/>", false, false));
            w.loadRigFile (rig.getFile()); settle();
            check (muted (w), "an older rig loaded while muted stays muted");
        }
        if (argc > 2)
        {
            const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]); dir.createDirectory();
            WorkshopProcessor w; w.setPlayConfigDetails (2, 2, kRate, block); w.prepareToPlay (kRate, block);
            add (w, 0, "king");
            std::unique_ptr<juce::AudioProcessorEditor> ed (w.createEditorIfNeeded());
            ed->setSize (1400, 910); ed->addToDesktop (juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowAppearsOnTaskbar); ed->setVisible (true); settle();
            std::function<juce::TextButton* (juce::Component&)> find = [&] (juce::Component& c) -> juce::TextButton*
            {
                for (auto* k : c.getChildren())
                {
                    if (auto* t = dynamic_cast<juce::TextButton*> (k)) if (t->getButtonText() == "Mute" && t->isShowing()) return t;
                    if (auto* t = find (*k)) return t;
                }
                return nullptr;
            };
            auto* button = find (*ed);
            check (button != nullptr, "the window has a Mute button");
            if (button != nullptr) { button->triggerClick(); settle(); }
            check (w.apvts.getRawParameterValue ("mute")->load() > 0.5f, "clicking it mutes");
            auto f = dir.getChildFile ("mute.png"); f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), o);
        }
        return bad == 0 ? 0 : 1;
    }

    if (argc > 2 && juce::String (argv[1]) == "--patchbay")   // --patchbay DIR: pictures of the patchbay and its mixer, and of a rig with a split
    {
        const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        dir.createDirectory();
        WorkshopProcessor w;
        w.setPlayConfigDetails (2, 2, kRate, block);
        w.prepareToPlay (kRate, block);
        WorkshopPatchbayView v (w);
        v.setBounds (0, 0, 976, 680);
        v.addToDesktop (0); v.setVisible (true);
        juce::MidiBuffer midi;
        auto shot = [&] (const char* name)
        {
            for (int at = 0; at + block < audio.getNumSamples() / 4; at += block)
            {
                juce::AudioBuffer<float> b (2, block);
                for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, audio, c, at, block);
                w.processBlock (b, midi);
            }
            v.refresh();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            auto f = dir.getChildFile (juce::String (name) + ".png"); f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), o);
        };
        int bad = 0;
        auto check = [&] (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "ok   " : "WRONG", what); if (! ok) ++bad; };
        constexpr int mixTo = WorkshopPatchbayView::kMix;
        shot ("1-new");
        check (v.isConnected (-1, 0) && ! v.isConnected (-1, 1) && ! v.isConnected (-1, 2) && ! v.isConnected (-1, 3), "only lane A starts on the input");
        add (w, 0, "king"); add (w, 2, "bulbs"); add (w, 3, "wyde"); add (w, 4, "the80s");
        v.refresh();
        check (! v.isConnected (-1, 1) && ! v.isConnected (0, 1), "an effect in lane B does not connect it");
        v.connect (0, 1, true); v.connect (0, 2, true);
        check (v.isConnected (0, 1) && v.isConnected (0, 2) && v.isConnected (0, mixTo), "A feeds B and C and still goes to the mix");
        v.connect (1, 3, true); v.connect (2, 3, true);
        for (int k : { 0, 1, 2 }) v.connect (k, mixTo, false);
        w.getLane (1).pan = -1.0f; w.getLane (2).pan = 1.0f;
        check (v.isConnected (1, 3) && v.isConnected (2, 3) && v.isConnected (3, mixTo) && ! v.isConnected (1, mixTo), "B and C feed D, and only D goes to the mix");
        check (! v.canConnect (3, 0) && ! v.canConnect (-1, mixTo), "no loops, and the input has no cable to the mix");
        w.getLane (3).cableMode[2] = wslane::monoSum;
        shot ("2-split");
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (w.createEditor());
            ed->addToDesktop (0); ed->setVisible (true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            auto f = dir.getChildFile ("4-window.png"); f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), o);
        }
        juce::MemoryBlock state; w.getStateInformation (state);
        WorkshopProcessor w2; w2.setStateInformation (state.getData(), (int) state.getSize());
        bool same = true;
        for (int i = 0; i < wslane::kNumLanes; ++i)
        {
            const auto a = w.getLane (i).mix(), c = w2.getLane (i).mix();
            same = same && a.from == c.from && a.out == c.out && a.pan == c.pan && a.postFader == c.postFader && a.mixMode == c.mixMode;
            for (int k = 0; k <= wslane::kNumLanes; ++k) same = same && a.cableMode[k] == c.cableMode[k];
        }
        check (same, "the routing comes back with the session");
        {
            // a session from before cables had modes: B on the right input, sending before its fader
            juce::XmlElement old ("WorkshopState");
            auto* e = old.createNewChildElement ("Lane");
            e->setAttribute ("index", 1); e->setAttribute ("input", (int) wslane::rightIn); e->setAttribute ("from", 1); e->setAttribute ("pan", 0.5);
            juce::MemoryBlock mb; juce::AudioProcessor::copyXmlToBinary (old, mb);
            WorkshopProcessor w3; w3.setStateInformation (mb.getData(), (int) mb.getSize());
            const auto b = w3.getLane (1).mix();
            check (b.cableMode[0] == wslane::rightIn && b.input == wslane::both && b.from == wslane::kFromInput && ! b.postFader && b.pan == 0.5f
                   && b.mixMode == wslane::both && b.mixLevelDb == 0.0f, "an older session keeps its input side and routing");
        }
        {
            WorkshopProcessor w4; WorkshopPatchbayView e (w4);
            e.connect (0, 1, true); e.connect (1, 3, true);
            check (w4.getLane (1).out.load() != wslane::outMix, "wiring an empty lane does not add a dry copy to the mix");
        }
        for (int k : { 0, 1, 2 }) v.connect (k, mixTo, true);
        w.getLane (1).mixPan = -0.64f; w.getLane (2).mixPan = 0.64f; w.getLane (1).mixLevelDb = -6.0f; w.getLane (0).mixMute = true;
        v.setMixerShown (true);
        shot ("3-mixer");
        return bad;
    }

    if (argc > 2 && juce::String (argv[1]) == "--effects")    // --effects DIR: each effect by itself, as it opens
    {
        const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        dir.createDirectory();
        for (int i = 0; i < kNumEffects; ++i)
        {
            auto e = createEffect ((EffectType) i);
            openAsBefore (*e, effectInfo ((EffectType) i).id);
            e->setPlayConfigDetails (2, 2, kRate, block);
            e->prepareToPlay (kRate, block);
            juce::MidiBuffer midi;
            auto out = audio;
            for (int at = 0; at < out.getNumSamples(); at += block)
            {
                float* p[2] = { out.getWritePointer (0, at), out.getWritePointer (1, at) };
                juce::AudioBuffer<float> b (p, 2, juce::jmin (block, out.getNumSamples() - at));
                e->processBlock (b, midi);
            }
            auto f = dir.getChildFile (juce::String (effectInfo ((EffectType) i).id) + ".f32");
            f.deleteFile();
            juce::FileOutputStream o (f);
            for (int c = 0; c < 2; ++c) o.write (out.getReadPointer (c), sizeof (float) * (size_t) out.getNumSamples());
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[1]) == "--irs")        // --irs DIR: an old session that holds its own IRs
    {
        const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        dir.createDirectory();
        const auto session = dir.getChildFile ("session.bin");
        auto wheelOf = [] (WorkshopProcessor& w) { auto* s = w.getSlot (0, 0); return s == nullptr ? nullptr : dynamic_cast<SpaceWheelProcessor*> (s->proc.get()); };
        auto play = [&] (WorkshopProcessor& w)
        {
            juce::MidiBuffer midi;
            auto out = audio;
            for (int at = 0; at < out.getNumSamples(); at += block)
            {
                float* p[2] = { out.getWritePointer (0, at), out.getWritePointer (1, at) };
                juce::AudioBuffer<float> b (p, 2, juce::jmin (block, out.getNumSamples() - at));
                w.processBlock (b, midi);
            }
            return out;
        };
        if (! session.existsAsFile())
        {
            WorkshopProcessor w;
            w.setPlayConfigDetails (2, 2, kRate, block);
            add (w, 0, "spacewheel");
            w.prepareToPlay (kRate, block);
            for (int slot = 0; slot < SpaceWheelProcessor::numSlots; ++slot)          // five short rooms, each with a sound of its own
            {
                const int n = (int) (48000 * (0.2 + 0.15 * slot));
                juce::AudioBuffer<float> ir (2, n);
                std::mt19937 g ((unsigned) slot + 1); std::uniform_real_distribution<float> d (-1, 1);
                for (int c = 0; c < 2; ++c) { float lp = 0; for (int i = 0; i < n; ++i) { lp += (0.15f + 0.17f * (float) slot) * (d (g) - lp); ir.setSample (c, i, lp * std::exp (-6.0f * (float) i / (float) n)); } }
                const auto f = dir.getChildFile ("Room " + juce::String (slot + 1) + ".wav"); f.deleteFile();
                {
                    std::unique_ptr<juce::AudioFormatWriter> wr (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (f), 48000, 2, 24, {}, 0));
                    wr->writeFromAudioSampleBuffer (ir, 0, n);
                }
                juce::String error;
                if (! wheelOf (w)->loadIrFile (slot, f, error)) { std::printf ("FAIL  %s\n", error.toRawUTF8()); return 1; }
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);
            juce::MemoryBlock mb; w.getStateInformation (mb);
            session.replaceWithData (mb.getData(), mb.getSize());
            for (int slot = 0; slot < SpaceWheelProcessor::numSlots; ++slot) dir.getChildFile ("Room " + juce::String (slot + 1) + ".wav").deleteFile();
        }
        juce::MemoryBlock mb; session.loadFileAsData (mb);
        WorkshopProcessor w;
        w.setPlayConfigDetails (2, 2, kRate, block);
        w.setStateInformation (mb.getData(), (int) mb.getSize());
        w.prepareToPlay (kRate, block);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (3000);          // the IRs are worked out in the background
        auto* wheel = wheelOf (w);
        if (wheel == nullptr) { std::printf ("FAIL  no SpaceWheel in the session\n"); return 1; }
        bool all = true;
        for (int slot = 0; slot < SpaceWheelProcessor::numSlots; ++slot) { all = all && wheel->hasIr (slot); std::printf ("      slot %d: %s\n", slot + 1, wheel->getSlotName (slot).toRawUTF8()); }
        std::printf ("%s  the session opens with its five IRs\n", all ? "ok  " : "FAIL");
        const auto out = play (w);
        const auto f = dir.getChildFile ("opened.f32"); f.deleteFile();
        juce::FileOutputStream o (f);
        for (int c = 0; c < 2; ++c) o.write (out.getReadPointer (c), sizeof (float) * (size_t) out.getNumSamples());
        return all ? 0 : 1;
    }

    if (argc > 2 && juce::String (argv[1]) == "--rest")       // --rest DIR: each effect in a Workshop with a 100 s silence in the middle
    {
        const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        dir.createDirectory();
        for (int i = 0; i < kNumEffects; ++i)
        {
            WorkshopProcessor w;
            w.setPlayConfigDetails (2, 2, kRate, block);
            w.addEffect (0, (EffectType) i);
            w.prepareToPlay (kRate, block);
            juce::MidiBuffer midi;
            auto out = withSilence (audio);
            for (int at = 0; at < out.getNumSamples(); at += block)
            {
                float* p[2] = { out.getWritePointer (0, at), out.getWritePointer (1, at) };
                juce::AudioBuffer<float> b (p, 2, juce::jmin (block, out.getNumSamples() - at));
                w.processBlock (b, midi);
            }
            auto f = dir.getChildFile (juce::String (effectInfo ((EffectType) i).id) + ".f32");
            f.deleteFile();
            juce::FileOutputStream o (f);
            for (int c = 0; c < 2; ++c) o.write (out.getReadPointer (c), sizeof (float) * (size_t) out.getNumSamples());
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[1]) == "--effect")
    {
        EffectType t; if (! effectFromId (argv[2], t)) return 1;
        auto p = createEffect (t);
        p->setPlayConfigDetails (2, 2, kRate, block);
        p->prepareToPlay (kRate, block);
        line (effectInfo (t).name, cost (*p, audio, block, argc > 3 ? juce::String (argv[3]).getDoubleValue() : 3.0), block);
        return 0;
    }

    if (argc > 1 && juce::String (argv[1]) == "--state")
    {
        const double seconds = argc > 2 ? juce::String (argv[2]).getDoubleValue() : 10.0;
        int skippedInAll = 0;
        for (const bool flatOut : { false, true })        // at the interface's pace, then block after block to look harder
        {
            WorkshopProcessor w;
            w.setPlayConfigDetails (2, 2, kRate, block);
            for (auto* id : { "king", "bulbs", "magvibe", "uf76", "steward" }) add (w, 0, id);
            w.prepareToPlay (kRate, block);
            std::atomic<bool> stop { false };
            std::atomic<int> blocks { 0 }, skipped { 0 };
            std::thread player ([&]
            {
                juce::MidiBuffer midi;
                juce::AudioBuffer<float> b (2, block);
                const auto from = std::chrono::steady_clock::now();
                for (int k = 0; ! stop; ++k)
                {
                    const int at = (k * block) % (audio.getNumSamples() - block);
                    for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, audio, c, at, block);
                    w.processBlock (b, midi);
                    ++blocks;
                    if (std::memcmp (b.getReadPointer (0), audio.getReadPointer (0, at), sizeof (float) * (size_t) block) == 0) ++skipped;
                    if (! flatOut) std::this_thread::sleep_until (from + std::chrono::duration<double> ((k + 1) * block / kRate));
                }
            });
            double worst = 0, sum = 0; int reads = 0;
            for (const auto from = juce::Time::getMillisecondCounterHiRes(); juce::Time::getMillisecondCounterHiRes() - from < seconds * 1000.0; ++reads)
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                juce::MemoryBlock state;
                w.getStateInformation (state);
                const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                worst = juce::jmax (worst, ms); sum += ms;
                juce::Thread::sleep (100);                // Modular DAW looks for something to undo about this often
            }
            stop = true;
            player.join();
            std::printf ("%s: %d blocks, %d without their effects; %d reads of the settings, average %.2f ms, worst %.2f ms\n",
                         flatOut ? "flat out " : "real time", blocks.load(), skipped.load(), reads, sum / juce::jmax (1, reads), worst);
            skippedInAll += skipped.load();
        }
        return skippedInAll == 0 ? 0 : 1;
    }

    if (argc > 2 && juce::String (argv[1]) == "--renamed")
    {
        const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[2])));
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> found;
        vst3.findAllTypesForFile (found, file.getFullPathName());
        if (found.isEmpty()) { std::printf ("FAIL   no plugin in %s\n", argv[2]); return 1; }

        bool ok = true;
        for (const bool renamed : { false, true })
        {
            auto d = *found[0];
            if (renamed) d.name = d.descriptiveName = "Its Old Name";
            juce::XmlElement session ("WorkshopState");
            auto* e = session.createNewChildElement ("Slot");
            e->setAttribute ("type", "vst3");
            e->addChildElement (d.createXml().release());
            juce::MemoryBlock mb;
            juce::AudioProcessor::copyXmlToBinary (session, mb);
            WorkshopProcessor w;
            w.prepareToPlay (48000.0, 512);
            w.setStateInformation (mb.getData(), (int) mb.getSize());
            const bool there = w.getNumSlots (0) == 1;
            std::printf ("%s   %s, saved under %s\n", there ? "ok  " : "FAIL", found[0]->name.toRawUTF8(), renamed ? "an old name" : "its own name");
            if (! there) std::printf ("       %s\n", w.getStatus().toRawUTF8());
            ok = ok && there;
        }
        return ok ? 0 : 1;
    }

    if (argc > 1 && juce::String (argv[1]) == "--panels")
    {
        // every effect's panel has to be there: added while the window is open, after another slot, and in a reopened window
        int blank = 0;
        WorkshopProcessor w;
        w.setPlayConfigDetails (2, 2, kRate, block);
        w.prepareToPlay (kRate, block);
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
        auto look = [&] (juce::AudioProcessorEditor& ed, const juce::String& what)
        {
            pump (120);
            const auto img = ed.createComponentSnapshot (ed.getLocalBounds());
            const juce::Rectangle<int> r (img.getWidth() * 34 / 100, img.getHeight() * 25 / 100, img.getWidth() * 60 / 100, img.getHeight() * 60 / 100);
            std::set<juce::uint32> colours;
            for (int y = r.getY(); y < r.getBottom(); y += 3) for (int x = r.getX(); x < r.getRight(); x += 3) colours.insert (img.getPixelAt (x, y).getARGB());
            const bool ok = colours.size() > 60;
            if (! ok) ++blank;
            std::printf ("%s  %-44s %d colours\n", ok ? "ok   " : "BLANK", what.toRawUTF8(), (int) colours.size()); std::fflush (stdout);
            if (argc > 2)
            {
                auto f = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).getChildFile (juce::File::createLegalFileName (what) + ".png");
                f.getParentDirectory().createDirectory(); f.deleteFile();
                juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o);
            }
        };
        std::unique_ptr<juce::AudioProcessorEditor> ed (w.createEditor());
        auto show = [&] { ed->addToDesktop (juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowAppearsOnTaskbar); ed->setVisible (true); };
        show();
        int first = 0;                                    // --panels DIR ID starts at that effect
        if (EffectType t {}; argc > 3 && effectFromId (argv[3], t)) first = (int) t;
        for (int i = first; i < kNumEffects; ++i)
        {
            const int at = w.addEffect (0, (EffectType) i);
            if (at >= 0) w.selectedSlot = at;
            look (*ed, juce::String (effectInfo ((EffectType) i).name) + " added");
            if (juce::String (effectInfo ((EffectType) i).id) == "nam")         // its sections fold, and the window has to follow
            {
                std::function<juce::Button* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& name) -> juce::Button*
                {
                    for (auto* k : c.getChildren())
                    {
                        if (auto* b = dynamic_cast<juce::Button*> (k); b != nullptr && b->getName() == name) return b;
                        if (auto* b = find (*k, name)) return b;
                    }
                    return nullptr;
                };
                for (auto* name : { "Levels", "Baxandall EQ", "Levels" })
                {
                    auto* b = find (*ed, name);
                    if (b == nullptr) { ++blank; std::printf ("BLANK  no %s bar\n", name); break; }
                    const auto before = b->getScreenBounds().getWidth();
                    b->triggerClick(); pump (50);
                    look (*ed, "NAM Input, " + juce::String (name) + " clicked");
                    std::printf ("       bar %d pixels wide, was %d\n", b->getScreenBounds().getWidth(), before);
                }
            }
            // the window closed and opened again (the first slot goes, so this effect is the only one)
            ed.reset();
            while (w.getNumSlots (0) > 1) w.removeSlot (0, 0);
            w.selectedSlot = 0;
            ed.reset (w.createEditor()); show();
            look (*ed, juce::String (effectInfo ((EffectType) i).name) + " reopened");
        }
        return blank;
    }

    if (argc > 1 && juce::String (argv[1]) == "--windows")
    {
        juce::MidiBuffer midi;
        for (int i = -1; i < kNumEffects; ++i)
        {
            WorkshopProcessor w;
            w.setPlayConfigDetails (2, 2, kRate, block);
            w.prepareToPlay (kRate, block);
            if (i >= 0) { w.addEffect (0, (EffectType) i); w.selectedSlot = 0; }
            std::unique_ptr<juce::AudioProcessorEditor> ed (w.createEditor());
            ed->addToDesktop (juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowAppearsOnTaskbar); ed->setVisible (true);
            auto run = [&] (double seconds)          // audio at its real pace, so the meters and pictures move
            {
                juce::AudioBuffer<float> b (2, block);
                double audioCpu = 0;
                const auto from = juce::Time::getMillisecondCounterHiRes();
                const auto cpu0 = std::clock();
                for (int k = 0; juce::Time::getMillisecondCounterHiRes() - from < seconds * 1000.0; ++k)
                {
                    const auto a0 = std::clock();
                    for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, audio, c, (k * block) % (audio.getNumSamples() - block), block);
                    w.processBlock (b, midi);
                    audioCpu += (double) (std::clock() - a0);
                    const auto due = from + (k + 1) * block / kRate * 1000.0;
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (juce::jmax (1, (int) (due - juce::Time::getMillisecondCounterHiRes())));
                }
                return 100.0 * ((double) (std::clock() - cpu0) - audioCpu) / CLOCKS_PER_SEC / seconds;
            };
            run (0.4);
            std::printf ("%-24s %6.1f %% of a core\n", i < 0 ? "(no effect)" : effectInfo ((EffectType) i).name, run (1.2));
            std::fflush (stdout);
        }
        return 0;
    }

    std::printf ("44.1 kHz, %d samples a block; %% is of one core's real time\n\n", block);
    juce::AudioBuffer<float> silence (2, audio.getNumSamples()); silence.clear();
    for (auto& rig : rigs())
    {
        WorkshopProcessor w;
        w.setPlayConfigDetails (2, 2, kRate, block);
        allOnInput (w); rig.setup (w);
        w.prepareToPlay (kRate, block);
        line (rig.name, cost (w, audio, block, 3.0), block);
        line (juce::String (rig.name) + ", silence", cost (w, silence, block, 6.0), block);
    }
    std::printf ("\neach effect by itself, as it opens\n\n");
    for (int i = 0; i < kNumEffects; ++i)
    {
        auto p = createEffect ((EffectType) i);
        p->setPlayConfigDetails (2, 2, kRate, block);
        p->prepareToPlay (kRate, block);
        line (effectInfo ((EffectType) i).name, cost (*p, audio, block, 3.0), block);
        line (juce::String (effectInfo ((EffectType) i).name) + ", silence", cost (*p, silence, block, 3.0), block);
    }
    return 0;
}
