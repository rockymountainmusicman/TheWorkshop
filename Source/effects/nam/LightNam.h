#pragma once

// Light versions of a NAM capture. The capture is studied once: a test signal is played through it, and our own light code
// (dsp/LightAmp.h) is fitted until it sounds the same. That gives two copies:
//   Light   the closest copy
//   Coded   a smaller one, for the least processor
// VersionedNam is a nam::DSP that holds the full capture and its copies and moves between them without a click, so whoever
// plays a capture (NAM Input here, Modular DAW's NAM insert) keeps treating it as one model. LightLibrary studies captures
// in the background and keeps the copies on disk. NamVersions ties a panel's switch to the two.
#include "dsp/LightAmp.h"
#include <juce_events/juce_events.h>
#include <NAM/dsp.h>
#include <NAM/get_dsp.h>
#include <NAM/slimmable.h>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>

namespace lightnam
{
enum Version { full, light, coded, small };                  // small: the small size an A2 file brings with it (VersionedNam::giveSmall)

struct Copy
{
    lightamp::Shape shape;
    std::vector<float> weights;
    float off = 1.0f;                                            // lightamp::distance from the full capture
    bool ok() const { return ! weights.empty(); }
};
struct Copies
{
    Copy light, coded;
    bool ok() const { return light.ok() && coded.ok(); }

    juce::String toText() const
    {
        auto one = [] (const Copy& c)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("rows", c.shape.rows); o->setProperty ("taps", c.shape.taps); o->setProperty ("off", c.off);
            o->setProperty ("weights", juce::Base64::toBase64 (c.weights.data(), c.weights.size() * sizeof (float)));
            return juce::var (o);
        };
        auto* o = new juce::DynamicObject();
        o->setProperty ("umberfieldLight", 1); o->setProperty ("light", one (light)); o->setProperty ("coded", one (coded));
        return juce::JSON::toString (juce::var (o), true);
    }
    static Copies fromText (const juce::String& text)            // not ok() if anything about it is wrong
    {
        const auto v = juce::JSON::parse (text);
        if ((int) v.getProperty ("umberfieldLight", 0) != 1) return {};
        auto one = [] (const juce::var& o)
        {
            Copy c;
            c.shape.rows = o.getProperty ("rows", 0); c.shape.taps = o.getProperty ("taps", 0); c.off = (float) (double) o.getProperty ("off", 1.0);
            juce::MemoryOutputStream raw;
            if (c.shape.rows < 1 || c.shape.rows > 32 || c.shape.taps < 0 || c.shape.taps > 4096 || c.shape.taps % 4 != 0
                || ! juce::Base64::convertFromBase64 (raw, o.getProperty ("weights", {}).toString())
                || raw.getDataSize() != (size_t) c.shape.size() * sizeof (float)) return Copy();
            c.weights.resize ((size_t) c.shape.size());
            std::memcpy (c.weights.data(), raw.getData(), raw.getDataSize());
            for (float w : c.weights) if (! std::isfinite (w)) return Copy();
            return c;
        };
        Copies r { one (v.getProperty ("light", {})), one (v.getProperty ("coded", {})) };
        return r.ok() ? r : Copies();
    }
};

inline std::unique_ptr<nam::DSP> openCapture (const juce::File& f)      // throws what the NAM core throws
{
   #if JUCE_WINDOWS
    return nam::get_dsp (std::filesystem::path (f.getFullPathName().toWideCharPointer()));     // names with accents and the like
   #else
    return nam::get_dsp (std::filesystem::path (f.getFullPathName().toStdString()));
   #endif
}

// An A2 file holds the amp in more than one size. This is the smallest of them, or nothing if the file has only one.
inline std::unique_ptr<nam::DSP> openSmall (const juce::File& f)
{
    auto m = openCapture (f);
    auto* sizes = dynamic_cast<nam::SlimmableModel*> (m.get());
    if (sizes == nullptr || sizes->GetSlimmableSizeBreakpoints().empty()) return {};
    sizes->SetSlimmableSize (0.0);
    return m;
}

// ---------------------------------------------------------------------------------------------------------------------
class VersionedNam final : public nam::DSP
{
public:
    explicit VersionedNam (std::unique_ptr<nam::DSP> m)
        : nam::DSP (m->NumInputChannels(), m->NumOutputChannels(), m->GetExpectedSampleRate()), whole (std::move (m))
    {
        if (whole->HasLoudness()) SetLoudness (whole->GetLoudness());
        if (whole->HasInputLevel()) SetInputLevel (whole->GetInputLevel());
        if (whole->HasOutputLevel()) SetOutputLevel (whole->GetOutputLevel());
    }

