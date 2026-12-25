#pragma once

// PreAmble by Umberfield Audio: eleven microphone preamps in one plugin. Every model is an original design in the spirit of a
// kind of studio preamp; the names and panels are Umberfield Audio's own.
//
// Plain C++ with no framework. Message thread: set() (atomics) and prepare(). Audio thread: process().
//
// Levels. A sine at 0 dBFS stands for +22 dBu, so -18 dBFS is +4 dBu, the usual studio alignment. A recorded track is
// already at line level, so it is treated as if it had been padded back down to the microphone: at a model's "home" gain
// the plugin is at unity, and every dB of gain above that drives the circuit one dB harder.
//
// One channel:  gain -> first stage (colour, headroom) -> the model's own response, filters and EQ -> output stage
// (colour, headroom) -> output transformer (saturates in the lows) -> level.
//
// The curves run through second-order antiderivative anti-aliasing (Adaa.h), so there is no oversampling and no latency.
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "Adaa.h"
#include "Filters.h"

namespace preamble
{
constexpr double kFullScaleDbu = 22.0;
inline double dbuToPeak (double dbu) { return dbToGain (dbu - kFullScaleDbu); }

// ---------------------------------------------------------------- the models
enum Model { mSingle, mMeasure, mLathe, mBroadcast, mSummit, mFoxglove, mClearwater, mThorn3, mThorn4, mModern, mClassic, kModels };

struct ModelInfo
{
    const char *id, *name, *type, *about;
    double home;            // the gain (dB) at which the plugin is at unity
    double lo, hi;          // the gain range
    double clip;            // the most the output stage delivers, dBu
    double knee;            // where limiting starts, as a part of the clip level: low is soft
    double bias;            // how lopsided the clipping is (0: symmetrical)
    double sag;             // how far overload pushes the bias further, as a tube's coupling capacitors do
    double h2, h3;          // harmonics (%) at 1 kHz ...
    double hAt;             // ... for this output level, dBu
    double iron;            // third harmonic (%) the output transformer adds at 50 Hz and ironAt dBu; 0: no transformer
    double ironAt;
    double distLo, distHi;  // the harmonics at the lowest and highest gain, against those at home: less feedback, more colour
    double ein;             // noise referred to the input, dBu
};
inline const std::array<ModelInfo, kModels>& models()
{
    static const std::array<ModelInfo, kModels> m { {
        { "single",    "Alderhaus Single",    "Two-valve line amplifier",      "One fixed-gain valve stage. Round, simple and early to bend.",
          34, 14, 54, 16, 0.50, 0.14, 0.25, 0.30, 0.10, 12, 0.60, 12, 0.8, 1.3, -120 },
        { "measure",   "Alderhaus Measure",   "Valve measuring amplifier",     "The cleanest of the valve family: no filters, a wide response and 1 dB steps.",
          46, 16, 76, 18, 0.60, 0.08, 0.15, 0.15, 0.06, 12, 0.35, 12, 0.6, 1.8, -120 },
        { "lathe",     "Alderhaus Lathe",     "Valve amplifier for disc cutting", "Two valve stages in a row, with the steep low and high cuts a cutting room needs.",
          46, 10, 76, 18, 0.50, 0.12, 0.25, 0.30, 0.12, 12, 0.45, 12, 0.6, 2.0, -121 },
        { "broadcast", "Alderhaus Broadcast", "Valve microphone amplifier",    "Two valve stages with the band limits and speech filters of a radio house.",
          46, 10, 76, 18, 0.50, 0.12, 0.25, 0.30, 0.12, 12, 0.60, 12, 0.6, 2.0, -121 },
        { "summit",    "Alderhaus Summit",    "High-gain valve amplifier",     "The most gain of the family. It thickens steadily as you climb.",
          46, 20, 80, 16, 0.45, 0.16, 0.35, 0.40, 0.15, 12, 0.70, 12, 0.5, 2.4, -121 },
        { "foxglove",  "Foxglove Desk",    "Transistor console preamp",     "Forward and larger than life: a rising top, odd harmonics and a touch of fizz.",
          40, 10, 60, 27, 0.70, 0.02, 0.0,  0.05, 0.30, 20, 0.50, 20, 0.6, 1.8, -124 },
        { "clearwater","Clearwater",       "Transformerless class A preamp","Just the microphone. Next to no colour, right up to the point of overload.",
          40, 15, 70, 27.4, 0.95, 0.0, 0.0, 0.0014, 0.0009, 20, 0, 20, 0.75, 3.5, -126.5 },
        { "thornbeck3",   "Thornbeck Three",     "Class A console channel, 3-band EQ", "Weighty and smooth, with a broad three-band EQ and two cuts.",
          45, 10, 80, 26, 0.80, 0.10, 0.0, 0.040, 0.020, 20, 0.065, 20, 0.8, 1.5, -125 },
        { "thornbeck4",   "Thornbeck Four",      "Class A console channel, 4-band EQ", "Tighter and more detailed than the Three, with a four-band EQ for surgery or shine.",
          45, 10, 80, 26, 0.85, 0.05, 0.0, 0.025, 0.030, 20, 0.055, 20, 0.8, 1.5, -125 },
        { "modern",    "Ridgeline Modern", "Discrete op-amp preamp",        "Fast and punchy, with a great deal of clean headroom.",
          40, 10, 65, 30, 0.90, 0.02, 0.0, 0.040, 0.050, 28, 0.30, 28, 0.7, 1.6, -129 },
        { "classic",   "Ridgeline Classic","Discrete op-amp preamp, early type", "The older, darker brother: more gain, a softer top and an output tap to push it with.",
          50, 34, 69, 31, 0.88, 0.03, 0.0, 0.060, 0.070, 28, 0.45, 28, 0.7, 1.8, -127.5 },
    } };
    return m;
}

// ---------------------------------------------------------------- controls
enum class Kind { knob, step, toggle };
struct Control
{
    std::string id, name, label;     // host id, host name, what the panel says
    Kind kind = Kind::knob;
    float lo = 0, hi = 1, def = 0;
    std::string unit;
    std::vector<std::string> steps;  // Kind::step: the value is an index into these
};
enum Global { pModel, pInput, pRight, pColour, pOutput, pAuto, pPolarity, pHiss, kGlobals };

// each model's own controls, in the order they are declared in Table
enum { cGain = 0 };
enum { cSingleCut = 1 };
enum { cLatheLow = 1, cLatheHigh };
enum { cCastFilter = 1, cCastSoft, cCastBand };
enum { cSummitCut = 1, cSummitZ };
enum { cFoxFine = 1, cFoxFader, cFoxZ };
enum { cThornZ = 1, cThornEq, cThornLowCut, cThornHighCut, cThornBands };
enum { c3LowF = cThornBands, c3Low, c3MidF, c3Mid, c3High };
enum { c4LowF = cThornBands, c4Low, c4LowBell, c4LmF, c4Lm, c4LmQ, c4HmF, c4Hm, c4HmQ, c4HighF, c4High, c4HighBell };
enum { cRidgePad = 1, cRidgeTap };
constexpr int kMaxLocal = 20;

struct Table
{
    std::vector<Control> c;
    std::array<int, kModels + 1> first {};
    int count (int m) const { return first[(size_t) m + 1] - first[(size_t) m]; }

