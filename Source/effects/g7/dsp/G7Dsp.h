#pragma once

// TheG7: a circuit model of a vintage 7-band guitar graphic EQ (bands 100 Hz .. 6.4 kHz plus Level, 10 kB slide pots).
// JUCE-free so it can be tested on its own.
//
// The circuit, in four op-amp stages (values from the schematic; Vref is treated as ground):
//   1. Input buffer with treble pre-emphasis: 10k + 47n into a non-inverting stage (470k bias), gain 1 + 4.7k / (470 + 15n),
//      i.e. up to +20.8 dB above about 2 kHz. Lifting the treble before the EQ and cutting it again afterwards keeps hiss down,
//      and is also why this layout breaks up early on bright, boosted settings.
//   2. Level: 10k in, 10k feedback, the Level slider between the two op-amp inputs with 2.2k + 10u from its wiper (+/-15 dB).
//   3. The seven bands: 3.3k in, 3.3k feedback, each slider between the two op-amp inputs. From each wiper, a series capacitor and
//      a gyrator (a simulated inductor: C from the node to a follower's input, a large R to ground, 330R from the node to the
//      follower's output) make a series resonant circuit. The 6.4k slider has a plain 47n + 820R instead, which gives a broad,
//      shelf-like top band. Sliders in the boost half connect the tuned circuit to the feedback side, in the cut half to the input.
//   4. Output: 1u coupling, the matching treble de-emphasis (4.7k series, 15n + 470R to ground), 47n into an emitter follower
//      (modelled as a buffer), 1k + 1u to the output with 100k load.
//
// Each stage is solved as a linear circuit (modified nodal analysis, trapezoidal capacitors). When a slider moves, the stage's
// matrices are rebuilt (sliders are smoothed and rebuilt every short block). Between stages the op-amp outputs clip softly at the
// limits of a 9 V supply; those soft clips are alias-suppressed with second-order ADAA (Adaa.h), so no oversampling is
// needed. At the host rate the trapezoidal rule would pull the upper bands down in frequency (6.4k would land near 6k at
// 48 kHz), so each band's capacitors are pre-warped to that band's centre: scaled by (pi f / fs) / tan (pi f / fs), which
// puts every centre exactly where the hardware has it at any sample rate.
#include <array>
#include <initializer_list>
#include <cmath>
#include <complex>
#include <vector>
#include <algorithm>
#include "Adaa.h"

namespace g7
{
    constexpr int kNumBands = 7;
    constexpr int kNumSliders = 8;                    // seven bands, then Level
    constexpr double kPot = 10000.0;                  // 10 kB (linear) slide pots
    constexpr const char* kBandNames[kNumBands] = { "100", "200", "400", "800", "1.6k", "3.2k", "6.4k" };

    // series capacitor, gyrator capacitor, gyrator resistor to ground, gyrator series resistor
    struct BandParts { double cSeries, cGyr, rBig, rSmall; };
    constexpr BandParts kBands[6] = {
        { 1.5e-6,  0.056e-6,  100e3, 330.0 },         // 100 Hz
        { 0.68e-6, 0.033e-6,   82e3, 330.0 },         // 200 Hz
        { 0.33e-6, 0.015e-6,  100e3, 330.0 },         // 400 Hz
        { 0.15e-6, 0.0082e-6, 100e3, 330.0 },         // 800 Hz
        { 0.10e-6, 0.0039e-6,  82e3, 330.0 },         // 1.6 kHz
        { 0.039e-6, 0.0022e-6, 82e3, 330.0 },         // 3.2 kHz
    };
    constexpr double kTopC = 0.047e-6, kTopR = 820.0; // 6.4 kHz branch
    constexpr double kBandHz[kNumBands] = { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6400.0 };   // pre-warp points
    constexpr double kEmphasisHz = 2050.0;            // the pre-/de-emphasis turnover (4.7k + 470R with 15n)
    constexpr double kBandRin = 3300.0, kBandRf = 3300.0;
    constexpr double kLevelRin = 10000.0, kLevelRf = 10000.0, kLevelR = 2200.0, kLevelC = 10e-6;