    void want (int version) { wanted.store (version, std::memory_order_relaxed); }      // any thread
    bool hasCopies() const  { return ready.load (std::memory_order_acquire); }

    // Before the capture starts to play: want (small) can then choose it.
    void giveSmall (std::unique_ptr<nam::DSP> m) { little = std::move (m); }
    bool hasSmall() const { return little != nullptr; }

    // Message thread, once: from here on want() can choose them.
    void give (const Copies& c)
    {
        if (hasCopies() || ! c.ok() || NumInputChannels() != 1 || NumOutputChannels() != 1) return;
        copies[0] = std::make_unique<lightamp::Player> (c.light.shape, c.light.weights);
        copies[1] = std::make_unique<lightamp::Player> (c.coded.shape, c.coded.weights);
        ready.store (true, std::memory_order_release);
    }

    void prewarm() override {}                                   // each model does its own
    void Reset (const double sampleRate, const int maxBlock) override
    {
        nam::DSP::Reset (sampleRate, maxBlock);
        whole->Reset (sampleRate, maxBlock);
        if (little != nullptr) little->Reset (sampleRate, maxBlock);
        if (hasCopies()) for (auto& c : copies) c->settle();
        other.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
        now = choice(); next = -1;
    }

    void process (NAM_SAMPLE** in, NAM_SAMPLE** out, const int n) override
    {
        if (next < 0) if (const int w = choice(); w != now) { next = w; moved = 0; }
        if (next < 0 || n > (int) other.size()) { run (now, in, out, n); return; }

        // The new one listens along for a moment, then takes over.
        NAM_SAMPLE* o[1] = { other.data() };
        run (next, in, o, n);
        run (now, in, out, n);
        for (int i = 0; i < n; ++i, ++moved)
        {
            const float g = juce::jlimit (0.0f, 1.0f, (float) (moved - kListen) / (float) kFade);
            out[0][i] += g * (other[(size_t) i] - out[0][i]);
        }
        if (moved >= kListen + kFade) { now = next; next = -1; }
    }

private:
    static constexpr int kListen = 9600, kFade = 960;

    int choice() const
    {
        const int w = wanted.load (std::memory_order_relaxed);
        if (w == small && little != nullptr) return small;
        return (w == light || w == coded) && hasCopies() ? w : (int) full;
    }
    void run (int version, NAM_SAMPLE** in, NAM_SAMPLE** out, int n)
    {
        if (version == full) whole->process (in, out, n);
        else if (version == small) little->process (in, out, n);
        else copies[version - 1]->process (in[0], out[0], n);
    }

    std::unique_ptr<nam::DSP> whole, little;
    std::unique_ptr<lightamp::Player> copies[2];
    std::atomic<bool> ready { false };
    std::atomic<int> wanted { full };
    std::vector<float> other;
    int now = full, next = -1, moved = 0;
};

// ---------------------------------------------------------------------------------------------------------------------
// One for the whole program (juce::SharedResourcePointer). It studies one capture at a time, on two threads of low priority,
// so that playing comes first.
class LightLibrary
{
public:
    LightLibrary() : boss (*this) {}
    ~LightLibrary() { stopping = true; boss.signalThreadShouldExit(); boss.notify(); boss.stopThread (-1); }

    enum State { unknown, waiting, done, failed };
    struct Status { State state = unknown; float progress = 0.0f; };