    Table()
    {
        Control k; k.id = "model"; k.name = "Model"; k.label = "MODEL"; k.kind = Kind::step;
        for (auto& m : models()) k.steps.push_back (m.name);
        k.hi = (float) kModels - 1; c.push_back (k);
        c.push_back (knob ("input", "Input", "Input", -24, 24, 0, "dB"));
        c.push_back (knob ("right", "Right Offset", "Right", -12, 12, 0, "dB"));
        c.push_back (knob ("colour", "Colour", "Colour", 0, 500, 100, "%"));
        c.push_back (knob ("output", "Output", "Output", -24, 24, 0, "dB"));
        c.push_back (toggle ("auto", "Auto Level", "Auto level", true));
        c.push_back (toggle ("polarity", "Polarity", "Polarity", false));
        c.push_back (toggle ("hiss", "Hiss", "Hiss", false));

        begin (mSingle);    add (knob ("gain", "Drive", "Drive", -20, 20, 0, "dB")); step ("cut", "Low Cut", "Low cut", { "Off", "40", "80", "160" }, 0);
        begin (mMeasure);   gain (16, 76, 1, 46);
        begin (mLathe);     gain (10, 76, 6, 46); step ("lc", "Low Cut", "Low cut", { "Off", "30", "60", "120" }, 0); step ("hc", "High Cut", "High cut", { "Off", "15k", "12k", "10k", "8k" }, 0);
        begin (mBroadcast); gain (10, 76, 6, 46); step ("filter", "Low Filter", "Low filter", { "Off", "120", "300", "Both" }, 0); tog ("soft", "Soft Top", "Soft top"); tog ("band", "Band Limit", "Band limit", true);
        begin (mSummit);    gain (20, 80, 2, 46); step ("cut", "Low Cut", "Low cut", { "Off", "120" }, 0); tog ("lowz", "Low Impedance", "Low Z");
        begin (mFoxglove);  gain (20, 50, 5, 40); add (knob ("fine", "Fine", "Fine", -10, 10, 0, "dB")); add (knob ("fader", "Fader", "Fader", 0, 10, 6.5f, "")); tog ("lowz", "Low Impedance", "Low Z");
        begin (mClearwater);gain (15, 70, 5, 40);
        begin (mThorn3);   gain (10, 80, 5, 45); tog ("lowz", "Low Impedance", "Low Z"); tog ("eq", "EQ In", "EQ", true);
                            step ("lc", "Low Cut", "Low cut", { "Off", "45", "70", "160", "360" }, 0); step ("hc", "High Cut", "High cut", { "Off", "18k", "14k", "10k", "6k" }, 0);
                            step ("lf", "Low Freq", "Low freq", { "35", "60", "100", "220" }, 1); add (knob ("lg", "Low", "Low", -16, 16, 0, "dB"));
                            step ("mf", "Mid Freq", "Mid freq", { "700", "1.2k", "2.4k", "3.6k", "7k" }, 2); add (knob ("mg", "Mid", "Mid", -18, 18, 0, "dB"));
                            add (knob ("hg", "High", "High 10k", -16, 16, 0, "dB"));
        begin (mThorn4);   gain (10, 80, 5, 45); tog ("lowz", "Low Impedance", "Low Z"); tog ("eq", "EQ In", "EQ", true);
                            step ("lc", "Low Cut", "Low cut", { "Off", "27", "47", "82", "150", "270" }, 0); step ("hc", "High Cut", "High cut", { "Off", "18k", "12k", "8.2k", "5.6k", "3.9k" }, 0);
                            step ("lf", "Low Freq", "Low freq", { "33", "56", "100", "180", "330" }, 2); add (knob ("lg", "Low", "Low", -18, 18, 0, "dB")); tog ("lb", "Low Bell", "Bell");
                            step ("lmf", "Low Mid Freq", "Lo mid freq", { "220", "270", "330", "390", "470", "560", "680", "820", "1k", "1.2k" }, 3); add (knob ("lmg", "Low Mid", "Lo mid", -18, 18, 0, "dB")); tog ("lmq", "Low Mid Hi-Q", "Hi-Q");
                            step ("hmf", "High Mid Freq", "Hi mid freq", { "1.5k", "1.8k", "2.2k", "2.7k", "3.3k", "3.9k", "4.7k", "5.6k", "6.8k", "8.2k" }, 4); add (knob ("hmg", "High Mid", "Hi mid", -18, 18, 0, "dB")); tog ("hmq", "High Mid Hi-Q", "Hi-Q");
                            step ("hf", "High Freq", "High freq", { "3.3k", "4.7k", "6.8k", "10k", "15k" }, 3); add (knob ("hg", "High", "High", -18, 18, 0, "dB")); tog ("hb", "High Bell", "Bell");
        begin (mModern);    add (knob ("gain", "Gain", "Gain", 10, 65, 40, "dB")); tog ("pad", "Pad 20 dB", "Pad 20");
        begin (mClassic);   add (knob ("gain", "Gain", "Gain", 34, 69, 50, "dB")); tog ("pad", "Pad 20 dB", "Pad 20"); tog ("tap", "Low Output Tap", "Low tap");
        first[kModels] = (int) c.size();
    }

private:
    int cur = 0;
    static Control knob (std::string id, std::string name, std::string label, float lo, float hi, float def, std::string unit)
    {
        Control k; k.id = std::move (id); k.name = std::move (name); k.label = std::move (label); k.lo = lo; k.hi = hi; k.def = def; k.unit = std::move (unit);
        return k;
    }
    static Control toggle (std::string id, std::string name, std::string label, bool on) { auto k = knob (std::move (id), std::move (name), std::move (label), 0, 1, on ? 1.0f : 0.0f, ""); k.kind = Kind::toggle; return k; }
    void begin (int m) { cur = m; first[(size_t) m] = (int) c.size(); }
    void add (Control k)
    {
        const auto& m = models()[(size_t) cur];
        k.id = std::string (m.id) + "_" + k.id; k.name = std::string (m.name) + " " + k.name;
        c.push_back (std::move (k));
    }
    void tog (const char* id, const char* name, const char* label, bool on = false) { add (toggle (id, name, label, on)); }
    void step (const char* id, const char* name, const char* label, std::vector<std::string> s, int def)
    {
        auto k = knob (id, name, label, 0, (float) s.size() - 1, (float) def, ""); k.kind = Kind::step; k.steps = std::move (s); add (std::move (k));
    }
    // a stepped gain switch: the steps are its dB values
    void gain (int lo, int hi, int by, int def)
    {
        std::vector<std::string> s; for (int g = lo; g <= hi; g += by) s.push_back (std::to_string (g));
        step ("gain", "Gain", "Gain", std::move (s), (def - lo) / by); c.back().unit = "dB";
    }
};
inline const Table& table() { static const Table t; return t; }
inline int kParamsTotal() { return (int) table().c.size(); }
inline int param (int model, int local) { return table().first[(size_t) model] + local; }
inline int findParam (const std::string& id)
{
    const auto& c = table().c;
    for (size_t i = 0; i < c.size(); ++i) if (c[i].id == id) return (int) i;
    return -1;
}

// ---------------------------------------------------------------- what the controls mean
// the number written at a switch position ("1.2k" is 1200); "Off" is 0
inline double stepValue (const Control& c, float v)
{
    const auto& s = c.steps[(size_t) std::clamp ((int) std::lround (v), 0, (int) c.steps.size() - 1)];
    double x = 0, place = 0; bool k = false;
    for (char ch : s) { if (ch >= '0' && ch <= '9') { if (place > 0) { x += (ch - '0') * place; place *= 0.1; } else x = x * 10 + (ch - '0'); } else if (ch == '.') place = 0.1; else if (ch == 'k') k = true; }
    return k ? x * 1000 : x;
}
inline double faderDb (double v) { return v < 0.05 ? -120.0 : 40.0 * std::log10 (v / 6.5); }      // unity at 6.5

struct Levels
{
    double drive = 0;    // dB into the circuit, against home
    double tap = 0;      // dB the output tap takes off after the circuit, which works that much harder for the same level
    double fader = 0;    // dB after it, the user's own
    double real = 0;     // the gain the hardware would be giving, for the noise
    double heat = 0;     // 0 .. 1 along the gain range: less feedback towards the top
};
inline Levels levelsOf (int m, const float* v)
{
    const auto& i = models()[(size_t) m]; const auto& c = table().c[(size_t) param (m, cGain)];
    Levels l;
    double g = m == mSingle ? i.home + v[cGain] : c.kind == Kind::step ? stepValue (c, v[cGain]) : (double) v[cGain];
    double set = g;                                       // the gain switch alone: a pad does not change the feedback
    if (m == mFoxglove) { g += v[cFoxFine]; set = g; l.fader = faderDb (v[cFoxFader]); }
    if ((m == mModern || m == mClassic) && v[cRidgePad] > 0.5f) g -= 20;
    l.drive = g - i.home; l.real = g;
    if (m == mClassic && v[cRidgeTap] > 0.5f) l.tap = 9.5;
    l.heat = std::clamp ((set - i.lo) / (i.hi - i.lo), 0.0, 1.0);
    return l;
}
// the harmonics at this gain against those at home
inline double feedbackColour (int m, double heat)
{
    const auto& i = models()[(size_t) m]; const double h = (i.home - i.lo) / (i.hi - i.lo);
    return heat < h ? i.distLo * std::pow (1 / i.distLo, heat / h) : std::pow (i.distHi, (heat - h) / (1 - h));
}

constexpr int kMaxSections = 14;
using Protos = std::array<Proto, kMaxSections>;

// The model's own response, then its filters and EQ. A band always lands in the same place (hz = 0: unused), so its
// filter state carries on while a knob turns.
inline int bands (int m, const float* v, double heat, Protos& out)
{
    int n = 0;
    auto put = [&] (bool on, const Proto& p) { out[(size_t) n] = p; if (! on) out[(size_t) n].hz = 0; ++n; };
    auto hz = [&] (int i) { return stepValue (table().c[(size_t) param (m, i)], v[i]); };
    auto on = [&] (int i) { return v[i] > 0.5f; };
    auto between = [heat] (double a, double b) { return a * std::pow (b / a, heat); };
    auto lowCut18 = [&] (double f) { const double h = std::max (f, 1.0); put (f > 0, highPass1 (h)); put (f > 0, highPass (h, 1.0)); };      // 18 dB per octave
    auto highCut18 = [&] (double f) { const double h = std::max (f, 1.0); put (f > 0, lowPass1 (h)); put (f > 0, lowPass (h, 1.0)); };
    auto lowZ = [&] (int i) { put (on (i), highShelf1 (10000, -1.0)); };                    // a heavier load on the microphone dulls it a little
    // broad for small moves, tighter as the band is pushed
    auto prop = [] (double g, double wide, double tight) { return wide + (tight - wide) * std::abs (g) / 18.0; };

    switch (m)
    {
        case mSingle:    put (true, highPass (20)); put (true, lowPass (28000, 0.75)); { const double f = hz (cSingleCut); put (f > 0, highPass (std::max (f, 1.0))); } break;
        case mMeasure:   put (true, highPass1 (6)); put (true, lowPass (between (75000, 45000))); break;
        case mLathe:     put (true, highPass1 (9)); put (true, lowPass (between (60000, 34000))); lowCut18 (hz (cLatheLow)); highCut18 (hz (cLatheHigh)); break;
        case mBroadcast:
        {
            put (true, highPass1 (10)); put (true, lowPass (between (45000, 30000)));
            put (on (cCastBand), highPass (40)); put (on (cCastBand), lowPass (15000));
            const int f = (int) std::lround (v[cCastFilter]);
            put (f == 1 || f == 3, highPass1 (120)); put (f == 2 || f == 3, highPass1 (300)); put (on (cCastSoft), lowPass1 (8660));      // starts at 3 kHz, 6 dB down at 15 kHz
            break;
        }
        case mSummit:    put (true, highPass1 (14)); put (true, lowPass (between (45000, 24000), 0.75)); put (hz (cSummitCut) > 0, highPass1 (120)); lowZ (cSummitZ); break;
        case mFoxglove:  put (true, highPass1 (between (8, 20))); put (true, bell (25000, 2.7, 0.7)); put (true, lowPass (90000)); lowZ (cFoxZ); break;
        case mClearwater:put (true, highPass1 (0.45)); break;
        case mThorn3:
        {
            put (true, highPass1 (7)); put (true, lowPass (35000)); lowZ (cThornZ);
            lowCut18 (hz (cThornLowCut)); highCut18 (hz (cThornHighCut));
            const bool eq = on (cThornEq); const double l = v[c3Low], md = v[c3Mid], h = v[c3High];
            put (eq && l != 0, lowShelf (hz (c3LowF), l, 0.6)); put (eq && md != 0, bell (hz (c3MidF), md, prop (md, 0.6, 1.8))); put (eq && h != 0, highShelf (10000, h, 0.55));
            break;
        }
        case mThorn4:
        {
            put (true, highPass1 (7)); put (true, lowPass (35000)); lowZ (cThornZ);
            lowCut18 (hz (cThornLowCut)); highCut18 (hz (cThornHighCut));
            const bool eq = on (cThornEq); const double l = v[c4Low], lm = v[c4Lm], hm = v[c4Hm], h = v[c4High];
            put (eq && l != 0, on (c4LowBell) ? bell (hz (c4LowF), l, 0.9) : lowShelf (hz (c4LowF), l, 0.65));
            put (eq && lm != 0, bell (hz (c4LmF), lm, on (c4LmQ) ? prop (lm, 1.6, 3.6) : prop (lm, 0.7, 1.6)));
            put (eq && hm != 0, bell (hz (c4HmF), hm, on (c4HmQ) ? prop (hm, 1.6, 3.6) : prop (hm, 0.7, 1.6)));
            put (eq && h != 0, on (c4HighBell) ? bell (hz (c4HighF), h, 0.9) : highShelf (hz (c4HighF), h, 0.65));
            break;
        }
        case mModern:    put (true, highPass1 (7)); put (true, lowPass (between (60000, 45000))); break;
        case mClassic:   put (true, highPass1 (4)); put (true, lowPass1 (between (60000, 31000))); break;
        default: break;
    }
    return n;
}
inline bool hasLowZ (int m, const float* v)
{
    return (m == mSummit && v[cSummitZ] > 0.5f) || (m == mFoxglove && v[cFoxZ] > 0.5f) || ((m == mThorn3 || m == mThorn4) && v[cThornZ] > 0.5f);
}

// ---------------------------------------------------------------- the processor
class Processor
{
public:
    static constexpr int kBlock = 32;     // controls move every 32 samples

