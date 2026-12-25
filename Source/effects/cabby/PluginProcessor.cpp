#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace cabby;
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;

namespace
{
    // everything the finished IR depends on, in the order toSettings reads it
    const char* const shared[] = { "align", "fixes", "around", "even", "lead", "smart", "leadlow", "leadmid", "leadhigh", "flavor", "lowcut", "highcut" };
    const char* const each[]   = { "gain", "balance", "mute", "solo", "flip", "keep" };
    const char* const irFiles  = "*.wav;*.aif;*.aiff;*.flac";
}

juce::AudioProcessorValueTreeState::ParameterLayout CabbyProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto id = [] (const juce::String& s) { return juce::ParameterID { s, 1 }; };
    auto percent = [&] (const char* s, const char* name, float def) { layout.add (std::make_unique<APF> (id (s), name, juce::NormalisableRange<float> (0, 100, 1), def)); };
    auto lamp = [&] (const juce::String& s, const juce::String& name, bool def) { layout.add (std::make_unique<APB> (id (s), name, def)); };
    juce::NormalisableRange<float> low (20, 400, 1), high (2000, 20000, 10); low.setSkewForCentre (100); high.setSkewForCentre (6500);

    lamp ("active", "On", true);
    lamp ("align", "Line Up", true);
    lamp ("fixes", "Smart Fixes", true);
    percent ("around", "Around", 0); percent ("even", "Even Out", 60); percent ("lead", "Leader", 40); percent ("smart", "Smart EQ", 50);
    const juce::StringArray who { "Auto", "Cab 1", "Cab 2", "Cab 3", "Cab 4", "Cab 5" };
    layout.add (std::make_unique<APC> (id ("leadlow"), "Leads the Lows", who, 0));
    layout.add (std::make_unique<APC> (id ("leadmid"), "Leads the Mids", who, 0));
    layout.add (std::make_unique<APC> (id ("leadhigh"), "Leads the Highs", who, 0));
    layout.add (std::make_unique<APC> (id ("flavor"), "Flavor", juce::StringArray { "Natural", "Warm", "Bite", "Open" }, 0));
    layout.add (std::make_unique<APF> (id ("lowcut"), "Low Cut", low, 20.0f));
    layout.add (std::make_unique<APF> (id ("highcut"), "High Cut", high, 20000.0f));
    layout.add (std::make_unique<APF> (id ("output"), "Output", juce::NormalisableRange<float> (-24, 12, 0.1f), 0.0f));
    for (int i = 0; i < numSlots; ++i)
    {
        const auto n = "Cab " + juce::String (i + 1) + " ";
        layout.add (std::make_unique<APF> (id (slotId ("gain", i)), n + "Gain", juce::NormalisableRange<float> (-24, 12, 0.1f), 0.0f));
        layout.add (std::make_unique<APF> (id (slotId ("balance", i)), n + "Balance", juce::NormalisableRange<float> (-100, 100, 1), 0.0f));
        lamp (slotId ("mute", i), n + "Mute", false); lamp (slotId ("solo", i), n + "Solo", false);
        lamp (slotId ("flip", i), n + "Flip Polarity", false); lamp (slotId ("keep", i), n + "Keep Anyway", false);
    }
    return layout;
}

CabbyProcessor::CabbyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("Cabby"), apvts (*this, nullptr, "STATE", createLayout())
{
    size_t n = 0;
    for (auto* s : shared) knobs[n++] = apvts.getRawParameterValue (s);
    for (auto* s : each) for (int i = 0; i < numSlots; ++i) knobs[n++] = apvts.getRawParameterValue (slotId (s, i));
    jassert (n + 1 == knobs.size()); knobs[n] = apvts.getRawParameterValue ("active");      // (the last one only fills the array)
    activeParam = apvts.getRawParameterValue ("active"); outputParam = apvts.getRawParameterValue ("output");
    for (int i = 0; i < numSlots; ++i) loadHouse (i, 10 + i);                                // something to play through straight away
    startThread (juce::Thread::Priority::low);
}