    static juce::String keyOf (const juce::File& f)              // the same capture under another name has the same key
    {
        juce::MemoryBlock b;
        if (! f.loadFileAsData (b)) return {};
        juce::uint64 h = 14695981039346656037ull;
        for (auto c : b) h = (h ^ (juce::uint8) c) * 1099511628211ull;
        return juce::String::toHexString ((juce::int64) h).paddedLeft ('0', 16) + "-" + juce::String ((juce::int64) b.getSize());
    }
    static juce::File folder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("The Workshop").getChildFile ("Light NAMs");
    }

    Copies find (const juce::String& key)
    {
        const juce::ScopedLock sl (lock);
        if (auto it = entries.find (key); it != entries.end() && it->second.copies.ok()) return it->second.copies;
        const auto c = Copies::fromText (folder().getChildFile (key + ".light").loadFileAsString());
        if (c.ok()) entries[key] = { { done, 1.0f }, c };
        return c;
    }
    void study (const juce::String& key, const juce::File& f)
    {
        const juce::ScopedLock sl (lock);
        if (entries[key].status.state != unknown) return;
        entries[key].status.state = waiting;
        queue.add ({ key, f });
        if (! boss.isThreadRunning()) boss.startThread (juce::Thread::Priority::low);
        boss.notify();
    }
    Status status (const juce::String& key) const
    {
        const juce::ScopedLock sl (lock);
        const auto it = entries.find (key);
        return it != entries.end() ? it->second.status : Status();
    }

    // The study itself. progress (0 to 1) returns false to stop.
    static Copies copy (const juce::File& f, const std::function<bool (float)>& progress, int steps = 6000)
    {
        constexpr int kHalf = 45 * 48000, kRunIn = 48000;
        const auto x = lightamp::testSignal (90.0), exam = lightamp::testSignal (20.0, 99);
        std::vector<float> y (x.size()), marks (exam.size());
        std::atomic<bool> bad { false };
        std::atomic<float> a { 0.0f }, b { 0.0f };               // how far each thread is
        auto tell = [&] { return ! bad.load() && progress ((a.load() + b.load()) * 0.5f); };

        // plays x from `from` to `to` through the capture
        auto play = [&] (const std::vector<float>& in, std::vector<float>& out, int from, int to, std::atomic<float>& p, float p0, float p1)
        {
            auto m = openCapture (f);
            if (m == nullptr || m->NumInputChannels() != 1 || m->NumOutputChannels() != 1) { bad = true; return; }
            m->Reset (48000.0, 512);
            const int start = juce::jmax (0, from - kRunIn);
            std::vector<float> i1 (512), o1 (512);
            for (int at = start; at < to; at += 512)
            {
                const int n = juce::jmin (512, to - at);
                std::copy_n (in.begin() + at, n, i1.begin());
                float* i[1] = { i1.data() }; float* o[1] = { o1.data() };
                m->process (i, o, n);
                for (int k = 0; k < n; ++k)
                {
                    if (! std::isfinite (o1[(size_t) k])) bad = true;
                    if (at + k >= from) out[(size_t) (at + k)] = o1[(size_t) k];
                }
                p = p0 + (p1 - p0) * (float) (at - start) / (float) (to - start);
                if (! tell()) { bad = true; return; }
            }
        };
        auto guarded = [&] (const std::function<void()>& job) { try { job(); } catch (...) { bad = true; } };
        auto both = [&] (const std::function<void()>& one, const std::function<void()>& two)
        {
            Helper h ([&] { guarded (two); });
            h.startThread (juce::Thread::Priority::low);
            guarded (one);
            h.stopThread (-1);
            return ! bad.load();
        };

        Copies r;
        r.light.shape.rows = 8; r.light.shape.taps = 512;
        r.coded.shape.rows = 3; r.coded.shape.taps = 512;
        if (! both ([&] { play (x, y, 0, kHalf, a, 0.0f, 0.12f); }, [&] { play (x, y, kHalf, (int) x.size(), b, 0.0f, 0.12f); })) return {};
        float loudest = 0; for (float v : y) loudest = juce::jmax (loudest, std::abs (v));
        if (loudest < 1.0e-6f) return {};

        auto learn = [&] (Copy& c, std::atomic<float>& p, float p0)
        {
            const juce::ScopedNoDenormals quiet;
            lightamp::Lesson l; l.steps = steps;
            c.weights = lightamp::learn (c.shape, x, y, l, {}, [&] (float q, double) { p = p0 + (0.99f - p0) * q; return tell(); });
            for (float w : c.weights) if (! std::isfinite (w)) bad = true;
            p = 0.99f;
        };
        if (! both ([&] { learn (r.light, a, 0.12f); }, [&] { play (exam, marks, 0, (int) exam.size(), b, 0.12f, 0.16f); if (! bad.load()) learn (r.coded, b, 0.16f); })) return {};
        if (! r.ok()) return {};
        for (auto* c : { &r.light, &r.coded })
        {
            lightamp::Player p (c->shape, c->weights);
            std::vector<float> out (exam.size());
            p.process (exam.data(), out.data(), (int) exam.size());
            c->off = lightamp::distance (out, marks);
        }
        return r;
    }