    Processor() : value ((size_t) kParamsTotal())
    {
        for (size_t i = 0; i < value.size(); ++i) value[i].store (table().c[i].def, std::memory_order_relaxed);
        prepare (48000);
    }

    float get (int i) const { return value[(size_t) i].load (std::memory_order_relaxed); }
    void set (int i, float v)
    {
        const auto& c = table().c[(size_t) i];
        if (! std::isfinite (v)) v = c.def;
        v = std::clamp (v, c.lo, c.hi);
        if (c.kind != Kind::knob) v = std::round (v);
        value[(size_t) i].store (v, std::memory_order_relaxed);
    }
    double sampleRate() const { return sr.load(); }

    void prepare (double rate)
    {
        sr = rate > 0 ? rate : 48000;
        glide = 1.0 - std::exp (-kBlock / (0.012 * sr.load()));
        model = (int) get (pModel); gate = gateFrom = 1; phase = 0;
        inPeak = outPeak = heatPeak = 0;
        snap();
    }

    void process (float* l, float* r, int n)
    {
        float* io[2] = { l, r };
        float pi = 0, po = 0, ph = 0;
        for (int at = 0; at < n;)
        {
            if (phase == 0) tick();
            const int m = std::min (n - at, kBlock - phase);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* x = io[ch] + at;
                for (int i = 0; i < m; ++i) { if (! std::isfinite (x[i])) x[i] = 0; pi = std::max (pi, std::abs (x[i])); }
                ph = std::max (ph, run (channel[(size_t) ch], x, m));
                for (int i = 0; i < m; ++i) po = std::max (po, std::abs (x[i]));
            }
            if (fade < 1) fade = std::min (1.0, fade + m / (0.010 * sr.load()));
            at += m; phase = (phase + m) % kBlock;
        }
        if (pi > inPeak.load()) inPeak = pi;
        if (po > outPeak.load()) outPeak = po;
        if (ph > heatPeak.load()) heatPeak = ph;
    }

