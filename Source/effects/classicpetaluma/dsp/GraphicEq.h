#pragma once
// The equalizer both amps carry: a transistor amplifier with a row of coils and capacitors between its two inputs. JUCE-free.
// Each band is a resistor, a coil and a capacitor in series, hanging from a tap between the two inputs. Nearer the plus input it
// takes its notes away from the signal; nearer the minus input it takes them away from the feedback, so they come out louder.
#include "AmpCore.h"

namespace petaluma
{
struct Band { double ohms, henries, farads, plus, minus; };        // plus and minus: the resistance from the tap to each input
class GraphicEq
{
public:
    void set (const Band* bands, int howMany, double toGround, double dt)
    {
        count = howMany; shared = toGround; sumG = 0.0;
        for (int k = 0; k < count; ++k)
        {
            auto& b = at[(size_t) k]; const auto& q = bands[k]; const double all = q.plus + q.minus; b.fromPlus = q.minus / all; b.fromMinus = q.plus / all;
            b.zl = 2.0 * q.henries / dt; b.zc = 0.5 * dt / q.farads; b.g = 1.0 / (q.plus * q.minus / all + q.ohms + b.zl + b.zc); sumG += b.g;
        }
    }
    void reset() { for (auto& b : at) b.i = b.vl = b.vc = 0.0; }
    double run (double x)
    {
        double sumGH = 0.0; std::array<double, 5> h {}; for (int k = 0; k < count; ++k) { const auto& b = at[(size_t) k]; h[(size_t) k] = b.zl * b.i + b.vl - b.vc - b.zc * b.i; sumGH += b.g * h[(size_t) k]; }
        const double den = 1.0 + shared * sumG, a = sumG / den, c = sumGH / den; double s1 = 0.0, s0 = 0.0;
        for (int k = 0; k < count; ++k) { const auto& b = at[(size_t) k]; s1 += b.fromPlus * b.g * (1.0 - shared * a); s0 += b.fromPlus * b.g * (h[(size_t) k] - shared * c); }
        const double v = (x - arm * s0) / (1.0 + arm * s1), foot = shared * (a * v + c); double back = 0.0;
        for (int k = 0; k < count; ++k)
        {
            auto& b = at[(size_t) k]; const double i = b.g * (v - foot + h[(size_t) k]), was = b.i;
            b.vl = b.zl * (i - was) - b.vl; b.vc += b.zc * (i + was); b.i = i; back += b.fromMinus * i;
        }
        return v + arm * back;
    }
private:
    static constexpr double arm = 3300.0;
    struct Part { double fromPlus = 0, fromMinus = 0, zl = 0, zc = 0, g = 0, i = 0, vl = 0, vc = 0; };
    std::array<Part, 5> at {}; int count = 0; double shared = 0, sumG = 0;
};
}
