#pragma once

// The80s: the 30 programs of a classic 1986 digital multi-effect, with their parameters, ranges and default values
// (taken from the unit's published preset program list). JUCE-free.
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

namespace e80
{
    enum class Algo
    {
        reverb, earlyRef1, earlyRef2, delayLR, stereoEcho, flange, chorus, phasing, tremolo, symphonic,
        noiseGate, compressor, reverbGate, pitchA, pitchB, pitchC, freezeA, freezeB, autoPan, trigPan, delayVibrato, parametricEq
    };

    enum class Kind { number, choice, action };

    struct ParamDef
    {
        std::string name;
        Kind kind = Kind::number;
        double min = 0, max = 1, step = 1, def = 0;
        int decimals = 0;
        std::string unit;
        double skew = 1.0;                     // > 1 gives finer control at the low end of the range
        std::vector<std::string> choices;      // for Kind::choice

        int numChoices() const { return (int) choices.size(); }

        // normalised 0..1 <-> value (snapped to the step, or a choice index)
        double fromNorm (double n) const
        {
            n = std::clamp (n, 0.0, 1.0);
            if (kind == Kind::choice) return std::round (n * (numChoices() - 1));
            if (kind == Kind::action) return 0.0;
            const double v = min + (max - min) * std::pow (n, skew);
            return snap (v);
        }
        double toNorm (double v) const
        {
            if (kind == Kind::choice) return numChoices() > 1 ? std::clamp (v, 0.0, (double) numChoices() - 1) / (numChoices() - 1) : 0.0;
            if (kind == Kind::action || max <= min) return 0.0;
            return std::pow (std::clamp ((v - min) / (max - min), 0.0, 1.0), 1.0 / skew);
        }
        double snap (double v) const
        {
            v = std::clamp (v, min, max);
            return step > 0 ? std::clamp (min + std::round ((v - min) / step) * step, min, max) : v;
        }
        // one press of a data key (larger steps further up a wide range)
        double nudge (double v, int dir) const
        {
            if (kind == Kind::choice) return std::clamp (std::round (v) + dir, 0.0, (double) numChoices() - 1);
            if (kind == Kind::action) return 0.0;
            double s = step;
            if (skew > 1.5) s = std::max (step, std::pow (10.0, std::floor (std::log10 (std::max (std::abs (v), step)))) * 0.1);
            return snap (v + dir * s);
        }
        std::string text (double v) const
        {
            if (kind == Kind::action) return "PUSH TRIGGER";
            if (kind == Kind::choice)
            {
                const int i = std::clamp ((int) std::lround (v), 0, std::max (0, numChoices() - 1));
                return choices.empty() ? std::string() : choices[(size_t) i];
            }
            char buf[64];
            std::snprintf (buf, sizeof buf, "%.*f%s", decimals, v, unit.c_str());
            return buf;
        }
    };

    struct Program
    {
        std::string name, type;
        Algo algo;
        std::vector<ParamDef> params;          // up to 9
        double balance = 100.0, outLevel = 100.0;
    };

    constexpr int kNumPrograms = 30;
    constexpr int kMaxParams = 9;

    //==============================================================================
    // Filter lists (1/3-octave steps, as on the unit)
    inline const std::vector<double>& hpfHz()      { static const std::vector<double> v { 0, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000 }; return v; }
    inline const std::vector<double>& lpfHz()      { static const std::vector<double> v { 1000, 1250, 1600, 2000, 2500, 3200, 4000, 5000, 6300, 8000, 10000, 11000, 0 }; return v; }
    inline const std::vector<double>& peqLpfHz()   { static const std::vector<double> v { 1000, 1250, 1600, 2000, 2500, 3200, 4000, 5000, 6300, 8000, 10000, 0 }; return v; }
    inline const std::vector<double>& midHz()      { static const std::vector<double> v { 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3200, 4000 }; return v; }
    inline const std::vector<double>& hiHz()       { static const std::vector<double> v { 800, 1000, 1250, 1600, 2000, 2500, 3200, 4000, 5000, 6300, 8000 }; return v; }

    inline std::string hzText (double hz)
    {
        if (hz <= 0) return "THRU";
        char b[32];
        if (hz >= 1000) std::snprintf (b, sizeof b, "%.*fkHz", std::fmod (hz, 1000.0) == 0 || hz >= 10000 ? 1 : 2, hz / 1000.0);
        else std::snprintf (b, sizeof b, "%.0fHz", hz);
        return b;
    }
    inline std::vector<std::string> names (const std::vector<double>& hz) { std::vector<std::string> s; for (double h : hz) s.push_back (hzText (h)); return s; }
    inline int indexOf (const std::vector<double>& v, double x) { for (size_t i = 0; i < v.size(); ++i) if (v[i] == x) return (int) i; return 0; }