    // peaks since the last look (the panel resets them): in, out, and the output stage against its clip level (1 = clipping)
    std::atomic<float> inPeak { 0 }, outPeak { 0 }, heatPeak { 0 };

    // the model's small-signal response (dB) at hz with the current settings, without its gain
    double responseDb (double hz) const
    {
        const int m = (int) get (pModel);
        std::array<float, kMaxLocal> v {};
        for (int i = 0; i < table().count (m); ++i) v[(size_t) i] = get (param (m, i));
        Protos p; const int n = bands (m, v.data(), levelsOf (m, v.data()).heat, p);
        double g = 1;
        for (int i = 0; i < n; ++i) if (p[(size_t) i].hz > 0) g *= match (p[(size_t) i], sr).mag2 (2 * kPi * hz / sr);
        return 10 * std::log10 (std::max (g, 1e-18));
    }

private:
    struct Ramp
    {
        double from = 0, to = 0;
        void snap (double x) { from = to = x; }
        void go (double target, double glide) { from = to; to += (target - to) * glide; if (std::abs (to - target) < 1e-6 * (1 + std::abs (target))) to = target; }
        double at (double t) const { return from + (to - from) * t; }
    };
    struct Section { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
    struct Bank
    {
        std::array<Coef, kMaxSections> c; std::array<Proto, kMaxSections> p {}; int n = 0;
    };
    struct Channel
    {
        Ramp drive;                                              // the gain into the circuit
        std::array<Section, kMaxSections> now, old;
        ufx::adaa::Shaper<ufx::adaa::PolyColour> colour1, colour2;
        ufx::adaa::Shaper<ufx::adaa::KneeLimit> limit1, limit2;
        ufx::adaa::Shaper<ufx::adaa::TanhResidual> iron;
        double flux = 0, over = 0, dc = 0;
        std::uint32_t seed = 1;
    };