private:
    struct Helper : juce::Thread
    {
        explicit Helper (std::function<void()> j) : juce::Thread ("Light NAM helper"), job (std::move (j)) {}
        void run() override { job(); }
        std::function<void()> job;
    };
    struct Boss : juce::Thread
    {
        explicit Boss (LightLibrary& l) : juce::Thread ("Light NAMs"), lib (l) {}
        void run() override { while (! threadShouldExit()) if (! lib.studyNext()) wait (-1); }
        LightLibrary& lib;
    };
    struct Job { juce::String key; juce::File file; };
    struct Entry { Status status; Copies copies; };

    bool studyNext()
    {
        Job j;
        {
            const juce::ScopedLock sl (lock);
            if (queue.isEmpty()) return false;
            j = queue.removeAndReturn (0);
        }
        const auto c = copy (j.file, [&] (float p)
        {
            const juce::ScopedLock sl (lock);
            entries[j.key].status.progress = p;
            return ! stopping.load();
        });
        if (stopping) return false;
        if (c.ok() && folder().createDirectory()) folder().getChildFile (j.key + ".light").replaceWithText (c.toText());
        const juce::ScopedLock sl (lock);
        entries[j.key] = { { c.ok() ? done : failed, 1.0f }, c };
        return true;
    }

    juce::CriticalSection lock;
    std::map<juce::String, Entry> entries;
    juce::Array<Job> queue;
    std::atomic<bool> stopping { false };
    Boss boss;                                                   // last: it uses all of the above
};

// ---------------------------------------------------------------------------------------------------------------------
// For a player of captures: watches its switch, has the capture studied when a copy is asked for, and hands the copies over
// when they are there. Until then the full capture plays. Message thread, except the player's own calls to VersionedNam.
class NamVersions final : private juce::Timer
{
public:
    explicit NamVersions (std::function<int()> chosen) : version (std::move (chosen)) { startTimer (250); }
    ~NamVersions() override { stopTimer(); }

    // a capture was loaded; saved: the copies a session brought with it (toText), or empty
    void loaded (std::shared_ptr<VersionedNam> m, const juce::File& f, const juce::String& saved = {})
    {
        model = std::move (m); file = f; key = {}; copies = {}; text = {};
        if (saved.isNotEmpty()) take (Copies::fromText (saved));
        check();
    }
    void cleared() { loaded (nullptr, {}); }

    void check()                                                 // what the timer does
    {
        if (model == nullptr || copies.ok() || version() == full) return;
        if (key.isEmpty() && (key = LightLibrary::keyOf (file)).isEmpty()) return;
        const auto s = library->status (key).state;
        if (s == LightLibrary::waiting || s == LightLibrary::failed) return;
        if (const auto c = library->find (key); c.ok()) take (c);
        else library->study (key, file);
    }

    juce::String saved() const { return version() == full ? juce::String() : text; }      // goes into the session

    juce::String note() const
    {
        const int v = version();
        if (model == nullptr) return {};
        if (v == full) return "Playing the full capture. A copy frees up the processor.";
        if (! copies.ok())
        {
            const auto s = key.isNotEmpty() ? library->status (key) : LightLibrary::Status();
            if (s.state == LightLibrary::failed) return "No copy could be made of this one. The full capture plays.";
            return "Studying this capture: " + juce::String (juce::roundToInt (s.progress * 100.0f)) + "%. The full one plays until then.";
        }
        const float off = (v == light ? copies.light : copies.coded).off * 100.0f;
        return juce::String (v == light ? "Light copy, " : "Coded copy, ") + (off < 0.1f ? juce::String ("under 0.1") : juce::String (off, 1)) + "% off."
             + (off > 5.0f ? (v == coded ? " Light is closer." : " Compare by ear.") : "") + " Press Full before you render.";
    }

private:
    void timerCallback() override { check(); }
    void take (const Copies& c)
    {
        if (! c.ok()) return;
        copies = c; text = c.toText();
        if (model != nullptr) model->give (c);
    }

    std::function<int()> version;
    std::shared_ptr<VersionedNam> model;
    juce::File file;
    juce::String key, text;
    Copies copies;
    juce::SharedResourcePointer<LightLibrary> library;
};
}