    // slider marking (-15 .. +15, as printed on the panel) to wiper position (0 = full cut, 1 = full boost)
    inline double positionFromMark (double mark) { return std::clamp (0.5 + mark / 30.0, 0.0, 1.0); }

    //==============================================================================
    // A small linear circuit: resistors, capacitors (trapezoidal companion models), ideal op-amps, one input voltage source and
    // one output node. The matrices are shared by both channels; each channel keeps its own capacitor state.
    class Circuit
    {
    public:
        int node()                                    { return ++numNodes; }      // 0 is ground
        int resistor (int a, int b, double r)         { res.push_back ({ a, b, r }); return (int) res.size() - 1; }
        // warpHz: the frequency this capacitor's part of the circuit should be exact at (0 = no pre-warping)
        void capacitor (int a, int b, double c, double warpHz = 0.0) { caps.push_back ({ a, b, c, 0.0, warpHz }); }
        void opamp (int plus, int minus, int out)     { amps.push_back ({ plus, minus, out }); }
        void setInput (int n)                         { inNode = n; }
        void setOutput (int n)                        { outNode = n; }
        void setResistance (int index, double r)      { res[(size_t) index].r = std::max (r, 1.0e-3); }
        int numCaps() const                           { return (int) caps.size(); }

        // call once the parts are in place (allocates)
        void prepare (double sampleRate)
        {
            fs = sampleRate;
            size = numNodes + (int) amps.size() + 1;
            A.assign ((size_t) (size * size), 0.0);
            piv.assign ((size_t) size, 0);
            rhs.assign ((size_t) size, 0.0);
            const int nz = numCaps() + 1;
            M.assign ((size_t) (nz * nz), 0.0);
            for (auto& c : caps)
            {
                const double w = c.warpHz > 0.0 ? 3.141592653589793 * std::min (c.warpHz, 0.4 * fs) / fs : 0.0;
                c.g = 2.0 * c.c * fs * (w > 0.0 ? w / std::tan (w) : 1.0);
            }
            update();
        }

        // rebuilds the matrices after setResistance (no allocation)
        void update()
        {
            std::fill (A.begin(), A.end(), 0.0);
            auto at = [this] (int r, int c) -> double& { return A[(size_t) (r * size + c)]; };
            auto stampG = [&] (int a, int b, double g)
            {
                if (a > 0) at (a - 1, a - 1) += g;
                if (b > 0) at (b - 1, b - 1) += g;
                if (a > 0 && b > 0) { at (a - 1, b - 1) -= g; at (b - 1, a - 1) -= g; }
            };
            for (auto& r : res)  stampG (r.a, r.b, 1.0 / r.r);
            for (auto& c : caps) stampG (c.a, c.b, c.g);
            for (size_t k = 0; k < amps.size(); ++k)
            {
                const int col = numNodes + (int) k;
                at (amps[k].out - 1, col) -= 1.0;                         // the op-amp supplies whatever current its output needs
                if (amps[k].plus > 0)  at (col, amps[k].plus - 1)  += 1.0; // and holds its inputs at the same voltage
                if (amps[k].minus > 0) at (col, amps[k].minus - 1) -= 1.0;
            }
            const int src = size - 1;
            at (inNode - 1, src) -= 1.0;
            at (src, inNode - 1) = 1.0;

            factorise();

            // response of every capacitor voltage and of the output to each capacitor's history and to the input
            const int nc = numCaps(), nz = nc + 1;
            for (int j = 0; j < nz; ++j)
            {
                std::fill (rhs.begin(), rhs.end(), 0.0);
                if (j < nc)
                {
                    if (caps[(size_t) j].a > 0) rhs[(size_t) caps[(size_t) j].a - 1] += 1.0;
                    if (caps[(size_t) j].b > 0) rhs[(size_t) caps[(size_t) j].b - 1] -= 1.0;
                }
                else rhs[(size_t) src] = 1.0;
                solve();
                auto v = [this] (int n) { return n > 0 ? rhs[(size_t) n - 1] : 0.0; };
                for (int k = 0; k < nc; ++k) M[(size_t) (k * nz + j)] = v (caps[(size_t) k].a) - v (caps[(size_t) k].b);
                M[(size_t) (nc * nz + j)] = v (outNode);
            }
        }