CabbyProcessor::~CabbyProcessor() { stopThread (4000); }

bool CabbyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    return in == out || (in == mono && out == stereo);
}

// ---------------------------------------------------------------- building the one IR
CabbyProcessor::Knobs CabbyProcessor::readKnobs() const
{
    Knobs k; for (size_t i = 0; i < k.size(); ++i) k[i] = knobs[i]->load();
    k.back() = 0; return k;
}

Settings CabbyProcessor::toSettings (const Knobs& k)
{
    Settings s; size_t n = 0;
    auto next = [&] { return (double) k[n++]; };
    s.align = next() > 0.5; s.fixes = next() > 0.5; s.around = next() / 100; s.even = next() / 100; s.lead = next() / 100; s.smart = next() / 100;
    for (auto& l : s.leader) l = (int) next();
    s.flavor = (int) next(); s.lowCutHz = next(); s.highCutHz = next();
    for (auto& q : s.slot) q.gainDb = next();
    for (auto& q : s.slot) q.balance = next() / 100;
    for (auto& q : s.slot) q.mute = next() > 0.5;
    for (auto& q : s.slot) q.solo = next() > 0.5;
    for (auto& q : s.slot) q.flip = next() > 0.5;
    for (auto& q : s.slot) q.keep = next() > 0.5;
    return s;
}

void CabbyProcessor::build (const Knobs& k)
{
    builtVersion = cabVersion.load(); builtKnobs = k;
    auto r = std::make_shared<Result> (rack.build (toSettings (k)));
    const int n = (int) r->left.size();
    juce::AudioBuffer<float> ir (2, juce::jmax (64, n)); ir.clear();
    if (n > 0) { ir.copyFrom (0, 0, r->left.data(), n); ir.copyFrom (1, 0, r->right.data(), n); }
    { const juce::SpinLock::ScopedLockType sl (handLock); std::swap (handed, ir); handedNew = true; handedThrough = n == 0; }
    tail = n / rack.rate();
    const juce::ScopedLock sl (resultLock); result = std::move (r);
}

void CabbyProcessor::run()
{
    while (! threadShouldExit())
    {
        const auto k = readKnobs();
        bool did = false;
        {
            const juce::ScopedLock sl (rackLock);
            if (cabVersion.load() != builtVersion || k != builtKnobs) { busy = true; build (k); did = true; }
        }
        if (! did) findPicks();
        busy = false;
        wait (did ? 8 : 30);
    }
}

void CabbyProcessor::waitUntilBuilt()
{
    for (int i = 0; i < 1000; ++i)
    {
        { const juce::ScopedLock sl (rackLock); if (cabVersion.load() == builtVersion && readKnobs() == builtKnobs && pickedVersion == builtVersion * 1000 + libraryVersion.load()) return; }
        juce::Thread::sleep (10);
    }
}