    // Base key: OFF, C1 .. C6 (C3 = MIDI note 60)
    inline std::vector<std::string> baseKeyNames()
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        std::vector<std::string> v { "OFF" };
        for (int note = 36; note <= 96; ++note) v.push_back (std::string (n[note % 12]) + std::to_string (note / 12 - 2));
        return v;
    }
    inline int baseKeyNote (double index) { const int i = (int) std::lround (index); return i <= 0 ? -1 : 35 + i; }   // -1 = off

    //==============================================================================
    inline ParamDef num (const char* name, double mn, double mx, double step, int dec, const char* unit, double def, double skew = 1.0)
    {
        ParamDef p; p.name = name; p.kind = Kind::number; p.min = mn; p.max = mx; p.step = step; p.decimals = dec; p.unit = unit; p.def = def; p.skew = skew;
        return p;
    }
    inline ParamDef choice (const char* name, std::vector<std::string> list, int def)
    {
        ParamDef p; p.name = name; p.kind = Kind::choice; p.choices = std::move (list); p.def = def; p.min = 0; p.max = (double) p.choices.size() - 1; p.step = 1;
        return p;
    }
    inline ParamDef action (const char* name) { ParamDef p; p.name = name; p.kind = Kind::action; return p; }

    inline ParamDef hpf (double defHz)   { return choice ("HPF", names (hpfHz()), indexOf (hpfHz(), defHz)); }
    inline ParamDef lpf (double defHz)   { return choice ("LPF", names (lpfHz()), indexOf (lpfHz(), defHz)); }
    inline ParamDef msTime (const char* n, double mn, double mx, double def) { return num (n, mn, mx, 1, 0, "ms", def, 3.0); }
    inline ParamDef trgLevel (double def)  { return num ("TRG. LEVEL", 1, 100, 1, 0, "", def); }
    inline ParamDef trgDelay (double def)  { return num ("TRG. DLY", -100, 100, 1, 0, "ms", def); }
    inline ParamDef midiTrg (int def)      { return choice ("MIDI TRG.", { "OFF", "ON" }, def); }
    inline ParamDef pitch (const char* n, double def) { return num (n, -12, 12, 1, 0, "", def); }
    inline ParamDef fine (const char* n, double def)  { return num (n, -100, 100, 1, 0, "", def); }
    inline ParamDef baseKey()              { return choice ("BASE KEY", baseKeyNames(), 25); }   // C3

    inline ParamDef revTime (double def)   { return num ("REV TIME", 0.3, 99.0, 0.1, 1, "s", def, 3.0); }
    inline ParamDef high (double def)      { return num ("HIGH", 0.1, 1.0, 0.1, 1, "", def); }
    inline ParamDef preDelay (double def)  { return num ("DELAY", 0.1, 50.0, 0.1, 1, "ms", def, 2.0); }
    inline ParamDef erType (int def)       { return choice ("TYPE", { "HALL", "RANDOM", "REVERSE", "PLATE" }, def); }

    //==============================================================================
    inline const std::vector<Program>& programs()
    {
        static const std::vector<Program> p = []
        {
            std::vector<Program> v;
            auto add = [&] (const char* name, const char* type, Algo a, std::vector<ParamDef> ps, double bal = 100)
            {
                Program pr; pr.name = name; pr.type = type; pr.algo = a; pr.params = std::move (ps); pr.balance = bal; v.push_back (pr);
            };
            auto rev = [&] (const char* name, double rt, double hi, double dly, double hp, double lp)
            { add (name, "REV", Algo::reverb, { revTime (rt), high (hi), preDelay (dly), hpf (hp), lpf (lp) }); };

            rev ("REV 1 HALL", 2.6, 0.6, 30.0, 0, 8000);
            rev ("REV 2 ROOM", 1.5, 0.7, 20.0, 0, 8000);
            rev ("REV 3 VOCAL", 2.4, 0.5, 45.0, 80, 8000);
            rev ("REV 4 PLATE", 1.8, 0.7, 10.0, 40, 10000);
            auto er = [&] (const char* name, const char* type, Algo a, int t, double size, double live, double dly, double lp)
            {
                add (name, type, a, { erType (t), num ("ROOM SIZE", 0.1, 20.0, 0.1, 1, "", size, 2.0), num ("LIVENESS", 0, 10, 1, 0, "", live),
                                      num ("DELAY", 0.1, 400.0, 0.1, 1, "ms", dly, 3.0), lpf (lp) });
            };
            er ("EARLY REF. 1", "E/R 1", Algo::earlyRef1, 0, 2.0, 5, 10.0, 0);
            er ("EARLY REF. 2", "E/R 2", Algo::earlyRef2, 0, 2.0, 5, 10.0, 0);
            add ("DELAY L,R", "DELAY", Algo::delayLR, { num ("Lch DLY", 0.1, 500.0, 0.1, 1, "ms", 100.0, 2.0), num ("Lch F.B", -99, 99, 1, 0, "%", 0),
                                                         num ("Rch DLY", 0.1, 500.0, 0.1, 1, "ms", 200.0, 2.0), num ("Rch F.B", -99, 99, 1, 0, "%", 0), high (1.0) });
            add ("STEREO ECHO", "ECHO", Algo::stereoEcho, { num ("Lch DLY", 0.1, 250.0, 0.1, 1, "ms", 170.0, 2.0), num ("Lch F.B", -99, 99, 1, 0, "%", 60),
                                                             num ("Rch DLY", 0.1, 250.0, 0.1, 1, "ms", 178.0, 2.0), num ("Rch F.B", -99, 99, 1, 0, "%", 58), high (0.9) });
            auto modFrq = [] (double def) { return num ("MOD. FRQ", 0.1, 20.0, 0.1, 1, "Hz", def, 2.0); };
            auto pct = [] (const char* n, double def) { return num (n, 0, 100, 1, 0, "%", def); };
            add ("STEREO FLANGE A", "MOD.", Algo::flange, { modFrq (2.5), pct ("MOD. DEPTH", 50), num ("MOD. DLY", 0.1, 100.0, 0.1, 1, "ms", 1.2, 2.0), num ("F.B GAIN", 0, 99, 1, 0, "%", 35) }, 50);
            add ("STEREO FLANGE B", "MOD.", Algo::flange, { modFrq (0.5), pct ("MOD. DEPTH", 90), num ("MOD. DLY", 0.1, 100.0, 0.1, 1, "ms", 1.0, 2.0), num ("F.B GAIN", 0, 99, 1, 0, "%", 40) }, 75);
            add ("CHORUS A", "MOD.", Algo::chorus, { modFrq (0.2), pct ("DM DEPTH", 50), pct ("AM DEPTH", 40) });
            add ("CHORUS B", "MOD.", Algo::chorus, { modFrq (0.6), pct ("DM DEPTH", 50), pct ("AM DEPTH", 10) });
            add ("STEREO PHASING", "MOD.", Algo::phasing, { modFrq (1.1), pct ("MOD. DEPTH", 100), num ("MOD. DLY", 0.1, 8.0, 0.1, 1, "ms", 3.0) });
            add ("TREMOLO", "MOD.", Algo::tremolo, { modFrq (6.0), pct ("MOD. DEPTH", 50) });
            add ("SYMPHONIC", "MOD.", Algo::symphonic, { modFrq (0.7), pct ("MOD. DEPTH", 50) });
            er ("GATE REVERB", "E/R 2", Algo::earlyRef2, 1, 2.0, 5, 20.0, 6300);
            er ("REVERSE GATE", "E/R 2", Algo::earlyRef2, 2, 3.3, 5, 25.0, 0);
            add ("ADR-NOISE GATE", "GATE", Algo::noiseGate, { trgLevel (65), trgDelay (-7), msTime ("TRG. MSK", 5, 32000, 5), msTime ("ATTACK", 5, 32000, 5),
                                                               msTime ("DECAY", 5, 32000, 5), pct ("DECAY LVL", 100), msTime ("HOLD", 1, 30000, 90),
                                                               msTime ("RELEASE", 5, 32000, 5), midiTrg (0) });
            add ("COMPRESSOR", "GATE", Algo::compressor, { trgLevel (89), trgDelay (-25), msTime ("TRG. MSK", 5, 32000, 420), msTime ("ATTACK", 5, 32000, 22),
                                                            msTime ("HOLD", 1, 30000, 28), pct ("HOLD LEVEL", 1), msTime ("RELEASE", 5, 32000, 525), midiTrg (0) });
            add ("REVERB & GATE", "R&G", Algo::reverbGate, { revTime (2.0), high (0.6), preDelay (10.0), hpf (0), lpf (0), trgLevel (65),
                                                              msTime ("HOLD", 1, 30000, 150), msTime ("RELEASE", 5, 32000, 5), midiTrg (0) });
            auto pdly = [] (const char* n, double mx, double def) { return num (n, 0.1, mx, 0.1, 1, "ms", def, 3.0); };
            add ("PITCH CHANGE A", "PITCH", Algo::pitchA, { pitch ("PITCH", 0), fine ("FINE", 0), pdly ("DELAY", 400, 0.1), num ("F.B GAIN", 0, 99, 1, 0, "%", 0), baseKey() });
            add ("PITCH CHANGE B", "PITCH", Algo::pitchB, { pitch ("1 PITCH", 0), fine ("1 FINE", 8), pdly ("1 DLY", 400, 0.1),
                                                             pitch ("2 PITCH", 0), fine ("2 FINE", -8), pdly ("2 DLY", 400, 20.0) });
            add ("PITCH CHANGE C", "PITCH", Algo::pitchC, { pitch ("L PITCH", 0), fine ("L FINE", 10), pdly ("L DLY", 200, 0.1),
                                                             pitch ("R PITCH", 0), fine ("R FINE", -8), pdly ("R DLY", 200, 0.1) });
            add ("PITCH CHANGE D", "PITCH", Algo::pitchA, { pitch ("PITCH", 0), fine ("FINE", 0), pdly ("DELAY", 400, 0.1), num ("F.B GAIN", 0, 99, 1, 0, "%", 0), baseKey() });
            add ("FREEZE A", "FREEZE", Algo::freezeA, { choice ("REC MODE", { "MANUAL", "AUTO" }, 1), num ("TRG. DLY", -500, 500, 1, 0, "ms", -5),
                                                         action ("RECORD"), action ("OVER DUB"), action ("PLAY"),
                                                         num ("START", 0, 500, 1, 0, "", 0), num ("END", 0, 500, 1, 0, "", 500), choice ("INPUT TRG.", { "OFF", "ON" }, 0) });
            add ("FREEZE B", "FREEZE", Algo::freezeB, { choice ("REC MODE", { "MANUAL", "AUTO" }, 0), num ("TRG. DLY", -500, 500, 1, 0, "ms", -50),
                                                         action ("RECORD"), action ("OVER DUB"), action ("PLAY"),
                                                         pitch ("PITCH", 0), fine ("FINE", 0), baseKey() });
            add ("AUTO PAN", "PAN", Algo::autoPan, { num ("PAN SPEED", 0.1, 20.0, 0.1, 1, "Hz", 0.7, 2.0), choice ("DIRECTION", { "L<->R", "L->R", "L<-R" }, 0), pct ("DEPTH", 75) });
            add ("TRIGGERED PAN", "PAN", Algo::trigPan, { trgLevel (65), trgDelay (-10), msTime ("TRG. MSK", 5, 32000, 1000), msTime ("ATTACK", 5, 32000, 22),
                                                           msTime ("PANNING", 5, 32000, 525), msTime ("RELEASE", 5, 32000, 840),
                                                           choice ("DIRECTION", { "L->R", "L<-R" }, 0), pct ("L/R BALANCE", 30), midiTrg (0) });
            add ("DELAY VIBRATO", "VIB", Algo::delayVibrato, { trgLevel (100), num ("VIB DLY", 0, 30000, 1, 0, "ms", 400, 3.0), msTime ("VIB RISE", 5, 32000, 1400),
                                                                num ("VIB FRQ", 0.1, 20.0, 0.1, 1, "Hz", 7.0, 2.0), pct ("VIB DEPTH", 40), midiTrg (1) });
            add ("PARAMETRIC EQ.", "PEQ", Algo::parametricEq, { hpf (0), choice ("MID FRQ", names (midHz()), indexOf (midHz(), 500)),
                                                                num ("MID GAIN", -15, 15, 1, 0, "dB", 0), num ("MID Q", 0.5, 5.0, 0.1, 1, "", 1.0),
                                                                choice ("HI FRQ", names (hiHz()), indexOf (hiHz(), 2000)), num ("HI GAIN", -15, 15, 1, 0, "dB", 0),
                                                                num ("HI Q", 0.5, 5.0, 0.1, 1, "", 1.0), choice ("LPF", names (peqLpfHz()), (int) peqLpfHz().size() - 1),
                                                                num ("DLY", 0.1, 400.0, 0.1, 1, "ms", 0.1, 3.0) });
            return v;
        }();
        return p;
    }

    // the program's default values (as real values / choice indices), padded to 9
    inline std::array<double, kMaxParams> defaults (int program)
    {
        std::array<double, kMaxParams> d {};
        const auto& p = programs()[(size_t) std::clamp (program, 0, kNumPrograms - 1)];
        for (size_t i = 0; i < p.params.size(); ++i) d[i] = p.params[i].def;
        return d;
    }
}