        // one channel's capacitor state
        struct State
        {
            std::vector<double> h, z;
            void prepare (const Circuit& c) { h.assign ((size_t) c.numCaps(), 0.0); z.assign ((size_t) c.numCaps() + 1, 0.0); }
            void reset() { std::fill (h.begin(), h.end(), 0.0); }
        };

        double process (State& s, double u) const
        {
            const int nc = numCaps(), nz = nc + 1;
            for (int k = 0; k < nc; ++k) s.z[(size_t) k] = s.h[(size_t) k];
            s.z[(size_t) nc] = u;
            for (int k = 0; k < nc; ++k)
            {
                const double* row = &M[(size_t) (k * nz)];
                double v = 0.0;
                for (int j = 0; j < nz; ++j) v += row[j] * s.z[(size_t) j];
                s.h[(size_t) k] = 2.0 * caps[(size_t) k].g * v - s.h[(size_t) k];      // trapezoidal history update
            }
            const double* row = &M[(size_t) (nc * nz)];
            double y = 0.0;
            for (int j = 0; j < nz; ++j) y += row[j] * s.z[(size_t) j];
            return y;
        }

    private:
        struct Res { int a, b; double r; };
        struct Cap { int a, b; double c, g, warpHz; };
        struct Amp { int plus, minus, out; };

        void factorise()           // LU with partial pivoting, in place
        {
            for (int k = 0; k < size; ++k)
            {
                int p = k;
                double best = std::abs (A[(size_t) (k * size + k)]);
                for (int r = k + 1; r < size; ++r)
                {
                    const double v = std::abs (A[(size_t) (r * size + k)]);
                    if (v > best) { best = v; p = r; }
                }
                piv[(size_t) k] = p;
                if (p != k)
                    for (int c = 0; c < size; ++c) std::swap (A[(size_t) (k * size + c)], A[(size_t) (p * size + c)]);
                const double d = A[(size_t) (k * size + k)];
                if (d == 0.0) continue;
                for (int r = k + 1; r < size; ++r)
                {
                    double& f = A[(size_t) (r * size + k)];
                    f /= d;
                    if (f != 0.0)
                        for (int c = k + 1; c < size; ++c) A[(size_t) (r * size + c)] -= f * A[(size_t) (k * size + c)];
                }
            }
        }

        void solve()
        {
            // the factorisation swapped whole rows, so apply every swap first, then substitute forwards
            for (int k = 0; k < size; ++k) std::swap (rhs[(size_t) k], rhs[(size_t) piv[(size_t) k]]);
            for (int k = 0; k < size; ++k)
                for (int r = k + 1; r < size; ++r) rhs[(size_t) r] -= A[(size_t) (r * size + k)] * rhs[(size_t) k];
            for (int k = size - 1; k >= 0; --k)
            {
                double v = rhs[(size_t) k];
                for (int c = k + 1; c < size; ++c) v -= A[(size_t) (k * size + c)] * rhs[(size_t) c];
                const double d = A[(size_t) (k * size + k)];
                rhs[(size_t) k] = d != 0.0 ? v / d : 0.0;
            }
        }

        std::vector<Res> res;
        std::vector<Cap> caps;
        std::vector<Amp> amps;
        int numNodes = 0, inNode = 0, outNode = 0, size = 0;
        double fs = 48000.0;
        std::vector<double> A, rhs, M;
        std::vector<int> piv;
    };

    //==============================================================================
    // Op-amp output limit for a 9 V pedal biased at 4.5 V: clean up to about 3 V, then a smooth knee to about 3.6 V.
    inline double rail (double x)
    {
        constexpr double limit = 3.6, knee = 0.82;
        const double a = std::abs (x) / limit;
        if (a <= knee) return x;
        const double y = knee + (1.0 - knee) * std::tanh ((a - knee) / (1.0 - knee));
        return std::copysign (y * limit, x);
    }

    // 0 dBFS in the host is taken as 1 V peak at the pedal's input (a hot guitar signal).
    constexpr double kVoltsPerUnit = 1.0;