// The best stand-ins for each cabinet that does not fit: from the open folder, or the house cabinets when there is none.
void CabbyProcessor::findPicks()
{
    int version; std::array<bool, numSlots> need {}; juce::StringArray used; std::array<bool, numHouse> usedHouse {};
    {
        const juce::ScopedLock sl (rackLock);
        version = builtVersion * 1000 + libraryVersion.load();
        if (version == pickedVersion) return;
        const auto r = getResult();
        for (size_t i = 0; i < numSlots; ++i)
        {
            need[i] = r != nullptr && r->fit[i].misfit;
            used.add (cabs[i].path); if (cabs[i].house >= 0) usedHouse[(size_t) cabs[i].house] = true;
        }
    }
    decltype (picks) found;
    if (std::find (need.begin(), need.end(), true) != need.end())
    {
        busy = true;
        std::vector<Item> items; { const juce::ScopedLock sl (libraryLock); items = library; }
        const bool house = items.empty(); const int count = house ? numHouse : juce::jmin (400, (int) items.size());
        const auto start = juce::Time::getMillisecondCounter();
        for (int n = 0; n < count && juce::Time::getMillisecondCounter() - start < 12000; ++n)
        {
            if (threadShouldExit() || cabVersion.load() != builtVersion) return;            // something changed: start again later
            Ir ir; juce::String error, name;
            if (house) { if (usedHouse[(size_t) n]) continue; ir = houseIr (n); name = houseName (n); }
            else
            {
                const auto& e = items[(size_t) n]; name = e.name;
                if (used.contains (e.left.getFullPathName())) continue;
                if (! (e.right == juce::File() ? readFile (e.left, ir, error) : readPair (e.left, e.right, ir, error))) continue;
            }
            const juce::ScopedLock sl (rackLock);
            for (int i = 0; i < numSlots; ++i)
                if (need[(size_t) i]) { const auto score = (float) rack.fitOf (ir, i); if (score >= fitLimit) found[(size_t) i].push_back ({ n, house, score, name }); }
        }
        for (auto& f : found)
        {
            std::stable_sort (f.begin(), f.end(), [] (const Pick& a, const Pick& b) { return a.score > b.score; });
            if (f.size() > 6) f.resize (6);
        }
    }
    { const juce::ScopedLock sl (pickLock); picks = std::move (found); }
    const juce::ScopedLock sl (rackLock); pickedVersion = version;
}

std::vector<CabbyProcessor::Pick> CabbyProcessor::getPicks (int slot) const { const juce::ScopedLock sl (pickLock); return picks[(size_t) slot]; }
bool CabbyProcessor::loadPick (int slot, const Pick& p, juce::String& error) { if (p.house) { loadHouse (slot, p.index); return true; } return loadItem (slot, p.index, error); }

// ---------------------------------------------------------------- files
bool CabbyProcessor::readFile (const juce::File& f, Ir& out, juce::String& error)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) { error = "Could not read " + f.getFileName() + ". Use a WAV, AIFF or FLAC file"; return false; }
    const int len = (int) juce::jmin ((juce::int64) (reader->sampleRate * 1.0), reader->lengthInSamples), ch = (int) juce::jmin (2u, reader->numChannels);
    if (len < 16 || ch < 1 || reader->sampleRate < 8000) { error = f.getFileName() + " is too short to be a cabinet"; return false; }
    juce::AudioBuffer<float> b (ch, len); b.clear(); reader->read (&b, 0, len, 0, true, ch > 1);
    if (b.getMagnitude (0, len) < 1.0e-7f) { error = f.getFileName() + " is silent"; return false; }
    out.rate = reader->sampleRate; out.ch.clear();
    for (int c = 0; c < ch; ++c) out.ch.emplace_back (b.getReadPointer (c), b.getReadPointer (c) + len);
    return true;
}

bool CabbyProcessor::readPair (const juce::File& l, const juce::File& r, Ir& out, juce::String& error)
{
    Ir a, b; if (! readFile (l, a, error) || ! readFile (r, b, error)) return false;
    auto mono = [] (const Ir& x) { auto m = x.ch[0]; if (x.ch.size() > 1) for (size_t n = 0; n < m.size(); ++n) m[n] = 0.5f * (m[n] + x.ch[1][n]); return m; };
    out.rate = a.rate; out.ch = { mono (a), resample (mono (b), b.rate, a.rate) };
    const auto n = juce::jmax (out.ch[0].size(), out.ch[1].size()); for (auto& c : out.ch) c.resize (n);
    return true;
}