    // Direct form 1: what it remembers is the sound itself, not the coefficients, so a switch or a turning knob carries on
    // smoothly. An unused band passes the sound and keeps listening, ready to start without a jump.
    static double tickSection (const Coef& c, Section& s, double x)
    {
        const double y = c.active ? c.b0 * x + c.b1 * s.x1 + c.b2 * s.x2 - c.a1 * s.y1 - c.a2 * s.y2 : x;
        s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y;
        return y;
    }

    // one channel, m samples from phase; returns the highest level against the clip level
    float run (Channel& q, float* x, int m)
    {
        const auto& info = models()[(size_t) model];
        const double fluxK = 1 - std::exp (-2 * kPi * 30 / sr.load()), overUp = 1 - std::exp (-1 / (0.004 * sr.load())), overDown = 1 - std::exp (-1 / (0.150 * sr.load())),
                     dcK = 1 - std::exp (-2 * kPi * 3 / sr.load()), fadeStep = 1 / (0.010 * sr.load());
        double top = 0;
        for (int i = 0; i < m; ++i)
        {
            const double t = (double) (phase + i + 1) / kBlock;
            double y = x[i] * q.drive.at (t) + hiss.at (t) * noise (q);
            const double k = colourAmount.at (t);

            // first stage: a little headroom over the output stage, half the colour
            y = q.limit1.process (y);
            y += 0.5 * k * q.colour1.process (y);

            // response, filters and EQ (a switch: the old settings fade into the new ones)
            double was = y;
            if (fade < 1) for (int s = 0; s < oldBank.n; ++s) was = tickSection (oldBank.c[(size_t) s], q.old[(size_t) s], was);
            for (int s = 0; s < bank.n; ++s) y = tickSection (bank.c[(size_t) s], q.now[(size_t) s], y);
            if (fade < 1) { const double f = std::min (1.0, fade + fadeStep * (i + 1)); y = was + (y - was) * f; }

            // output stage
            const double level = std::abs (y) / clip;
            top = std::max (top, level);
            const double excess = std::min (1.0, std::max (0.0, level - info.knee));
            q.over += (excess - q.over) * (excess > q.over ? overUp : overDown);
            const double bias = (info.bias + info.sag * q.over) * clip;
            y += 0.5 * k * q.colour2.process (y);
            y = q.limit2.process (y + bias) - bias;

            // the output transformer's core fills up in the lows
            if (info.iron > 0) { q.flux += (y - q.flux) * fluxK; y += q.iron.process (q.flux); }

            q.dc += (y - q.dc) * dcK;                            // lopsided clipping and even harmonics leave an offset
            if (model != mClearwater) y -= q.dc;
            else y -= q.dc * std::min (1.0, q.over * 20);        // this one goes down to 2 Hz: only when it clips
            x[i] = (float) (y * after.at (t) * (gateFrom + (gate - gateFrom) * t));
        }
        for (auto* sec : { &q.now, &q.old }) for (auto& s : *sec) for (auto* z : { &s.x1, &s.x2, &s.y1, &s.y2 }) if (std::abs (*z) < 1e-30) *z = 0;
        return (float) top;
    }