    class Eq
    {
    public:
        Eq() { build(); }

        void prepare (double sampleRate)
        {
            input.prepare (sampleRate); level.prepare (sampleRate); bands.prepare (sampleRate); output.prepare (sampleRate);
            for (auto& ch : state)
            {
                ch.in.prepare (input); ch.lv.prepare (level); ch.bd.prepare (bands); ch.out.prepare (output);
            }
            applyPositions();
        }

        void reset() { for (auto& ch : state) { ch.in.reset(); ch.lv.reset(); ch.bd.reset(); ch.out.reset(); for (auto& r : ch.rail) r.reset(); } }

        // positions 0 (full cut) .. 1 (full boost): seven bands, then Level. Rebuilds the matrices (message or audio thread).
        void setPositions (const std::array<double, kNumSliders>& p)
        {
            if (p == pos) return;
            const bool levelMoved = p[kNumSliders - 1] != pos[kNumSliders - 1];
            const bool bandsMoved = ! std::equal (p.begin(), p.begin() + kNumBands, pos.begin());
            pos = p;
            applyPositions (levelMoved, bandsMoved);
        }

        // how hard the op-amps are being driven: the highest level reached before the rails, as a fraction of the clip point
        // (above about 0.82 the sound starts to break up). The caller reads and resets it.
        double drive = 0.0;

        double processSample (int channel, double x)
        {
            auto& ch = state[(size_t) std::clamp (channel, 0, 1)];
            // each op-amp output clips at the rails (rail (v)), alias-suppressed with ADAA
            auto stage = [this] (double v, ufx::adaa::Shaper<ufx::adaa::KneeLimit>& r) { drive = std::max (drive, std::abs (v) / 3.6); return r.process (v); };
            double v = stage (input.process (ch.in, x * kVoltsPerUnit), ch.rail[0]);
            v = stage (level.process (ch.lv, v), ch.rail[1]);
            v = stage (bands.process (ch.bd, v), ch.rail[2]);
            return output.process (ch.out, v) / kVoltsPerUnit;
        }

    private:
        void build()
        {
            {   // 1. input coupling and pre-emphasis
                auto& c = input;
                const int in = c.node(), a = c.node(), p = c.node(), m = c.node(), o = c.node(), e = c.node();
                c.setInput (in); c.setOutput (o);
                c.resistor (in, a, 10e3);   c.capacitor (a, p, 0.047e-6); c.resistor (p, 0, 470e3);
                c.opamp (p, m, o);          c.resistor (o, m, 4.7e3);
                c.resistor (m, e, 470.0);   c.capacitor (e, 0, 0.015e-6, kEmphasisHz);
            }
            {   // 2. Level
                auto& c = level;
                const int in = c.node(), p = c.node(), n = c.node(), o = c.node(), w = c.node(), k = c.node();
                c.setInput (in); c.setOutput (o);
                c.resistor (in, p, kLevelRin); c.opamp (p, n, o); c.resistor (o, n, kLevelRf);
                potA[kNumSliders - 1] = c.resistor (p, w, kPot * 0.5);
                potB[kNumSliders - 1] = c.resistor (w, n, kPot * 0.5);
                c.resistor (w, k, kLevelR); c.capacitor (k, 0, kLevelC);
            }
            {   // 3. the seven bands
                auto& c = bands;
                const int in = c.node(), p = c.node(), n = c.node(), o = c.node();
                c.setInput (in); c.setOutput (o);
                c.resistor (in, p, kBandRin); c.opamp (p, n, o); c.resistor (o, n, kBandRf);
                for (int b = 0; b < kNumBands; ++b)
                {
                    const int w = c.node();
                    potA[b] = c.resistor (p, w, kPot * 0.5);
                    potB[b] = c.resistor (w, n, kPot * 0.5);
                    if (b < 6)
                    {
                        const auto& part = kBands[b];
                        const int x = c.node(), y = c.node(), f = c.node();
                        c.capacitor (w, x, part.cSeries, kBandHz[b]);
                        c.capacitor (x, y, part.cGyr, kBandHz[b]);
                        c.resistor (y, 0, part.rBig);
                        c.opamp (y, f, f);                                   // gyrator follower
                        c.resistor (x, f, part.rSmall);
                    }
                    else
                    {
                        const int z = c.node();
                        c.capacitor (w, z, kTopC, kBandHz[6]);
                        c.resistor (z, 0, kTopR);
                    }
                }
            }
            {   // 4. output: coupling, de-emphasis, emitter follower, output network
                auto& c = output;
                const int in = c.node(), a = c.node(), d = c.node(), m = c.node(), b = c.node(), e = c.node(), q = c.node(), o = c.node();
                c.setInput (in); c.setOutput (o);
                c.capacitor (in, a, 1e-6);   c.resistor (a, 0, 500e3);       // R32 || R43 to the bias
                c.resistor (a, d, 4.7e3);    c.capacitor (d, m, 0.015e-6, kEmphasisHz); c.resistor (m, 0, 470.0);
                c.capacitor (d, b, 0.047e-6); c.resistor (b, 0, 1e6);
                c.opamp (b, e, e);                                           // emitter follower
                c.resistor (e, q, 1e3);      c.capacitor (q, o, 1e-6);      c.resistor (o, 0, 100e3);
            }
        }