namespace
{
    // the microphone, when the file name says it, so one microphone's places on the cabinet sit together in the list
    juce::String micIn (const juce::String& name)
    {
        static const char* const mics[] = { "SM57", "SM58", "SM7", "MD421", "MD441", "MD21", "E609", "E906", "E606", "I5", "R121", "R122", "R92", "R84", "M160", "M130", "U87", "U67", "U47", "C87",
            "C414", "C451", "KM84", "KM184", "AT4050", "AT4047", "AT4033", "AT2020", "D112", "D12", "D441", "RE20", "RE16", "BETA52", "BETA57", "TLM103", "M88", "M930", "M201", "FATHEAD", "4038", "PR30", "PR40", "OM7" };
        const auto s = " " + name.toUpperCase().replaceCharacters ("-_.()[]&+", "         ") + " ", tight = s.removeCharacters (" ");
        for (auto* m : mics) if (s.contains (" " + juce::String (m) + " ")) return m;
        for (auto* m : mics) if (juce::String (m).length() >= 4 && tight.contains (m)) return m;
        for (auto [word, m] : { std::pair<const char*, const char*> { " 57 ", "SM57" }, { " 421 ", "MD421" }, { " 121 ", "R121" }, { " 160 ", "M160" }, { " 414 ", "C414" }, { " 906 ", "E906" } }) if (s.contains (word)) return m;
        return {};
    }
}

int CabbyProcessor::setFolder (const juce::File& dir)
{
    std::vector<std::string> paths; const auto start = juce::Time::getMillisecondCounter();
    if (dir.isDirectory())
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, irFiles, juce::File::findFiles))
        {
            if (! e.isHidden() && ! e.getFile().getFileName().startsWith ("._")) paths.push_back (e.getFile().getFullPathName().toStdString());
            if (paths.size() >= 5000 || juce::Time::getMillisecondCounter() - start > 4000) break;      // a whole drive by mistake
        }
    std::vector<Item> items;
    for (const auto& e : cabbyirlib::collate (paths))
    {
        Item it; it.name = juce::String::fromUTF8 (e.name.c_str());
        it.left = juce::File (juce::String::fromUTF8 (e.left.c_str())); if (e.isPair()) it.right = juce::File (juce::String::fromUTF8 (e.right.c_str()));
        const auto parent = it.left.getParentDirectory();
        const auto sub = parent == dir ? juce::String() : parent.getRelativePathFrom (dir), mic = micIn (it.name);
        it.group = sub + (sub.isNotEmpty() && mic.isNotEmpty() ? "  /  " : "") + mic;
        items.push_back (std::move (it));
    }
    std::stable_sort (items.begin(), items.end(), [] (const Item& a, const Item& b)
                      { const int g = a.group.compareNatural (b.group); return g != 0 ? g < 0 : a.name.compareNatural (b.name) < 0; });
    const int n = (int) items.size();
    { const juce::ScopedLock sl (libraryLock); library = std::move (items); }
    folder = dir; ++libraryVersion;
    apvts.state.setProperty ("folder", dir.getFullPathName(), nullptr);
    return n;
}

void CabbyProcessor::setCab (int slot, Cab c)
{
    {
        const juce::ScopedLock sl (rackLock);
        rack.setCab (slot, c.ir); c.ir = rack.cab (slot);              // as the rack keeps it: half a second at most
        cabs[(size_t) slot] = std::move (c); ++cabVersion;
    }
    if (auto* p = apvts.getParameter (slotId ("keep", slot)); p->getValue() > 0.5f) p->setValueNotifyingHost (0.0f);      // "keep" was about the one before
}