    // about Gaussian, rms 1
    static double noise (Channel& q)
    {
        double s = 0;
        for (int i = 0; i < 3; ++i) { q.seed = q.seed * 1664525u + 1013904223u; s += (double) (std::int32_t) q.seed; }
        return s / 2147483648.0;
    }

    struct Targets { double drive[2], after, hiss, colour, iron; };
    Targets targets() const
    {
        const auto& i = models()[(size_t) model]; const auto l = levelsOf (model, now.data());
        const double load = hasLowZ (model, now.data()) ? -1.5 : 0, right = get (pRight), amount = get (pColour) / 100.0;
        Targets t;
        const double in = get (pInput) + load + l.tap;
        t.drive[0] = dbToGain (l.drive + in); t.drive[1] = dbToGain (l.drive + in + right);
        const double make = (get (pAuto) > 0.5f ? -l.drive - load : 0.0) - l.tap;
        t.after = dbToGain (make + l.fader + get (pOutput)) * (get (pPolarity) > 0.5f ? -1 : 1);
        // the noise a real unit has at this gain (20 kHz wide), at the circuit's own level
        t.hiss = get (pHiss) > 0.5f ? dbuToPeak (i.ein + l.real) * 0.70710678 * std::sqrt (sr.load() / 40000.0) : 0;
        t.colour = amount * feedbackColour (model, l.heat);
        t.iron = std::sqrt (amount);
        return t;
    }
    // the core's curve: the third harmonic it is specified to add at 50 Hz
    double ironDrive (double scale) const
    {
        const auto& i = models()[(size_t) model]; if (i.iron <= 0) return 1;
        const double g = 1 / std::sqrt (1 + (50.0 / 30) * (50.0 / 30)), A = dbuToPeak (i.ironAt);
        return std::max (1e-3, scale * std::sqrt (12 * i.iron / 100 / (g * g * g * A * A)));
    }
    void build (bool all)
    {
        Protos p; bank.n = bands (model, now.data(), levelsOf (model, now.data()).heat, p);
        for (int k = 0; k < bank.n; ++k)
        {
            const auto s = (size_t) k;
            if (! all && p[s] == bank.p[s]) continue;            // only the bands that moved
            bank.p[s] = p[s];
            if (p[s].hz > 0) bank.c[s] = match (p[s], sr);
            else bank.c[s] = {};
        }
    }
    // everything at once: a new model, or the start
    void snap()
    {
        const auto& i = models()[(size_t) model];
        for (int k = 0; k < table().count (model); ++k) now[(size_t) k] = get (param (model, k));
        // rated output is where distortion reaches a percent or two: a soft or lopsided stage needs more room above it
        clip = dbuToPeak (i.clip) * (1.06 + 0.9 * (1 - i.knee) + i.bias);
        const double A = dbuToPeak (i.hAt), a = i.h2 / 100 * 2 / A, b = i.h3 / 100 * 4 / (A * A);
        const auto t = targets(); ironNow = t.iron;
        for (auto& q : channel)
        {
            const auto seed = q.seed; q = {}; q.seed = seed;
            for (auto* c : { &q.colour1, &q.colour2 }) { c->curve.a = a; c->curve.b = b; c->curve.lim = clip * 1.2; c->reset(); }
            q.limit1.curve = { clip * 1.5, i.knee }; q.limit1.reset();
            q.limit2.curve = { clip, i.knee }; q.limit2.reset (i.bias * clip);
            q.iron.curve.d = ironDrive (ironNow); q.iron.reset();
        }
        channel[1].seed = channel[0].seed ^ 0x9e3779b9u;
        for (size_t c = 0; c < 2; ++c) channel[c].drive.snap (t.drive[c]);
        after.snap (t.after); hiss.snap (t.hiss); colourAmount.snap (t.colour);
        fade = 1; oldBank.n = 0; build (true);
    }