        void applyPositions (bool levelMoved = true, bool bandsMoved = true)
        {
            for (int s = 0; s < kNumSliders; ++s)
            {
                const double x = std::clamp (pos[(size_t) s], 0.0, 1.0);
                auto& c = s == kNumSliders - 1 ? level : bands;
                c.setResistance (potA[s], x * kPot);                         // input side .. wiper: long when boosting
                c.setResistance (potB[s], (1.0 - x) * kPot);                 // wiper .. feedback side
            }
            if (levelMoved) level.update();
            if (bandsMoved) bands.update();
        }

        Circuit input, level, bands, output;
        struct Channel
        {
            Circuit::State in, lv, bd, out;
            ufx::adaa::Shaper<ufx::adaa::KneeLimit> rail[3] { { { 3.6, 0.82 } }, { { 3.6, 0.82 } }, { { 3.6, 0.82 } } };
        };
        std::array<Channel, 2> state;
        std::array<int, kNumSliders> potA {}, potB {};
        std::array<double, kNumSliders> pos { 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5 };
    };

    //==============================================================================
    // The EQ curve for the editor (and the tests): Level stage times band stage, worked out directly from the same parts.
    // The pre- and de-emphasis cancel exactly and the coupling capacitors only act below 10 Hz, so they are left out.
    inline double responseDb (const std::array<double, kNumSliders>& p, double hz)
    {
        using cd = std::complex<double>;
        const cd s (0.0, 2.0 * 3.141592653589793 * hz);
        auto stage = [] (double rin, double rf, std::initializer_list<std::pair<double, cd>> branches)
        {
            cd yp = 0.0, yn = 0.0;
            for (auto& [x, z] : branches)
            {
                const double a = std::max (x * kPot, 1e-3), b = std::max ((1.0 - x) * kPot, 1e-3);
                const cd yz = 1.0 / z, d = 1.0 / a + 1.0 / b + yz;
                yp += (1.0 / a) * yz / d;
                yn += (1.0 / b) * yz / d;
            }
            return (1.0 + rf * yn) / (1.0 + rin * yp);
        };
        auto gyr = [&] (const BandParts& b) { return 1.0 / (s * b.cSeries) + b.rSmall * (1.0 + s * b.cGyr * b.rBig) / (1.0 + s * b.cGyr * b.rSmall); };

        const cd lv = stage (kLevelRin, kLevelRf, { { p[7], kLevelR + 1.0 / (s * kLevelC) } });
        const cd bd = stage (kBandRin, kBandRf, {
            { p[0], gyr (kBands[0]) }, { p[1], gyr (kBands[1]) }, { p[2], gyr (kBands[2]) },
            { p[3], gyr (kBands[3]) }, { p[4], gyr (kBands[4]) }, { p[5], gyr (kBands[5]) },
            { p[6], kTopR + 1.0 / (s * kTopC) } });
        return 20.0 * std::log10 (std::max (1e-9, std::abs (lv * bd)));
    }
}