bool CabbyProcessor::loadFile (int slot, const juce::File& f, juce::String& error)
{
    std::vector<std::string> near;
    for (const auto& s : f.getParentDirectory().findChildFiles (juce::File::findFiles, false, irFiles)) near.push_back (s.getFullPathName().toStdString());
    const auto partner = cabbyirlib::partnerOf (f.getFullPathName().toStdString(), near);
    Cab c; std::string base;
    if (! partner.empty())
    {
        const juce::File other (juce::String::fromUTF8 (partner.c_str())); const bool isLeft = cabbyirlib::sideOf (f.getFileNameWithoutExtension().toStdString(), base) == 0;
        const auto l = isLeft ? f : other, r = isLeft ? other : f;
        if (! readPair (l, r, c.ir, error)) return false;
        c.name = juce::String::fromUTF8 (base.c_str()) + " (L+R)"; c.path = l.getFullPathName(); c.pathR = r.getFullPathName();
    }
    else { if (! readFile (f, c.ir, error)) return false; c.name = f.getFileNameWithoutExtension(); c.path = f.getFullPathName(); }
    c.info = juce::String (c.ir.rate / 1000.0, 1) + " kHz, " + (c.ir.ch.size() > 1 ? "stereo" : "mono");
    setCab (slot, std::move (c)); return true;
}

bool CabbyProcessor::loadItem (int slot, int index, juce::String& error)
{
    if (! juce::isPositiveAndBelow (index, (int) library.size())) return false;
    return loadFile (slot, library[(size_t) index].left, error);
}

void CabbyProcessor::loadHouse (int slot, int index)
{
    Cab c; c.house = juce::jlimit (0, numHouse - 1, index); c.ir = houseIr (c.house); c.name = houseName (c.house); c.info = "Built in";
    setCab (slot, std::move (c));
}

void CabbyProcessor::clearCab (int slot) { setCab (slot, {}); }

int CabbyProcessor::loadFive (int first, juce::String& error)
{
    int slot = 0;
    for (int i = juce::jmax (0, first); i < (int) library.size() && slot < numSlots; ++i) if (loadItem (slot, i, error)) ++slot;      // skips what it cannot read
    if (slot > 0) for (int i = slot; i < numSlots; ++i) clearCab (i);
    return slot;
}

void CabbyProcessor::step (int slot, int by, juce::String& error)
{
    int house; { const juce::ScopedLock sl (rackLock); house = cabs[(size_t) slot].house; }
    if (house >= 0 || library.empty()) { loadHouse (slot, house < 0 ? 0 : (house + by + numHouse) % numHouse); return; }
    const int n = (int) library.size(); int at = libraryIndexOf (slot); if (at < 0) at = by > 0 ? -1 : n;
    for (int tries = 0; tries < n; ++tries) { at = (at + by + n) % n; if (loadItem (slot, at, error)) { error.clear(); return; } }
}

int CabbyProcessor::libraryIndexOf (int slot) const
{
    const juce::ScopedLock sl (rackLock); const auto& p = cabs[(size_t) slot].path;
    if (p.isNotEmpty()) for (size_t i = 0; i < library.size(); ++i) if (library[i].left.getFullPathName() == p) return (int) i;
    return -1;
}
juce::String CabbyProcessor::getCabName (int slot) const { const juce::ScopedLock sl (rackLock); return cabs[(size_t) slot].name; }
juce::String CabbyProcessor::getCabInfo (int slot) const { const juce::ScopedLock sl (rackLock); return cabs[(size_t) slot].info; }