    void tick()
    {
        // another model: dip to silence for a few milliseconds, swap, come back
        const int want = (int) get (pModel); const double ramp = kBlock / (0.005 * sr.load());
        gateFrom = gate;
        if (want != model && gate <= 0) { model = want; snap(); }
        gate = want != model ? std::max (0.0, gate - ramp) : std::min (1.0, gate + ramp);

        bool moved = false, jumped = false;
        for (int k = 0; k < table().count (model); ++k)
        {
            const auto& c = table().c[(size_t) param (model, k)]; const float to = get (param (model, k)); float& x = now[(size_t) k];
            if (x == to) continue;
            if (c.kind != Kind::knob) { jumped = jumped || fade >= 1; continue; }
            x += (to - x) * (float) (0.5 * glide); if (std::abs (x - to) < 2e-3f) x = to;
            moved = true;
        }
        if (jumped)
        {
            // a switch: the old settings run beside the new ones and cross-fade over 10 ms
            oldBank = bank; fade = 0;
            for (auto& q : channel) q.old = q.now;
            for (int k = 0; k < table().count (model); ++k) if (table().c[(size_t) param (model, k)].kind != Kind::knob) now[(size_t) k] = get (param (model, k));
        }
        if (moved || jumped) build (false);

        const auto t = targets();
        for (size_t c = 0; c < 2; ++c) channel[c].drive.go (t.drive[c], glide);
        after.go (t.after, glide); hiss.go (t.hiss, glide); colourAmount.go (t.colour, glide);
        if (t.iron != ironNow)
        {
            ironNow += (t.iron - ironNow) * glide; if (std::abs (ironNow - t.iron) < 1e-4) ironNow = t.iron;
            for (auto& q : channel) { q.iron.curve.d = ironDrive (ironNow); q.iron.curveChanged(); }
        }
    }

