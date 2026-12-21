#pragma once

// The80s DSP engine: one mono input, a stereo effect output, 30 programs (see E80Programs.h). Runs at whatever rate it is
// prepared for: 31.25 kHz for the vintage sound (see E80Vintage.h), or the host's rate when clean. JUCE-free.
#include "E80Programs.h"
#include "Adaa.h"
#include <atomic>
#include <cstdint>
#include <cstring>

namespace e80
{
    constexpr double kPi = 3.141592653589793;
    constexpr double kTwoPi = 2.0 * kPi;

    inline float q16 (float x) { x = std::clamp (x, -1.0f, 1.0f); return std::round (x * 32767.0f) / 32767.0f; }
    inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
    // trigger level 1..100 -> threshold: higher is more sensitive (1 = 0 dBFS, 100 = -60 dBFS)
    inline double triggerThreshold (double level) { return dbToGain (-(std::clamp (level, 1.0, 100.0) - 1.0) * 60.0 / 99.0); }

    //==============================================================================
    class Delay
    {
    public:
        void allocate (int maxSamples)
        {
            int n = 1; while (n < maxSamples + 4) n <<= 1;
            buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        bool empty() const { return buf.empty(); }
        int capacity() const { return mask - 3; }
        void push (float x) { buf[(size_t) w] = quant ? q16 (x) : x; w = (w + 1) & mask; }
        float tap (int d) const { return buf[(size_t) ((w - 1 - std::clamp (d, 0, mask - 3)) & mask)]; }
        // fractional tap, cubic (Hermite) interpolation; d in samples back from the newest sample
        float tapf (double d) const
        {
            d = std::clamp (d, 1.0, (double) (mask - 4));
            const int i = (int) d; const float f = (float) (d - i);
            const float y0 = tap (i - 1), y1 = tap (i), y2 = tap (i + 1), y3 = tap (i + 2);
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        }
        bool quant = false;      // 16-bit words, as the original's delay memory
    private:
        std::vector<float> buf;
        int mask = 0, w = 0;
    };

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        bool on = false;
        void reset() { z1 = z2 = 0; }
        float process (float x)
        {
            if (! on) return x;
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
        void set (double B0, double B1, double B2, double A0, double A1, double A2)
        { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; on = true; }
        void off() { on = false; }
        void lowpass (double fs, double f, double q = 0.7071)
        {
            if (f <= 0 || f >= fs * 0.49) { off(); return; }
            const double w = kTwoPi * f / fs, c = std::cos (w), a = std::sin (w) / (2 * q);
            set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a);
        }
        void highpass (double fs, double f, double q = 0.7071)
        {
            if (f <= 0) { off(); return; }
            f = std::min (f, fs * 0.45);
            const double w = kTwoPi * f / fs, c = std::cos (w), a = std::sin (w) / (2 * q);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a);
        }
        void peak (double fs, double f, double q, double gainDb)
        {
            if (std::abs (gainDb) < 0.01 || f >= fs * 0.49) { off(); return; }
            const double A = std::pow (10.0, gainDb / 40.0), w = kTwoPi * f / fs, c = std::cos (w), a = std::sin (w) / (2 * q);
            set (1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A);
        }
    };

    struct OnePole                   // low-pass, DC gain 1
    {
        float a = 0, z = 0;
        void setCoeff (float c) { a = std::clamp (c, 0.0f, 0.9999f); }
        void setCutoff (double fs, double f) { a = f <= 0 || f >= fs * 0.49 ? 0.0f : (float) std::exp (-kTwoPi * f / fs); }
        float process (float x) { z = (1 - a) * x + a * z; return z; }
    };

    struct Allpass                   // Schroeder all-pass on its own delay
    {
        Delay d; int len = 1; float g = 0.6f;
        float process (float x) { const float v = d.tap (len - 1); const float u = x + g * v; d.push (u); return v - g * u; }
    };

    // Two-tap crossfading delay-line pitch shifter (the classic sampler-free design), with a base delay.
    struct PitchVoice
    {
        double phase = 0.0, ratio = 1.0;
        int window = 1200;
        float read (const Delay& line, double baseDelay)
        {
            const double p2 = std::fmod (phase + 0.5, 1.0);
            const double d1 = baseDelay + phase * window, d2 = baseDelay + p2 * window;
            const float g1 = (float) std::sin (kPi * phase), g2 = (float) std::sin (kPi * p2);
            const float y = g1 * g1 * line.tapf (d1) + g2 * g2 * line.tapf (d2);
            phase -= (ratio - 1.0) / window;                       // the read pointer moves 'ratio' samples per sample
            phase -= std::floor (phase);
            return y;
        }
    };

    // ADR envelope with trigger mask, as on the gate / pan programs
    struct TriggerEnv
    {
        enum Stage { idle, attack, decay, hold, release };
        Stage stage = idle;
        double env = 0, maskLeft = 0;
        bool above = false;
    };

    //==============================================================================
    class Engine
    {
    public:
        void prepare (double sampleRate, bool vintageWords)
        {
            fs = sampleRate;
            const auto ms = [&] (double m) { return (int) std::ceil (m * 0.001 * fs); };
            lineA.allocate (ms (1000)); lineB.allocate (ms (1000)); lineC.allocate (ms (500));
            pre.allocate (ms (110));
            for (auto& l : fdn) l.allocate (ms (130));
            for (auto& a : diff) a.d.allocate (ms (40));
            for (auto& a : erDiff) a.d.allocate (ms (60));
            freezeBuf.assign ((size_t) ms (500), 0.0f);
            history.allocate (ms (520));
            for (Delay* d : { &lineA, &lineB, &lineC, &pre, &history }) d->quant = vintageWords;
            for (auto& l : fdn) l.quant = vintageWords;
            setProgram (program, true);
        }

        int getProgram() const { return program; }

        void setProgram (int p, bool force = false)
        {
            p = std::clamp (p, 0, kNumPrograms - 1);
            if (p == program && ! force) return;
            program = p;
            algo = programs()[(size_t) p].algo;
            clearState();
            values = defaults (p);
            dirty = true;
            fadeIn = 0.0f;
        }

        // real parameter values for the current program (see ParamDef::fromNorm)
        void setValues (const std::array<double, kMaxParams>& v) { if (v != values) { values = v; dirty = true; } }

        void trigger()           { pendingTrigger = true; }                    // foot switch / trigger key
        void noteOn (int note)   { lastNote = note; notesHeld++; pendingTrigger = true; midiTrigger = true; }
        void noteOff (int)       { notesHeld = std::max (0, notesHeld - 1); }
        void record()            { freezeCmd = 1; }
        void overdub()           { freezeCmd = 2; }
        void play()              { freezeCmd = 3; }

        // for the display
        int freezeState() const  { return (int) fz; }                         // 0 idle, 1 waiting, 2 recording, 3 playing, 4 overdub
        double envelopeLevel() const { return std::max (gate.env, rgGate.env); }

        void process (const float* in, float* outL, float* outR, int n)
        {
            if (dirty) { update(); dirty = false; }
            const float fadeStep = (float) (1.0 / (0.03 * fs));
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0;
                const float x = in[i];
                history.push (x);
                switch (algo)
                {
                    case Algo::reverb:       reverb (x, l, r); break;
                    case Algo::reverbGate:   reverb (x, l, r); gateReverb (x, l, r); break;
                    case Algo::earlyRef1:
                    case Algo::earlyRef2:    early (x, l, r); break;
                    case Algo::delayLR:      delayLR (x, l, r, false); break;
                    case Algo::stereoEcho:   delayLR (x, l, r, true); break;
                    case Algo::flange:       flange (x, l, r); break;
                    case Algo::chorus:       chorus (x, l, r); break;
                    case Algo::phasing:      phasing (x, l, r); break;
                    case Algo::tremolo:      tremolo (x, l, r); break;
                    case Algo::symphonic:    symphonic (x, l, r); break;
                    case Algo::noiseGate:    noiseGate (x, l, r); break;
                    case Algo::compressor:   compressor (x, l, r); break;
                    case Algo::pitchA:       pitchA (x, l, r); break;
                    case Algo::pitchB:
                    case Algo::pitchC:       pitchBC (x, l, r); break;
                    case Algo::freezeA:
                    case Algo::freezeB:      freeze (x, l, r); break;
                    case Algo::autoPan:      autoPan (x, l, r); break;
                    case Algo::trigPan:      trigPan (x, l, r); break;
                    case Algo::delayVibrato: delayVibrato (x, l, r); break;
                    case Algo::parametricEq: peq (x, l, r); break;
                }
                pendingTrigger = false;
                midiTrigger = false;
                if (fadeIn < 1.0f) { fadeIn = std::min (1.0f, fadeIn + fadeStep); l *= fadeIn; r *= fadeIn; }
                outL[i] = std::clamp (l, -4.0f, 4.0f);
                outR[i] = std::clamp (r, -4.0f, 4.0f);
            }
        }

    private:
        double v (int i) const { return values[(size_t) i]; }
        int samples (double ms) const { return (int) std::lround (ms * 0.001 * fs); }
        double hpfOf (int i) const { return hpfHz()[(size_t) std::clamp ((int) std::lround (v (i)), 0, (int) hpfHz().size() - 1)]; }
        double lpfOf (int i, const std::vector<double>& list = lpfHz()) const { return list[(size_t) std::clamp ((int) std::lround (v (i)), 0, (int) list.size() - 1)]; }
        double timeCoeff (double ms) const { return 1.0 / std::max (1.0, ms * 0.001 * fs); }     // per-sample linear step for a ramp of 'ms'

        void clearState()
        {
            for (Delay* d : { &lineA, &lineB, &lineC, &pre }) if (! d->empty()) d->clear();
            for (auto& l : fdn) if (! l.empty()) l.clear();
            for (auto& a : diff) if (! a.d.empty()) a.d.clear();
            for (auto& a : erDiff) if (! a.d.empty()) a.d.clear();
            for (auto* b : { &hp, &lp, &hp2, &lp2, &eqMid, &eqHi }) b->reset();
            for (auto& d : damp) d.z = 0;
            fbDampL.z = fbDampR.z = 0;
            for (auto& ph : lfo) ph = 0;
            gate = {}; rgGate = {}; level = 0; compGain = 1; compHold = 0;
            pending = -1;
            fz = FreezeState::idle; fzPos = 0; fzLen = 0;
            vibCount = 0; vibDepth = 0; vibActive = false;
            fbL = fbR = 0;
            flangeSatA.reset(); flangeSatB.reset(); pitchSat.reset();
            for (auto& vc : voices) vc.phase = 0;
        }

        // derived settings, worked out whenever the values change
        void update()
        {
            switch (algo)
            {
                case Algo::reverb:
                case Algo::reverbGate:    setupReverb(); break;
                case Algo::earlyRef1:
                case Algo::earlyRef2:     setupEarly(); break;
                case Algo::delayLR:
                case Algo::stereoEcho:
                {
                    const double hi = v (4);
                    if (hi >= 0.999) { fbDampL.a = fbDampR.a = 0; }
                    else { const double fc = 800.0 * std::pow (std::min (15000.0, fs * 0.45) / 800.0, (hi - 0.1) / 0.9); fbDampL.setCutoff (fs, fc); fbDampR.a = fbDampL.a; }
                    break;
                }
                case Algo::parametricEq:
                    hp.highpass (fs, hpfOf (0));
                    eqMid.peak (fs, midHz()[(size_t) std::clamp ((int) v (1), 0, (int) midHz().size() - 1)], v (3), v (2));
                    eqHi.peak (fs, hiHz()[(size_t) std::clamp ((int) v (4), 0, (int) hiHz().size() - 1)], v (6), v (5));
                    lp.lowpass (fs, lpfOf (7, peqLpfHz()));
                    break;
                default: break;
            }
            for (auto& vc : voices) vc.window = std::max (64, (int) (0.04 * fs));
        }

        //==========================================================================
        // Reverbs: input filters, pre-delay, early reflections, 4 diffusers, then an 8-line feedback delay network
        // with a damping filter in every line (HIGH = the treble's decay time as a fraction of REV TIME).
        void setupReverb()
        {
            const int type = (int) (program % 4);                    // 0 hall, 1 room, 2 vocal, 3 plate (programs 1-4; R&G uses hall)
            const int t = algo == Algo::reverbGate ? 0 : type;
            static const double base[8] = { 37.1, 41.9, 47.3, 53.3, 59.9, 66.7, 73.1, 79.7 };
            static const double scale[4] = { 1.0, 0.52, 0.82, 0.38 };
            static const double diffMs[4] = { 4.7, 3.6, 12.7, 9.3 };
            const double rt = std::max (0.3, v (0)), hi = std::clamp (v (1), 0.1, 1.0);
            const double fRef = std::min (6000.0, fs * 0.3);
            for (int k = 0; k < 8; ++k)
            {
                fdnLen[k] = std::max (8, samples (base[k] * scale[t]));
                fdnGain[k] = (float) std::min (0.99995, std::pow (10.0, -3.0 * fdnLen[k] / (rt * fs)));
                // damping: one-pole low-pass whose gain at fRef makes the treble decay hi * RT
                const double gHf = std::pow (10.0, -3.0 * fdnLen[k] / (hi * rt * fs));
                const double r = std::clamp (gHf / fdnGain[k], 0.0, 1.0), c = std::cos (kTwoPi * fRef / fs), r2 = r * r;
                double a = 0.0;
                if (r < 0.9999)
                {
                    const double B = 1.0 - r2 * c, disc = B * B - (1.0 - r2) * (1.0 - r2);
                    a = (B - std::sqrt (std::max (0.0, disc))) / (1.0 - r2);
                }
                damp[k].setCoeff ((float) a);
            }
            for (int k = 0; k < 4; ++k) { diff[k].len = std::max (2, samples (diffMs[k] * (t == 3 ? 0.6 : 1.0))); diff[k].g = t == 3 ? 0.75f : 0.62f; }
            hp.highpass (fs, hpfOf (3));
            lp.lowpass (fs, lpfOf (4));
            preLen = std::max (1, samples (v (2)));
            // early reflections (none for the plate)
            static const double erT[4][6] = { { 13, 19, 27, 34, 43, 59 }, { 5, 8, 11, 15, 19, 24 }, { 17, 29, 41, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0 } };
            static const double erG[4][6] = { { 0.5, 0.42, 0.36, 0.3, 0.24, 0.18 }, { 0.5, 0.45, 0.38, 0.3, 0.25, 0.2 }, { 0.3, 0.24, 0.18, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0 } };
            revEr.clear();
            for (int k = 0; k < 6; ++k)
                if (erG[t][k] > 0) revEr.push_back ({ samples (erT[t][k]), (float) erG[t][k] * (k % 2 ? -1.0f : 1.0f), k % 2 });
            revWet = t == 1 ? 0.9f : (t == 3 ? 0.75f : 0.8f);
        }

        void reverb (float x, float& l, float& r)
        {
            float u = lp.process (hp.process (x));
            pre.push (u);
            const float d = pre.tap (preLen);
            lineC.push (d);                                         // early reflections read from after the pre-delay
            float erL = 0, erR = 0;
            for (auto& e : revEr) (e.side ? erR : erL) += e.gain * lineC.tap (e.time);

            float s = d;
            for (auto& a : diff) s = a.process (s);

            // slow modulation on two lines keeps the tail smooth
            lfo[0] += 0.53 / fs; lfo[1] += 0.71 / fs; lfo[0] -= std::floor (lfo[0]); lfo[1] -= std::floor (lfo[1]);
            const double depth = 0.0006 * fs;
            float o[8];
            for (int k = 0; k < 8; ++k)
            {
                const double dd = k == 0 ? fdnLen[0] + depth * (1 + std::sin (kTwoPi * lfo[0]))
                                : k == 5 ? fdnLen[5] + depth * (1 + std::sin (kTwoPi * lfo[1])) : (double) fdnLen[k];
                o[k] = damp[k].process (fdn[k].tapf (dd)) * fdnGain[k];
            }
            float sum = 0; for (float y : o) sum += y;
            sum *= 0.25f;                                           // Householder: I - 2/N
            static const float sign[8] = { 1, -1, 1, -1, -1, 1, -1, 1 };
            for (int k = 0; k < 8; ++k) fdn[k].push (o[k] - sum + 0.35f * sign[k] * s);
            l = revWet * 0.5f * (o[0] - o[2] + o[4] - o[6]) + erL;
            r = revWet * 0.5f * (o[1] - o[3] + o[5] - o[7]) + erR;
        }

        // Reverb & Gate: the reverb's output opens while the input is above the trigger level (or on MIDI notes), then holds
        // and releases
        void gateReverb (float x, float& l, float& r)
        {
            const bool midiOnly = v (8) > 0.5;
            const double thr = triggerThreshold (v (5));
            level = std::max ((double) std::abs (x), level * (1.0 - 1.0 / (0.03 * fs)));
            const bool hot = midiOnly ? (notesHeld > 0 || midiTrigger) : level > thr;
            auto& g = rgGate;
            if (hot) { g.stage = TriggerEnv::hold; g.maskLeft = v (6) * 0.001 * fs; g.env = std::min (1.0, g.env + timeCoeff (1.0)); }
            else if (g.stage == TriggerEnv::hold) { if (--g.maskLeft <= 0) g.stage = TriggerEnv::release; }
            else if (g.stage == TriggerEnv::release) { g.env -= timeCoeff (v (7)); if (g.env <= 0) { g.env = 0; g.stage = TriggerEnv::idle; } }
            l *= (float) g.env; r *= (float) g.env;
        }

        //==========================================================================
        // Early reflections: a pattern of taps per type (hall, random, reverse, plate), stretched by ROOM SIZE and shaped by
        // LIVENESS. E/R 2 is denser and diffused (also used by Gate Reverb and Reverse Gate).
        struct Tap { int time; float gain; int side; };
        void setupEarly()
        {
            const int type = std::clamp ((int) v (0), 0, 3);
            const double size = v (1), live = v (2);
            const bool dense = algo == Algo::earlyRef2;
            const int n = dense ? 36 : 18;
            const double span = size * 20.0;                        // ms
            const int start = samples (v (3));
            erTaps.clear();
            uint32_t seed = 12345u + (uint32_t) type * 977u;
            auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; };
            double sumSq[2] = { 0, 0 };
            for (int side = 0; side < 2; ++side)
                for (int k = 0; k < n; ++k)
                {
                    double p = 0.0, g = 1.0;
                    switch (type)
                    {
                        case 0: p = std::pow ((k + 0.5 + 0.4 * (rnd() - 0.5)) / n, 1.6); g = 0.9 * (1.0 - 0.6 * p) * (0.8 + 0.4 * rnd()); break;
                        case 1: p = rnd(); g = 0.3 + 0.7 * rnd(); break;
                        case 2: p = (k + 0.5 + 0.3 * (rnd() - 0.5)) / n; g = 0.15 + 0.85 * p; break;
                        default: p = (k + 0.5 + 0.15 * (rnd() - 0.5)) / n; g = 0.8 * (1.0 - 0.5 * p); break;
                    }
                    p = std::clamp (p, 0.0, 1.0);
                    g *= std::pow (10.0, -(10.0 - live) * 4.0 * p / 20.0);   // liveness 0: -40 dB over the span, 10: flat
                    const float sg = (rnd() < 0.5 ? -1.0f : 1.0f);
                    erTaps.push_back ({ start + samples (p * span), (float) g * sg, side });
                    sumSq[side] += g * g;
                }
            for (auto& t : erTaps) t.gain /= (float) std::sqrt (std::max (1e-9, sumSq[t.side])) * 1.2f;
            lp.lowpass (fs, lpfOf (4));
            lp2.lowpass (fs, lpfOf (4));
            static const double dms[2] = { 1.3, 2.1 };
            for (int k = 0; k < 2; ++k) { erDiff[k].len = std::max (2, samples (dms[k] * std::clamp (size, 0.5, 4.0))); erDiff[k].g = 0.55f; }
        }

        void early (float x, float& l, float& r)
        {
            lineA.push (x);
            float a = 0, b = 0;
            for (auto& t : erTaps) (t.side ? b : a) += t.gain * lineA.tap (t.time);
            if (algo == Algo::earlyRef2) { a = erDiff[0].process (a); b = erDiff[1].process (b); }
            l = lp.process (a);
            r = lp2.process (b);
        }

        //==========================================================================
        // Delay L,R (independent) and Stereo Echo (the feedback crosses to the other side), HIGH damps the repeats
        void delayLR (float x, float& l, float& r, bool cross)
        {
            const double dl = v (0), dr = v (2), fl = v (1) * 0.01, fr = v (3) * 0.01;
            const float outL = lineA.tapf (std::max (1.0, dl * 0.001 * fs));
            const float outR = lineB.tapf (std::max (1.0, dr * 0.001 * fs));
            const float rl = fbDampL.process (outL), rr = fbDampR.process (outR);
            if (cross) { lineA.push (x + (float) fl * rr); lineB.push (x + (float) fr * rl); }
            else       { lineA.push (x + (float) fl * rl); lineB.push (x + (float) fr * rr); }
            l = outL; r = outR;
        }

        float advance (int k, double hz) { lfo[k] += hz / fs; lfo[k] -= std::floor (lfo[k]); return (float) lfo[k]; }

        // Stereo flange: a modulated delay per side (opposite LFO phases) with feedback; the comb comes from the mix with the dry
        void flange (float x, float& l, float& r)
        {
            const double base = v (2) * 0.001 * fs, depth = v (1) * 0.01 * 0.95, fb = v (3) * 0.01;
            const double ph = kTwoPi * advance (0, v (0));
            const float a = lineA.tapf (std::max (1.0, base * (1.0 + depth * std::sin (ph))));
            const float b = lineB.tapf (std::max (1.0, base * (1.0 - depth * std::sin (ph))));
            // feedback saturation, alias-suppressed without oversampling (second-order ADAA, see Adaa.h)
            lineA.push ((float) flangeSatA.process (x + (float) fb * a));
            lineB.push ((float) flangeSatB.process (x + (float) fb * b));
            l = a; r = b;
        }

        // Chorus: delay modulation (DM) and amplitude modulation (AM), two voices in quadrature, mixed with the direct sound
        void chorus (float x, float& l, float& r)
        {
            lineA.push (x);
            const double ph = kTwoPi * advance (0, v (0));
            const double base = 0.012 * fs, exc = v (1) * 0.01 * 0.006 * fs, am = v (2) * 0.01;
            const float vl = lineA.tapf (base + exc * std::sin (ph)), vr = lineA.tapf (base + exc * std::cos (ph));
            const float gl = (float) (1.0 - am * 0.5 * (1.0 + std::cos (ph))), gr = (float) (1.0 - am * 0.5 * (1.0 - std::sin (ph)));
            l = 0.7f * x + 0.7f * gl * vl;
            r = 0.7f * x + 0.7f * gr * vr;
        }

        // Stereo phasing: very short modulated delays mixed with the direct sound, opposite phases left and right
        void phasing (float x, float& l, float& r)
        {
            lineA.push (x);
            const double ph = kTwoPi * advance (0, v (0));
            const double base = v (2) * 0.001 * fs, depth = v (1) * 0.01 * 0.9;
            l = 0.5f * (x + lineA.tapf (std::max (1.0, base * (1.0 + depth * std::sin (ph)))));
            r = 0.5f * (x + lineA.tapf (std::max (1.0, base * (1.0 - depth * std::sin (ph)))));
        }

        void tremolo (float x, float& l, float& r)
        {
            const double ph = kTwoPi * advance (0, v (0));
            const float g = (float) (1.0 - v (1) * 0.01 * 0.5 * (1.0 - std::cos (ph)));
            l = r = x * g;
        }

        // Symphonic: three modulated voices at related rates spread across the stereo field
        void symphonic (float x, float& l, float& r)
        {
            lineA.push (x);
            const double f = v (0), exc = v (1) * 0.01 * 0.004 * fs;
            const double p1 = kTwoPi * advance (0, f), p2 = kTwoPi * advance (1, f * 1.31), p3 = kTwoPi * advance (2, f * 0.77);
            const float v1 = lineA.tapf (0.008 * fs + exc * std::sin (p1));
            const float v2 = lineA.tapf (0.011 * fs + exc * std::sin (p2 + 2.1));
            const float v3 = lineA.tapf (0.014 * fs + exc * std::sin (p3 + 4.2));
            l = 0.5f * x + 0.6f * v1 + 0.4f * v2;
            r = 0.5f * x + 0.6f * v3 - 0.4f * v2;
        }

        //==========================================================================
        // Triggers. TRG. DLY < 0 delays the audio (the envelope starts before the sound reaches it); > 0 delays the trigger.
        bool detect (float x, double levelParam, bool midiOnly, double maskMs, TriggerEnv& e)
        {
            level = std::max ((double) std::abs (x), level * (1.0 - 1.0 / (0.005 * fs)));
            const bool nowAbove = level > triggerThreshold (levelParam);
            bool fire = false;
            if (midiOnly) fire = midiTrigger;
            else if (nowAbove && ! e.above) fire = true;
            e.above = nowAbove;
            if (pendingTrigger && ! midiTrigger) fire = true;      // the trigger key always fires
            if (e.maskLeft > 0) { e.maskLeft -= 1; fire = false; }
            if (fire) e.maskLeft = maskMs * 0.001 * fs;
            return fire;
        }
        float delayedAudio (float x, double trgDlyMs)
        {
            lineB.push (x);
            return trgDlyMs < 0 ? lineB.tap (samples (-trgDlyMs)) : x;
        }
        bool delayedTrigger (bool fired, double trgDlyMs)
        {
            if (trgDlyMs <= 0) return fired;
            if (fired && pending < 0) pending = samples (trgDlyMs);
            if (pending >= 0 && pending-- == 0) { pending = -1; return true; }
            return false;
        }

        void noiseGate (float x, float& l, float& r)
        {
            const double td = v (1);
            const float a = delayedAudio (x, td);
            const bool fire = delayedTrigger (detect (x, v (0), v (8) > 0.5, v (2), gate), td);
            auto& g = gate;
            if (fire) g.stage = TriggerEnv::attack;
            switch (g.stage)
            {
                case TriggerEnv::attack:  g.env += timeCoeff (v (3)); if (g.env >= 1) { g.env = 1; g.stage = TriggerEnv::decay; } break;
                case TriggerEnv::decay:   g.env -= timeCoeff (v (4)) * (1.0 - v (5) * 0.01); if (g.env <= v (5) * 0.01) { g.env = v (5) * 0.01; g.stage = TriggerEnv::hold; holdLeft = v (6) * 0.001 * fs; } break;
                case TriggerEnv::hold:    if (--holdLeft <= 0) g.stage = TriggerEnv::release; break;
                case TriggerEnv::release: g.env -= timeCoeff (v (7)) * std::max (0.05, v (5) * 0.01); if (g.env <= 0) { g.env = 0; g.stage = TriggerEnv::idle; } break;
                default: break;
            }
            l = r = a * (float) g.env;
        }

        // Compressor: TRG. LEVEL sets the threshold (higher = lower threshold, 89 is about -27 dB); above it the gain comes
        // down within ATTACK. HOLD LEVEL sets how hard (100 % = no compression, 1 % = about 6:1); the gain stays down for HOLD,
        // then recovers within RELEASE. A negative TRG. DLY looks ahead. Make-up gain gives back half the reduction at full scale.
        void compressor (float x, float& l, float& r)
        {
            const double td = v (1);
            const float a = delayedAudio (x, td);
            level = std::max ((double) std::abs (x), level * (1.0 - 1.0 / (0.01 * fs)));
            const double thr = dbToGain (-std::clamp (v (0), 1.0, 100.0) * 0.3);
            const double ratio = 1.0 + 5.0 * (1.0 - v (5) * 0.01);
            double target = 1.0;
            if (level > thr) target = std::pow (level / thr, 1.0 / ratio - 1.0);
            if (target < compGain) { compGain += (target - compGain) * timeCoeff (v (3)) * 4.0; compHold = v (4) * 0.001 * fs; }
            else if (compHold > 0) compHold -= 1;
            else compGain += (target - compGain) * timeCoeff (v (6)) * 4.0;
            compGain = std::clamp (compGain, 0.0, 1.0);
            const double makeUp = std::pow (1.0 / thr, 0.5 * (1.0 - 1.0 / ratio));
            l = r = a * (float) (compGain * std::min (makeUp, 6.0));
        }

        //==========================================================================
        double ratioFor (double semis, double cents) const { return std::pow (2.0, (semis + cents / 100.0) / 12.0); }

        // Pitch A / D: one shifted voice with feedback; with BASE KEY set, MIDI notes set the interval (note - base key)
        void pitchA (float x, float& l, float& r)
        {
            double semis = v (0);
            const int base = baseKeyNote (v (4));
            if (base >= 0 && lastNote >= 0) semis = std::clamp (lastNote - base, -24, 24);
            voices[0].ratio = ratioFor (semis, v (1));
            lineA.push (x + (float) (v (3) * 0.01) * fbL);
            const float y = voices[0].read (lineA, std::max (1.0, v (2) * 0.001 * fs));
            fbL = (float) pitchSat.process (y);       // tanh, alias-suppressed
            l = r = y;
        }

        // Pitch B / C: two voices, one left and one right, each with its own interval and delay
        void pitchBC (float x, float& l, float& r)
        {
            lineA.push (x);
            voices[0].ratio = ratioFor (v (0), v (1));
            voices[1].ratio = ratioFor (v (3), v (4));
            l = voices[0].read (lineA, std::max (1.0, v (2) * 0.001 * fs));
            r = voices[1].read (lineA, std::max (1.0, v (5) * 0.001 * fs));
        }

        //==========================================================================
        // Freeze: a 500 ms sampler. RECORD (now, or AUTO when the input passes about -40 dB), OVER DUB adds to what is there,
        // PLAY (or a MIDI note, or the input with INPUT TRG. on) plays it once: from START to END (A), or at PITCH / FINE and
        // the MIDI note relative to BASE KEY (B). A negative TRG. DLY catches the start of the sound from just before it.
        enum class FreezeState { idle = 0, waiting = 1, recording = 2, playing = 3, overdub = 4 };
        void freeze (float x, float& l, float& r)
        {
            const bool isA = algo == Algo::freezeA;
            const int len = (int) freezeBuf.size();
            const double td = v (1);
            const int cmd = freezeCmd.exchange (0);
            const bool autoMode = v (0) > 0.5;
            level = std::max ((double) std::abs (x), level * (1.0 - 1.0 / (0.01 * fs)));

            auto startRecording = [&] (bool dub)
            {
                fz = dub ? FreezeState::overdub : FreezeState::recording;
                fzRec = 0;
                if (td < 0)       // copy the pre-roll from the input history
                {
                    const int pre = std::min (samples (-td), len - 1);
                    for (int k = 0; k < pre; ++k)
                    {
                        const float h = history.tap (pre - 1 - k);
                        freezeBuf[(size_t) k] = dub ? freezeBuf[(size_t) k] + h : h;
                    }
                    fzRec = pre;
                    fzDelay = 0;
                }
                else fzDelay = samples (td);
            };
            auto startPlay = [&]
            {
                fz = FreezeState::playing;
                const int a = isA ? std::clamp (samples (v (5)), 0, len - 1) : 0;
                const int b = isA ? std::clamp (samples (v (6)), a + 1, len) : len;
                fzPos = a; fzEnd = b;
                fzRate = 1.0;
                if (! isA)
                {
                    double semis = v (5);
                    const int base = baseKeyNote (v (7));
                    if (base >= 0 && lastNote >= 0 && midiTrigger) semis = std::clamp (lastNote - base, -24, 24);
                    fzRate = ratioFor (semis, v (6));
                }
            };

            if (cmd == 1) { if (autoMode) fz = FreezeState::waiting; else startRecording (false); }
            if (cmd == 2) startRecording (true);
            if (cmd == 3) startPlay();
            if (pendingTrigger && (fz == FreezeState::idle || fz == FreezeState::playing)) startPlay();   // MIDI note or the trigger key; never interrupts a recording
            if (isA && v (7) > 0.5 && fz == FreezeState::idle)
            {
                const bool above = level > 0.03;
                if (above && ! freezeAbove) startPlay();
                freezeAbove = above;
            }
            if (fz == FreezeState::waiting && level > 0.01) startRecording (false);

            l = r = 0;
            if (fz == FreezeState::recording || fz == FreezeState::overdub)
            {
                if (fzDelay > 0) --fzDelay;
                else if (fzRec < len)
                {
                    float& s = freezeBuf[(size_t) fzRec];
                    if (fz == FreezeState::overdub) { l = r = s; s = std::clamp (s + x, -1.5f, 1.5f); }
                    else s = x;
                    if (++fzRec >= len) fz = FreezeState::idle;
                }
            }
            else if (fz == FreezeState::playing)
            {
                const int i = (int) fzPos;
                if (i + 1 >= fzEnd) fz = FreezeState::idle;
                else
                {
                    const float f = (float) (fzPos - i);
                    l = r = freezeBuf[(size_t) i] * (1 - f) + freezeBuf[(size_t) i + 1] * f;
                    fzPos += fzRate;
                }
            }
        }

        //==========================================================================
        static void panGains (double s, float& gl, float& gr)          // s -1 .. 1, constant power, unity in the centre
        {
            const double th = (std::clamp (s, -1.0, 1.0) + 1.0) * kPi * 0.25;
            gl = (float) (std::cos (th) * 1.4142135623730951);
            gr = (float) (std::sin (th) * 1.4142135623730951);
        }

        void autoPan (float x, float& l, float& r)
        {
            const double p = advance (0, v (0)), depth = v (2) * 0.01;
            const int dir = (int) v (1);
            const double s = dir == 0 ? std::sin (kTwoPi * p) : (dir == 1 ? 2.0 * p - 1.0 : 1.0 - 2.0 * p);
            float gl, gr; panGains (s * depth, gl, gr);
            l = x * gl; r = x * gr;
        }

        // Triggered pan: on a trigger the sound fades in within ATTACK, travels across in PANNING, then fades out in RELEASE
        void trigPan (float x, float& l, float& r)
        {
            const double td = v (1);
            const float a = delayedAudio (x, td);
            const bool fire = delayedTrigger (detect (x, v (0), v (8) > 0.5, v (2), gate), td);
            auto& g = gate;
            if (fire) { g.stage = TriggerEnv::attack; panPos = 0; }
            const double travel = 1.0 / std::max (1.0, v (4) * 0.001 * fs);
            switch (g.stage)
            {
                case TriggerEnv::attack:  g.env += timeCoeff (v (3)); panPos += travel; if (g.env >= 1) { g.env = 1; g.stage = TriggerEnv::decay; } break;
                case TriggerEnv::decay:   panPos += travel; if (panPos >= 1) { panPos = 1; g.stage = TriggerEnv::release; } break;
                case TriggerEnv::release: g.env -= timeCoeff (v (5)); if (g.env <= 0) { g.env = 0; g.stage = TriggerEnv::idle; } break;
                default: break;
            }
            const double b = std::max (0.0, v (7) * 0.01);
            const double width = 0.3 + 0.7 * b;                          // L/R BALANCE: how far across the sound travels
            double s = (std::min (panPos, 1.0) * 2.0 - 1.0) * width;
            if ((int) v (6) == 1) s = -s;
            float gl, gr; panGains (s, gl, gr);
            l = a * (float) g.env * gl; r = a * (float) g.env * gr;
        }

        // Delay vibrato: after a trigger, the vibrato waits VIB DLY, then grows over VIB RISE to VIB DEPTH (like a singer's)
        void delayVibrato (float x, float& l, float& r)
        {
            const bool midiOnly = v (5) > 0.5;
            level = std::max ((double) std::abs (x), level * (1.0 - 1.0 / (0.02 * fs)));
            const double thr = triggerThreshold (v (0));
            const bool above = level > thr;
            bool fire = midiOnly ? midiTrigger : (above && ! vibAbove);
            if (pendingTrigger && ! midiTrigger) fire = true;
            vibAbove = above;
            if (fire) { vibActive = true; vibCount = 0; vibDepth = 0; }
            if (vibActive)
            {
                const double waitS = v (1) * 0.001 * fs;
                if (vibCount < waitS) vibCount += 1;
                else vibDepth = std::min (1.0, vibDepth + timeCoeff (v (2)));
                const bool released = midiOnly ? notesHeld == 0 : level < thr * 0.5;
                if (released) { vibActive = false; vibDepth = 0; }
            }
            lineA.push (x);
            const double ph = kTwoPi * advance (0, v (3));
            const double exc = vibDepth * v (4) * 0.01 * 0.0025 * fs;
            l = r = lineA.tapf (0.004 * fs + exc * std::sin (ph));
        }

        void peq (float x, float& l, float& r)
        {
            float y = lp.process (eqHi.process (eqMid.process (hp.process (x))));
            lineA.push (y);
            l = r = lineA.tapf (std::max (1.0, v (8) * 0.001 * fs));
        }

        //==========================================================================
        double fs = 31250.0;
        int program = 0;
        Algo algo = Algo::reverb;
        std::array<double, kMaxParams> values {};
        bool dirty = true;
        float fadeIn = 1.0f;

        Delay lineA, lineB, lineC, pre, history;
        std::array<Delay, 8> fdn;
        std::array<int, 8> fdnLen {};
        std::array<float, 8> fdnGain {};
        std::array<OnePole, 8> damp;
        std::array<Allpass, 4> diff;
        std::array<Allpass, 2> erDiff;
        std::vector<Tap> revEr, erTaps;
        float revWet = 0.8f;
        int preLen = 1;
        Biquad hp, lp, hp2, lp2, eqMid, eqHi;
        OnePole fbDampL, fbDampR;
        std::array<double, 4> lfo {};
        std::array<PitchVoice, 2> voices;
        float fbL = 0, fbR = 0;
        ufx::adaa::Shaper<ufx::adaa::Tanh> flangeSatA, flangeSatB, pitchSat;
    public:
        // the vintage A/D's clip at full scale, alias-suppressed (the processor runs its input through this)
        ufx::adaa::Shaper<ufx::adaa::HardClip> adcClip;
    private:

        TriggerEnv gate, rgGate;
        double level = 0, holdLeft = 0, compGain = 1, compHold = 0, panPos = 0;
        int pending = -1;
        bool pendingTrigger = false, midiTrigger = false;
        int lastNote = -1, notesHeld = 0;

        std::vector<float> freezeBuf;
        FreezeState fz = FreezeState::idle;
        int fzRec = 0, fzDelay = 0, fzEnd = 0, fzLen = 0;
        double fzPos = 0, fzRate = 1;
        bool freezeAbove = false;
        std::atomic<int> freezeCmd { 0 };

        double vibCount = 0, vibDepth = 0;
        bool vibActive = false, vibAbove = false;
    };
}