// ---------------------------------------------------------------- sound
void CabbyProcessor::prepareToPlay (double sampleRate, int block)
{
    fs = sampleRate; maxBlock = juce::jmax (16, block);
    work.setSize (2, maxBlock);
    { const juce::ScopedLock sl (rackLock); rack.prepare (sampleRate); build (readKnobs()); }      // ready before the first note, also in a bounce
    {
        const juce::SpinLock::ScopedLockType sl (handLock);
        conv.loadImpulseResponse (std::move (handed), fs, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        handed = {}; handedNew = false; through = handedThrough;
    }
    conv.prepare ({ fs, (juce::uint32) maxBlock, 2 }); conv.reset();
    wet.reset (fs, 0.02);    wet.setCurrentAndTargetValue (activeParam->load() > 0.5f && ! through ? 1.0f : 0.0f);
    output.reset (fs, 0.03); output.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    ready = true;
}

void CabbyProcessor::process (juce::AudioBuffer<float>& buffer, bool active)
{
    juce::ScopedNoDenormals noDenormals;
    const int outs = juce::jmin (buffer.getNumChannels(), 2), ins = juce::jmin (getTotalNumInputChannels(), outs), total = buffer.getNumSamples();
    if (! ready || outs == 0) return;
    for (int c = ins; c < buffer.getNumChannels(); ++c) { if (c == 1 && ins == 1) buffer.copyFrom (1, 0, buffer, 0, 0, total); else buffer.clear (c, 0, total); }

    if (const juce::SpinLock::ScopedTryLockType sl (handLock); sl.isLocked() && handedNew)
    {
        conv.loadImpulseResponse (std::move (handed), fs, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        handedNew = false; through = handedThrough;
    }
    wet.setTargetValue (active && activeParam->load() > 0.5f && ! through ? 1.0f : 0.0f);
    output.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    for (int at = 0; at < total; at += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - at);
        for (int c = 0; c < 2; ++c) work.copyFrom (c, 0, buffer, juce::jmin (c, outs - 1), at, n);
        juce::dsp::AudioBlock<float> block (work.getArrayOfWritePointers(), 2, (size_t) n);
        conv.process (juce::dsp::ProcessContextReplacing<float> (block));
        for (int i = 0; i < n; ++i)
        {
            const float w = wet.getNextValue(), g = output.getNextValue();
            float y[2] { work.getSample (0, i) * g, work.getSample (1, i) * g };
            if (outs == 1) y[0] = 0.5f * (y[0] + y[1]);
            for (int c = 0; c < outs; ++c) { float& x = buffer.getWritePointer (c)[at + i]; x += w * (y[c] - x); }
        }
    }
}

// ---------------------------------------------------------------- presets and sessions
namespace
{
    struct Preset { const char* name; float around, even, lead, smart; int flavor; float low, high; std::array<float, numSlots> balance; };
    const Preset presetTable[] = {
        { "Straight Ahead",       0,  60, 40, 50, natural, 20, 20000, { 0, 0, 0, 0, 0 } },
        { "Wide Row",             0,  60, 30, 50, natural, 60, 20000, { 0, -60, 60, -100, 100 } },
        { "All Around You",       100, 60, 40, 50, natural, 70, 20000, { 0, 0, 0, 0, 0 } },
        { "Half Around",          45, 60, 40, 50, natural, 60, 20000, { 0, 0, 0, 0, 0 } },
        { "Everyone Has a Job",   0,  80, 100, 60, natural, 60, 20000, { 0, -25, 25, -40, 40 } },
        { "Warm Club",            20, 70, 40, 70, warm,    60, 7500,  { 0, -20, 20, -30, 30 } },
        { "Solo Cuts Through",    0,  70, 60, 80, bite,    100, 9000, { 0, 0, 0, 0, 0 } },
        { "Open Chime",           25, 60, 40, 70, open,    90, 20000, { 0, -35, 35, -60, 60 } },
        { "Tight Rhythm",         0,  90, 60, 70, natural, 110, 8000, { 0, 0, 0, 0, 0 } },
        { "Just the Cabinets",    0,  0,  0,  0,  natural, 20, 20000, { 0, 0, 0, 0, 0 } },
    };
}
int CabbyProcessor::getNumPresets() const { return (int) std::size (presetTable); }
juce::String CabbyProcessor::getPresetName (int i) const { return juce::isPositiveAndBelow (i, getNumPresets()) ? juce::String (presetTable[i].name) : juce::String(); }
void CabbyProcessor::applyPreset (int i)
{
    if (! juce::isPositiveAndBelow (i, getNumPresets())) return;
    const auto& t = presetTable[i];
    auto set = [this] (const juce::String& id, float v) { auto* p = apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set ("around", t.around); set ("even", t.even); set ("lead", t.lead); set ("smart", t.smart); set ("flavor", (float) t.flavor); set ("lowcut", t.low); set ("highcut", t.high);
    set ("align", 1); set ("fixes", 1); for (auto* l : { "leadlow", "leadmid", "leadhigh" }) set (l, 0);
    for (int s = 0; s < numSlots; ++s) { set (slotId ("balance", s), t.balance[(size_t) s]); set (slotId ("solo", s), 0); }
}

juce::AudioProcessorEditor* CabbyProcessor::createEditor() { return new CabbyEditor (*this); }

void CabbyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto xml = apvts.copyState().createXml(); if (xml == nullptr) return;
    xml->deleteAllChildElementsWithTagName ("CAB");
    const juce::ScopedLock sl (rackLock);
    for (int i = 0; i < numSlots; ++i)                                   // the cabinets themselves go along, so a session opens without the files
    {
        const auto& c = cabs[(size_t) i]; auto* e = xml->createNewChildElement ("CAB");
        e->setAttribute ("slot", i); e->setAttribute ("name", c.name);
        if (c.house >= 0) { e->setAttribute ("house", c.house); continue; }
        if (c.ir.empty()) continue;
        e->setAttribute ("info", c.info); e->setAttribute ("path", c.path); e->setAttribute ("pathR", c.pathR); e->setAttribute ("rate", c.ir.rate);
        e->setAttribute ("channels", (int) c.ir.ch.size()); e->setAttribute ("length", (int) c.ir.ch[0].size());
        juce::MemoryOutputStream raw;
        { juce::GZIPCompressorOutputStream gz (raw, 6); for (const auto& ch : c.ir.ch) for (float v : ch) gz.writeFloat (v); }
        e->addTextElement (raw.getMemoryBlock().toBase64Encoding());
    }
    copyXmlToBinary (*xml, dest);
}

void CabbyProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size); if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    std::array<Cab, numSlots> next; bool any = false;
    for (auto* e : xml->getChildWithTagNameIterator ("CAB"))
    {
        const int slot = e->getIntAttribute ("slot", -1); if (! juce::isPositiveAndBelow (slot, numSlots)) continue;
        auto& c = next[(size_t) slot]; any = true; c.name = e->getStringAttribute ("name");
        if (e->hasAttribute ("house")) { c.house = juce::jlimit (0, numHouse - 1, e->getIntAttribute ("house")); c.ir = houseIr (c.house); c.info = "Built in"; continue; }
        const int ch = juce::jlimit (0, 2, e->getIntAttribute ("channels")), len = juce::jlimit (0, 400000, e->getIntAttribute ("length"));
        juce::MemoryBlock packed; if (ch == 0 || len < 16 || ! packed.fromBase64Encoding (e->getAllSubText().trim())) { c = {}; continue; }
        juce::MemoryInputStream in (packed, false); juce::GZIPDecompressorInputStream gz (in);
        c.ir.rate = juce::jlimit (8000.0, 768000.0, e->getDoubleAttribute ("rate", 48000)); c.ir.ch.assign ((size_t) ch, std::vector<float> ((size_t) len));
        for (auto& x : c.ir.ch) for (auto& v : x) { v = gz.readFloat(); if (! std::isfinite (v)) v = 0; }
        c.info = e->getStringAttribute ("info"); c.path = e->getStringAttribute ("path"); c.pathR = e->getStringAttribute ("pathR");
    }
    xml->deleteAllChildElementsWithTagName ("CAB");
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    if (any)
    {
        const juce::ScopedLock sl (rackLock);
        for (int i = 0; i < numSlots; ++i) { rack.setCab (i, next[(size_t) i].ir); cabs[(size_t) i] = std::move (next[(size_t) i]); }
        ++cabVersion;
    }
    const juce::File dir (apvts.state.getProperty ("folder").toString());
    if (dir != juce::File() && dir != folder)
        juce::MessageManager::callAsync ([w = juce::WeakReference<CabbyProcessor> (this), dir] { if (w != nullptr && dir.isDirectory()) w->setFolder (dir); });
}