    std::vector<std::atomic<float>> value;
    std::array<float, kMaxLocal> now {};
    std::array<Channel, 2> channel;
    Bank bank, oldBank;
    Ramp after, hiss, colourAmount;
    std::atomic<double> sr { 48000 };
    double glide = 0.1, gate = 1, gateFrom = 1, fade = 1, clip = 1, ironNow = 1;
    int model = 0, phase = 0;
};

// ---------------------------------------------------------------- starting points
// Named by the controls' own ids; switches count from 0. Everything a preset does not name goes to its default.
struct Preset { int model; const char* name; std::vector<std::pair<const char*, float>> set; };
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p {
        { mSingle,     "Vocal, old valve warmth",   { { "gain", 6 }, { "cut", 2 }, { "colour", 150 } } },
        { mSingle,     "Bass, round and thick",     { { "gain", 9 }, { "colour", 200 } } },
        { mSingle,     "Drum room, squashed glass", { { "gain", 18 }, { "colour", 250 } } },
        { mMeasure,    "Piano, clean valve",        { { "gain", 30 } } },
        { mMeasure,    "Mix bus, barely there",     { { "gain", 34 }, { "colour", 150 } } },
        { mLathe,      "Tighten the low end",       { { "lc", 1 }, { "hc", 1 } } },
        { mLathe,      "Ready for vinyl",           { { "lc", 2 }, { "hc", 2 }, { "gain", 5 } } },
        { mBroadcast,  "Radio play voice",          { { "gain", 7 }, { "filter", 1 } } },
        { mBroadcast,  "Old wireless",              { { "gain", 9 }, { "filter", 3 }, { "soft", 1 }, { "colour", 300 } } },
        { mSummit,     "Electric guitar, climbing", { { "gain", 19 }, { "colour", 200 } } },
        { mSummit,     "Synth, soft crush",         { { "gain", 24 }, { "colour", 300 } } },
        { mFoxglove,   "Vocal, up front",           { { "gain", 5 }, { "fine", 2 }, { "colour", 150 } } },
        { mFoxglove,   "Drums, larger than life",   { { "gain", 6 }, { "fine", 6 }, { "colour", 250 } } },
        { mClearwater, "Just the microphone",       {} },
        { mClearwater, "Strings, untouched",        { { "gain", 4 } } },
        { mThorn3,    "Vocal, weight and air",     { { "gain", 8 }, { "lc", 2 }, { "lf", 2 }, { "lg", 1.5f }, { "mf", 3 }, { "mg", 2.5f }, { "hg", 3.5f }, { "colour", 200 } } },
        { mThorn3,    "Kick, thump and beater",    { { "gain", 9 }, { "lf", 1 }, { "lg", 6 }, { "mf", 3 }, { "mg", 4 }, { "colour", 250 } } },
        { mThorn4,    "Snare, crack and body",     { { "gain", 9 }, { "lc", 3 }, { "lf", 3 }, { "lg", 3 }, { "lb", 1 }, { "hmf", 5 }, { "hmg", 4 }, { "hf", 3 }, { "hg", 3 }, { "colour", 200 } } },
        { mThorn4,    "Acoustic guitar, less box", { { "lc", 3 }, { "lmf", 1 }, { "lmg", -4 }, { "lmq", 1 }, { "hf", 4 }, { "hg", 3 } } },
        { mThorn4,    "Mix bus, desk polish",      { { "gain", 8 }, { "lf", 1 }, { "lg", 1.5f }, { "hf", 4 }, { "hg", 1.5f }, { "colour", 150 } } },
        { mModern,     "Drums, fast and punchy",    { { "gain", 54 }, { "colour", 200 } } },
        { mModern,     "Rhythm guitar, bite",       { { "gain", 60 }, { "colour", 300 } } },
        { mClassic,    "Snare, pushed low tap",     { { "gain", 63 }, { "tap", 1 }, { "colour", 200 } } },
        { mClassic,    "Bass DI, firm",             { { "gain", 60 }, { "colour", 250 } } },
    };
    return p;
}
// the values a preset gives: the shared strip (but not Input and Right, which belong to the track) and its own model;
// other models are left alone
inline std::vector<std::pair<int, float>> presetValues (const Preset& p)
{
    std::vector<std::pair<int, float>> out { { pModel, (float) p.model } };
    auto given = [&] (const std::string& id, float def) { for (auto& s : p.set) if (id == s.first) return s.second; return def; };
    const auto& t = table();
    for (int i = pColour; i < kGlobals; ++i) out.push_back ({ i, given (t.c[(size_t) i].id, t.c[(size_t) i].def) });
    const std::string prefix = std::string (models()[(size_t) p.model].id) + "_";
    for (int i = 0; i < t.count (p.model); ++i) { const auto& c = t.c[(size_t) param (p.model, i)]; out.push_back ({ param (p.model, i), given (c.id.substr (prefix.size()), c.def) }); }
    return out;
}
}
