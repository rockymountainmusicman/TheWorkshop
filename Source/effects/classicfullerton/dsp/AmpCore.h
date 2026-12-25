#pragma once
// AmpCore: the parts every Umberfield amp preamp is made of. JUCE-free.
//   Net       a network of resistors and capacitors, solved from the schematic (nodal analysis, trapezoidal rule)
//   Device    a triode (Koren's equation) or a JFET (the "Fetzer Valve")
//   Stage     a tube with its cathode resistor and capacitor, solved together with the network on its plate
//   Follower  a stage wired straight into a cathode follower
//   Half      halfband filters for running all of it at a higher rate
#include <algorithm>
#include <array>
#include <cmath>

namespace classicfullertonamp
{
constexpr double pi = 3.14159265358979323846;
inline double audioTaper (double x) { return (std::pow (81.0, std::clamp (x, 0.0, 1.0)) - 1.0) / 80.0; }
inline double softplus (double x) { return x > 30.0 ? x : x < -30.0 ? 0.0 : std::log1p (std::exp (x)); }
// softplus and its slope from a table (cubic between points, right to about 1e-8): the tubes ask for it millions of times a second
struct SoftTable
{
    struct Point { double v, d; }; std::array<Point, 961> at;
    SoftTable() { for (size_t i = 0; i < at.size(); ++i) { const double x = (double) i / 16.0 - 30.0; at[i] = { std::log1p (std::exp (x)), 1.0 / (1.0 + std::exp (-x)) / 16.0 }; } }
    void get (double x, double& value, double& slope) const                 // for -30 < x < 30
    {
        const double q = (x + 30.0) * 16.0; const int i = std::min ((int) q, 959); const double t = q - i; const auto& a = at[(size_t) i]; const auto& b = at[(size_t) i + 1];
        const double c = 3.0 * (b.v - a.v) - 2.0 * a.d - b.d, e = 2.0 * (a.v - b.v) + a.d + b.d;
        value = a.v + t * (a.d + t * (c + t * e)); slope = 16.0 * (a.d + t * (2.0 * c + 3.0 * t * e));
    }
};
inline const SoftTable softTable;
inline double sigmoid (double x) { return x > 30.0 ? 1.0 : x < -30.0 ? 0.0 : 1.0 / (1.0 + std::exp (-x)); }

//==============================================================================
// Node 0 is ground. "drive" is where a tube's plate (or cathode) puts its current, "out" is where the next grid listens.
// "tap" can listen and take current too, for two tubes that meet at a third one's grid; "tapB" and "tapC" only listen.
class Net
{
public:
    static constexpr int MaxNodes = 14, MaxCaps = 9, Ports = 5;

    void clear() { n = 1; caps = 0; for (auto& r : g) r.fill (0.0); feed.fill (0.0); drive = out = tap = tapB = tapC = 1; }
    int node() { return n++; }
    void R (int a, int b, double ohms) { stamp (g, a, b, 1.0 / std::max (ohms, 1.0)); }
    void C (int a, int b, double farads) { ca[(size_t) caps] = a; cb[(size_t) caps] = b; cf[(size_t) caps++] = farads; }
    void pot (int top, int wiper, int bottom, double ohms, double pos) { R (top, wiper, ohms * (1.0 - pos) + 20.0); R (wiper, bottom, ohms * pos + 20.0); }
    void supply (int a, double volts, double ohms) { R (a, 0, ohms); feed[(size_t) a] += volts / ohms; }   // a plate resistor up to B+

    // Work out the matrix for this step length. dt = 0 gives the idle (DC) solution, with every capacitor open.
    void solve (double dt)
    {
        Mat m = g; dc = dt <= 0.0;
        for (int k = 0; k < caps; ++k) { const double was = gc[(size_t) k]; gc[(size_t) k] = dc ? 1.0e-13 : 2.0 * cf[(size_t) k] / dt; if (! dc && was > 0.0) hist[(size_t) k] *= gc[(size_t) k] / was; stamp (m, ca[(size_t) k], cb[(size_t) k], gc[(size_t) k]); }
        for (int i = 1; i < n; ++i) m[(size_t) i][(size_t) i] += 1.0e-13;
        Mat inv {}; invert (m, inv);
        auto z = [&inv] (int a, int b) { return a == 0 || b == 0 ? 0.0 : inv[(size_t) a][(size_t) b]; };
        const int ports[Ports] = { drive, out, tap, tapB, tapC };
        for (int p = 0; p < Ports; ++p)
        {
            for (int k = 0; k < caps; ++k) portCap[(size_t) p][(size_t) k] = z (ports[p], ca[(size_t) k]) - z (ports[p], cb[(size_t) k]);
            portDc[(size_t) p] = 0.0; for (int j = 1; j < n; ++j) portDc[(size_t) p] += z (ports[p], j) * feed[(size_t) j];
            for (int q = 0; q < 3; ++q) portZ[(size_t) p][(size_t) q] = z (ports[p], ports[q]);
        }
        for (int c = 0; c < caps; ++c)
        {
            const int a = ca[(size_t) c], b = cb[(size_t) c];
            for (int k = 0; k < caps; ++k) capCap[(size_t) c][(size_t) k] = z (a, ca[(size_t) k]) - z (a, cb[(size_t) k]) - z (b, ca[(size_t) k]) + z (b, cb[(size_t) k]);
            capDc[(size_t) c] = 0.0; for (int j = 1; j < n; ++j) capDc[(size_t) c] += (z (a, j) - z (b, j)) * feed[(size_t) j];
            for (int q = 0; q < 3; ++q) capZ[(size_t) c][(size_t) q] = z (a, ports[q]) - z (b, ports[q]);
        }
    }

    // One sample: listen() finds what the ports would do with no current pushed in, finish() takes the real currents and moves on.
    void listen() { for (int p = 0; p < Ports; ++p) { double v = portDc[(size_t) p]; for (int k = 0; k < caps; ++k) v += portCap[(size_t) p][(size_t) k] * hist[(size_t) k]; open[(size_t) p] = v; } }
    double openDrive (double iOut = 0.0, double iTap = 0.0) const { return open[0] + portZ[0][1] * iOut + portZ[0][2] * iTap; }
    double openOut (double iDrive, double iOut = 0.0, double iTap = 0.0) const { return open[1] + portZ[1][0] * iDrive + portZ[1][1] * iOut + portZ[1][2] * iTap; }
    double driveOhms() const { return portZ[0][0]; }
    double outOhms() const { return portZ[1][1]; }
    double tapOhms() const { return portZ[2][2]; }
    double tapVolts (double iDrive, double iOut) const { return open[2] + portZ[2][0] * iDrive + portZ[2][1] * iOut; }
    double tapBVolts (double iDrive, double iOut) const { return open[3] + portZ[3][0] * iDrive + portZ[3][1] * iOut; }
    double betweenOhms() const { return portZ[0][1]; }
    void finish (double iDrive, double iOut, double iTap = 0.0)          // currents INTO the nodes
    {
        std::array<double, MaxCaps> v;
        for (int c = 0; c < caps; ++c)
        {
            double x = capDc[(size_t) c] + capZ[(size_t) c][0] * iDrive + capZ[(size_t) c][1] * iOut + capZ[(size_t) c][2] * iTap;
            for (int k = 0; k < caps; ++k) x += capCap[(size_t) c][(size_t) k] * hist[(size_t) k];
            v[(size_t) c] = x;
        }
        for (int c = 0; c < caps; ++c) if (dc) idle[(size_t) c] = v[(size_t) c]; else hist[(size_t) c] = 2.0 * gc[(size_t) c] * v[(size_t) c] - hist[(size_t) c];
    }
    void startSettling() { hist.fill (0.0); }
    void startRunning() { for (int c = 0; c < caps; ++c) hist[(size_t) c] = gc[(size_t) c] * idle[(size_t) c]; }   // call after solve (dt)

    int drive = 1, out = 1, tap = 1, tapB = 1, tapC = 1;
    double port (int p) const { return open[(size_t) p]; }                          // what a port would do alone, and how current at another moves it
    double ohms (int p, int from) const { return portZ[(size_t) p][(size_t) from]; }

private:
    using Mat = std::array<std::array<double, MaxNodes>, MaxNodes>;
    static void stamp (Mat& m, int a, int b, double y)
    {
        if (a) m[(size_t) a][(size_t) a] += y;
        if (b) m[(size_t) b][(size_t) b] += y;
        if (a && b) { m[(size_t) a][(size_t) b] -= y; m[(size_t) b][(size_t) a] -= y; }
    }
    void invert (Mat& m, Mat& inv) const                    // Gauss-Jordan; a passive network is always well behaved on the diagonal
    {
        for (int i = 1; i < n; ++i) inv[(size_t) i][(size_t) i] = 1.0;
        for (int i = 1; i < n; ++i)
        {
            const double d = 1.0 / m[(size_t) i][(size_t) i];
            for (int j = 1; j < n; ++j) { m[(size_t) i][(size_t) j] *= d; inv[(size_t) i][(size_t) j] *= d; }
            for (int r = 1; r < n; ++r) if (r != i) { const double f = m[(size_t) r][(size_t) i]; if (std::abs (f) > 0.0) for (int j = 1; j < n; ++j) { m[(size_t) r][(size_t) j] -= f * m[(size_t) i][(size_t) j]; inv[(size_t) r][(size_t) j] -= f * inv[(size_t) i][(size_t) j]; } }
        }
    }

    int n = 1, caps = 0; bool dc = false;
    Mat g {}; std::array<double, MaxNodes> feed {};
    std::array<int, MaxCaps> ca {}, cb {};
    std::array<double, MaxCaps> cf {}, gc {}, hist {}, idle {}, capDc {};
    std::array<std::array<double, MaxCaps>, MaxCaps> capCap {};
    std::array<std::array<double, 3>, MaxCaps> capZ {};
    std::array<std::array<double, MaxCaps>, Ports> portCap {};
    std::array<std::array<double, 3>, Ports> portZ {};
    std::array<double, Ports> portDc {}, open {};
};

//==============================================================================
struct Flow { double i, dp, dg; };                          // current, and its slope with plate and with grid voltage

struct Device
{
    bool jfet = false, pentode = false;
    double mu = 100.0, kg = 657.962, kp = 679.774, kvb = 25690.8;       // Koren's triode, exponent 1.5
    double vp = 0.75, idss = 0.35e-3;                                    // JFET: pinch-off volts and full current
    double screen = 0.0, kg2 = 1219.15;                                  // pentode: volts on the second grid, and how much current it takes
    double miller = 1.7e-12, stray = 1.6e-12 + 6.0e-12;                  // grid to plate, and grid to everything else

    Flow plate (double vpk, double vgk) const
    {
        if (vpk <= 0.0) return { 0.0, 1.0e-9, 0.0 };
        if (jfet)
        {
            const double u = vgk + vp, k = idss / (vp * vp);
            if (u <= 0.0) return { 0.0, 1.0e-9, 0.0 };
            if (vpk >= u) return { k * u * u, 1.0e-9, 2.0 * k * u };
            return { k * (2.0 * u - vpk) * vpk, 2.0 * k * (u - vpk) + 1.0e-9, 2.0 * k * vpk };
        }
        if (pentode)
        {
            const double v2 = std::max (screen, 1.0), a = kp * (1.0 / mu + vgk / v2); double sp, sg; if (a > 30.0) { sp = a; sg = 1.0; } else if (a < -30.0) return { 0.0, 1.0e-9, 0.0 }; else softTable.get (a, sp, sg);
            const double E = v2 / kp * sp, q = std::sqrt (E) / kg, t = std::atan (vpk / 30.0); return { E * q * t, E * q * 30.0 / (900.0 + vpk * vpk) + 1.0e-9, 1.5 * q * sg * t };
        }
        const double r2 = 1.0 / (kvb + vpk * vpk), r = std::sqrt (r2), a = kp * (1.0 / mu + vgk * r);
        double sp, sg; if (a > 30.0) { sp = a; sg = 1.0; } else if (a < -30.0) return { 0.0, 1.0e-9, 0.0 }; else softTable.get (a, sp, sg);
        const double E = vpk / kp * sp, q = std::sqrt (E) / kg;
        return { E * q, 1.5 * q * std::max (0.0, sp / kp - sg * vgk * vpk * vpk * r * r2) + 1.0e-9, 1.5 * q * vpk * sg * r };
    }
    double screenCurrent (double vgk) const { const double u = std::max (0.0, screen / mu + vgk); return u * std::sqrt (u) / kg2; }
    // current into the grid once it goes positive (triode: Dempwolf and Zoelzer's measured 12AX7), or through the JFET's gate junction
    Flow grid (double vgk) const
    {
        if (jfet) { const double c = 22.0, G = 1.0 / 150.0, x = c * (vgk - 0.55); return { G * softplus (x) / c, 0.0, G * sigmoid (x) }; }
        constexpr double c = 9.901, G = 6.177e-4, xi = 1.314; const double x = c * vgk; if (x < -30.0) return { 0.0, 0.0, 0.0 };
        const double s = std::max (softplus (x) / c, 1.0e-15), p = std::pow (s, xi - 1.0); return { G * s * p, 0.0, G * xi * p * sigmoid (x) };
    }
};
inline Device tube12AX7() { return {}; }
inline Device tube12AY7() { Device d; d.mu = 44.0; d.kg = 950.56; d.kp = 190.465; d.kvb = 300.0; d.miller = 1.3e-12; d.stray = 1.3e-12 + 6.0e-12; return d; }
inline Device triode (double mu, double kg, double kp, double kvb, double miller, double stray) { Device d; d.mu = mu; d.kg = kg; d.kp = kp; d.kvb = kvb; d.miller = miller; d.stray = stray + 6.0e-12; return d; }
inline Device tube6SL7() { return triode (70.0, 1026.61, 245.193, 300.0, 2.8e-12, 3.0e-12); }
inline Device tube6SC7() { return triode (70.0, 1297.76, 227.513, 300.0, 2.0e-12, 2.0e-12); }          // these two fitted to the data sheets' figures; capacitances are typical ones
inline Device tube6N7() { return triode (35.0, 1304.76, 181.599, 300.0, 3.0e-12, 3.0e-12); }
inline Device tube6CG7() { return triode (20.0, 1134.77, 127.155, 300.0, 4.0e-12, 2.3e-12); }
inline Device tube12AU7() { return triode (17.0, 1573.62, 92.0856, 300.0, 1.5e-12, 1.6e-12); }
inline Device tube6SN7() { return triode (20.0, 1134.77, 127.155, 300.0, 3.8e-12, 2.8e-12); }
inline Device tube7199T() { return triode (17.0, 1240.87, 65.1006, 300.0, 2.0e-12, 2.3e-12); }
inline Device tube7199P() { Device d = triode (35.8841, 492.483, 208.631, 30.0, 0.06e-12, 5.0e-12); d.pentode = true; d.kg2 = 1219.15; return d; }
inline Device fetzerJ201() { Device d; d.jfet = true; d.miller = 1.3e-12; d.stray = 10.0e-12; return d; }
// the Fetzer Valve's two rules: source and drain resistor from the JFET's own pinch-off and current
inline double fetzerSource (const Device& d) { return 0.83 * d.vp / d.idss; }
inline double fetzerDrain (const Device& d, double supply) { return 0.9 * (supply - 2.0 * d.vp) / d.idss; }

// what a grid really gets from its source once it starts drawing current
inline double gridVolts (const Device& d, double open, double ohms, double cathode, double& current)
{
    current = 0.0; if (open - cathode < -0.7) return open;
    double v = std::min (open, cathode + (d.jfet ? 0.6 : 0.3));
    for (int i = 0; i < 12; ++i)
    {
        const auto f = d.grid (v - cathode); const double e = v + ohms * f.i - open, step = e / (1.0 + ohms * f.dg);
        v -= std::clamp (step, -2.0, 2.0); if (std::abs (step) < 1.0e-6) break;
    }
    current = (open - v) / ohms; return v;
}

//==============================================================================
class Cathode                                               // the resistor under a tube, and the capacitor across it (with a resistor in series with that, if there is one)
{
public:
    void set (double r, double c, double inSeries = 0.0) { ohms = r; farads = c; series = inSeries; }
    void step (double dt) { if (dt <= 0.0 || farads <= 0.0) { z = ohms; gc = 0.0; } else { half = 0.5 * dt / farads; gc = 1.0 / (series + half); z = 1.0 / (1.0 / ohms + gc); } }
    double open() const { return z * gc * hist; }
    double impedance() const { return z; }
    double volts = 0.0;
    void finish (double i) { volts = z * (gc * hist + i); if (gc > 0.0) hist += 2.0 * half * gc * (volts - hist); }       // hist is what the capacitor will hold
    void startSettling() { hist = 0.0; }
    void startRunning() { hist = volts; }
private:
    double ohms = 1500, farads = 0, series = 0, z = 1500, gc = 0, half = 0, hist = 0;
};

struct Stage
{
    Device dev; Cathode k; double i = 0.0, before = 0.0;
    void step (double dt) { k.step (dt); }
    // plate current for this grid voltage, with "open" volts behind "ohms" at the plate
    double run (double vg, double open, double ohms)
    {
        const double k0 = k.open(), zk = k.impedance(), most = std::max (0.0, (open - k0) / (ohms + zk));
        double x = std::clamp (2.0 * i - before, 0.0, most), lo = 0.0, hi = most; before = i;    // start from where it was heading
        for (int n = 0; n < 24; ++n)
        {
            const auto f = dev.plate (open - k0 - (ohms + zk) * x, vg - k0 - zk * x);
            const double e = f.i - x; (e > 0.0 ? lo : hi) = x;
            double next = x + e / (1.0 + f.dp * (ohms + zk) + f.dg * zk);
            if (next < lo || next > hi) next = 0.5 * (lo + hi);
            const double moved = std::abs (next - x); x = next; if (moved * ohms < (dev.jfet ? 2.0e-4 : 5.0e-3)) break;     // each round squares the error, so what is left is far smaller
        }
        i = x; k.finish (x); return x;
    }
};

// A gain stage whose plate feeds a cathode follower's grid directly, as in the big tweeds. The follower's grid draws current on
// loud notes and leans on the first plate: that gentle squash is part of the sound, so the two are solved as one.
struct Follower
{
    Stage first; Device second; double supply = 280.0, i2 = 0.0, ig = 0.0, vp = 180.0, vk = 180.0, wasP = 180.0, wasK = 180.0;
    // plate side: "openP" behind "ohmsP". Follower cathode: "openK" behind "ohmsK", taking current in.
    void run (double vg, double openP, double ohmsP, double openK, double ohmsK)
    {
        const double k0 = first.k.open(), zk = first.k.impedance(); double i1 = first.i;
        const double sp = vp, sk = vk; vp += vp - wasP; vk += vk - wasK; wasP = sp; wasK = sk;             // start from where it was heading
        for (int n = 0; n < 30; ++n)
        {
            // first tube, linear around where it is now
            const auto a = first.dev.plate (vp - k0 - zk * i1, vg - k0 - zk * i1); const double den = 1.0 + zk * (a.dp + a.dg);
            const double Ia = i1 + (a.i - i1) / den, Ga = a.dp / den;
            const auto b = second.plate (supply - vk, vp - vk); const auto g = second.grid (vp - vk);
            const double e1 = (vp - openP) / ohmsP + Ia + g.i, e2 = (vk - openK) / ohmsK - b.i - g.i;
            const double a11 = 1.0 / ohmsP + Ga + g.dg, a12 = -g.dg, a21 = -b.dg - g.dg, a22 = 1.0 / ohmsK + b.dp + b.dg + g.dg, det = a11 * a22 - a12 * a21;
            const double lim = second.jfet ? 0.5 : 12.0;
            const double dvp = std::clamp ((a22 * e1 - a12 * e2) / det, -lim, lim), dvk = std::clamp ((a11 * e2 - a21 * e1) / det, -lim, lim);
            vp -= dvp; vk -= dvk; i1 = std::max (0.0, Ia - Ga * dvp); i2 = b.i; ig = g.i;
            if (std::abs (dvp) + std::abs (dvk) < (second.jfet ? 1.0e-4 : 2.0e-3)) break;
        }
        i2 = (vk - openK) / ohmsK; first.i = i1; first.k.finish (i1);        // i2 now includes the grid current arriving at the cathode
    }
};

// Two tubes sharing one long cathode resistor: the phase inverter that feeds a pair of power tubes. "a" gets the signal, "b" is held
// still (or gets feedback, "other"), and what comes out is the difference between the plates. Both plates sit in one network (its drive and out nodes).
struct Inverter
{
    Device dev; double tail = 48200, junction = 47000, ia = 0.0, ib = 0.0, rest = 0.0, wasA = 0.0, wasB = 0.0;
    void run (double signal, double openA, double openB, double Za, double Zb, double Zab, double other = 0.0)
    {
        const double ga = rest + signal, gb = rest + other, sa = ia, sb = ib; ia = std::max (0.0, 2.0 * ia - wasA); ib = std::max (0.0, 2.0 * ib - wasB); wasA = sa; wasB = sb;   // start from where it was heading
        struct Miss { Flow a, b; double fa, fb, size; };
        auto miss = [&] (double x, double y)
        {
            const double vk = tail * (x + y); Miss m { dev.plate (openA - Za * x - Zab * y - vk, ga - vk), dev.plate (openB - Zb * y - Zab * x - vk, gb - vk), 0, 0, 0 };
            m.fa = m.a.i - x; m.fb = m.b.i - y; m.size = std::abs (m.fa) + std::abs (m.fb); return m;
        };
        auto m = miss (ia, ib);
        for (int n = 0; n < 40; ++n)
        {
            const double aa = m.a.dp * (Za + tail) + m.a.dg * tail + 1.0, ab = m.a.dp * (Zab + tail) + m.a.dg * tail, ba = m.b.dp * (Zab + tail) + m.b.dg * tail, bb = m.b.dp * (Zb + tail) + m.b.dg * tail + 1.0;
            const double det = aa * bb - ab * ba; double da = (m.fa * bb - m.fb * ab) / det, db = (m.fb * aa - m.fa * ba) / det;
            for (int half = 0;; ++half)                     // a step that makes things worse is cut in half
            {
                const double x = std::max (0.0, ia + da), y = std::max (0.0, ib + db), moved = std::abs (x - ia) + std::abs (y - ib); const auto next = miss (x, y);
                if (next.size <= m.size || half == 12) { ia = x; ib = y; m = next; if (moved * Za < 5.0e-3) return; break; }
                da *= 0.5; db *= 0.5;
            }
        }
    }
    void settle() { rest += 0.5 * (junction * (ia + ib) - rest); }        // at idle the grids rest on the tail's upper end
};

// Any two tubes that pull on each other: through a shared cathode, or because one plate feeds the other's grid. Every pin is a wire:
// its volts with both tubes silent, and how far each tube's current moves it. Grid current is solved along with the rest.
struct Wire { double open = 0.0, a = 0.0, b = 0.0; double at (double x, double y) const { return open + a * x + b * y; } };
struct Duo
{
    Device A, B; double ia = 0.0, ib = 0.0, wasA = 0.0, wasB = 0.0, igA = 0.0, igB = 0.0, gA = 0.0, gB = 0.0;
    void run (const Wire& pA, const Wire& gridA, double ohmsA, const Wire& kA, const Wire& pB, const Wire& gridB, double ohmsB, const Wire& kB)
    {
        struct Miss { Flow a, b; double sa, sb, fa, fb, size; };
        auto miss = [&] (double x, double y)
        {
            Miss m; const double ka = kA.at (x, y), kb = kB.at (x, y); gA = gridVolts (A, gridA.at (x, y), ohmsA, ka, igA); gB = gridVolts (B, gridB.at (x, y), ohmsB, kb, igB);
            m.sa = igA > 0.0 ? 1.0 / (1.0 + ohmsA * A.grid (gA - ka).dg) : 1.0; m.sb = igB > 0.0 ? 1.0 / (1.0 + ohmsB * B.grid (gB - kb).dg) : 1.0;
            m.a = A.plate (pA.at (x, y) - ka, gA - ka); m.b = B.plate (pB.at (x, y) - kb, gB - kb); m.fa = m.a.i - x; m.fb = m.b.i - y; m.size = std::abs (m.fa) + std::abs (m.fb); return m;
        };
        const double sa = ia, sb = ib; ia = std::max (0.0, 2.0 * ia - wasA); ib = std::max (0.0, 2.0 * ib - wasB); wasA = sa; wasB = sb; auto m = miss (ia, ib);
        for (int n = 0; n < 40; ++n)
        {
            const double aa = 1.0 - m.a.dp * (pA.a - kA.a) - m.a.dg * m.sa * (gridA.a - kA.a), ab = -m.a.dp * (pA.b - kA.b) - m.a.dg * m.sa * (gridA.b - kA.b),
                         ba = -m.b.dp * (pB.a - kB.a) - m.b.dg * m.sb * (gridB.a - kB.a), bb = 1.0 - m.b.dp * (pB.b - kB.b) - m.b.dg * m.sb * (gridB.b - kB.b);
            const double det = aa * bb - ab * ba; double da = (m.fa * bb - m.fb * ab) / det, db = (m.fb * aa - m.fa * ba) / det;
            for (int half = 0;; ++half)
            {
                const double x = std::max (0.0, ia + da), y = std::max (0.0, ib + db), moved = std::abs (x - ia) + std::abs (y - ib); const auto next = miss (x, y);
                if (next.size <= m.size || half == 12) { ia = x; ib = y; m = next; if (moved < 5.0e-8) return; break; }
                da *= 0.5; db *= 0.5;
            }
        }
    }
};

//==============================================================================
// Halfband made of two chains of allpass filters: steep, cheap, and no delay worth reporting. Even and odd coefficients alternate.
template <int N> class Half
{
public:
    explicit Half (double transition)                       // elliptic halfband design (Valenzuela and Constantinides)
    {
        double k = std::tan ((1.0 - transition * 2.0) * pi / 4.0); k *= k;
        const double kk = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e, q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = 2 * N + 1;
        for (int c = 1; c <= N; ++c)
        {
            double num = 0.0, den = 0.5;
            for (int i = 0; i < 12; ++i) num += (i % 2 ? -1.0 : 1.0) * std::pow (q, i * (i + 1)) * std::sin ((2 * i + 1) * c * pi / order);
            for (int i = 1; i < 12; ++i) den += (i % 2 ? -1.0 : 1.0) * std::pow (q, i * i) * std::cos (2 * i * c * pi / order);
            const double ww = std::pow (num * std::pow (q, 0.25) / den, 2.0), t = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
            coef[(size_t) (c - 1)] = (1.0 - t) / (1.0 + t);
        }
    }
    void reset() { x.fill (0.0); y.fill (0.0); }
    void up (double in, double& a, double& b) { a = chain (in, 0); b = chain (in, 1); }
    double down (double a, double b) { return 0.5 * (chain (b, 0) + chain (a, 1)); }
private:
    double chain (double v, int from) { for (int i = from; i < N; i += 2) { const auto s = (size_t) i; const double o = coef[s] * (v - y[s]) + x[s]; x[s] = v; y[s] = o; v = o; } return v; }
    std::array<double, (size_t) N> coef {}, x {}, y {};
};

//==============================================================================
// One channel with its oversampling and its fade between amps. A Channel is one amp, start to end: prepare, glide, process, heat, fits.
enum Kick { KickOff, KickBoost, KickPush };
template <class Channel, class Params> class Voice
{
public:
    void prepare (double rate, const Params& p)
    {
        sr = rate; times = rate < 50000 ? 4 : rate < 100000 ? 2 : 1; core.prepare (rate * times, p); fade = 1.0; count = 0;
        up1.reset(); up2.reset(); dn1.reset(); dn2.reset(); setGains (p); in = inTo; out = outTo;
    }
    template <class T> void process (T* x, int n, const Params& p)
    {
        setGains (p); const double kg = 1.0 - std::exp (-1.0 / (0.005 * sr)), kk = 1.0 - std::exp (-32.0 / (0.012 * sr)), df = 1.0 / (0.004 * sr);
        for (int i = 0; i < n; ++i)
        {
            const bool change = ! core.fits (p);
            if (change) { fade -= df; if (fade <= 0.0) { const double h = core.heat; core.prepare (sr * times, p); core.heat = h; fade = 0.0; wait = (int) (0.004 * sr); } }
            else if (wait > 0) --wait; else if (fade < 1.0) fade = std::min (1.0, fade + df);
            if (--count <= 0) { count = 32; if (! change) core.glide (p, kk); }
            in += (inTo - in) * kg; out += (outTo - out) * kg;
            const double v = std::isfinite ((double) x[i]) ? std::clamp ((double) x[i], -16.0, 16.0) * in : 0.0; double y;
            if (times == 1) y = core.process (v);
            else
            {
                double u0, u1; up1.up (v, u0, u1);
                if (times == 2) { u0 = core.process (u0); u1 = core.process (u1); y = dn1.down (u0, u1); }      // in this order: the amp has a memory
                else
                {
                    double q0, q1, q2, q3; up2.up (u0, q0, q1); up2.up (u1, q2, q3);
                    q0 = core.process (q0); q1 = core.process (q1); q2 = core.process (q2); q3 = core.process (q3);
                    const double d0 = dn2.down (q0, q1), d1 = dn2.down (q2, q3); y = dn1.down (d0, d1);
                }
            }
            x[i] = (T) (y * out * fade * fade * (3.0 - 2.0 * fade));
        }
    }
    double takeHeat() { const double h = core.heat; core.heat = 0.0; return h; }
    Channel core;
private:
    void setGains (const Params& p) { const double k = std::pow (10.0, p.kickDb / 20.0); inTo = p.input * (p.kick == KickPush ? k : 1.0); outTo = p.kick == KickBoost ? k : 1.0; }
    double sr = 48000, in = 1, out = 1, inTo = 1, outTo = 1, fade = 1; int times = 4, count = 0, wait = 0;
    Half<10> up1 { 0.03 }, dn1 { 0.03 }; Half<5> up2 { 0.1 }, dn2 { 0.1 };
};

template <class Channel, class Params> class Engine
{
public:
    void prepare (double rate, const Params& p) { sr = rate; for (auto& v : voice) v.prepare (rate, p); same = true; alike = 0; last = p; }
    void reset() { prepare (sr, last); }
    template <class T> void process (T* const* x, int channels, int n, const Params& p)
    {
        last = p; voice[0].core.heat = voice[1].core.heat = 0.0;
        if (channels > 1)                                   // the same guitar on both sides needs working out only once
        {
            bool equal = true; for (int i = 0; i < n && equal; ++i) equal = ! (x[0][i] < x[1][i] || x[0][i] > x[1][i]);
            if (equal && ! same) { alike += n; if (alike > 3.0 * sr) same = true; }
            if (! equal) { if (same) voice[1] = voice[0]; same = false; alike = 0; }
        }
        voice[0].process (x[0], n, p); heat = voice[0].takeHeat();
        if (channels > 1) { if (same) std::copy (x[0], x[0] + n, x[1]); else { voice[1].process (x[1], n, p); heat = std::max (heat, voice[1].takeHeat()); } }
    }
    double lastHeat() const { return heat; }                // 1 = a grid has been pushed to its limit
    Voice<Channel, Params>& first() { return voice[0]; }
private:
    std::array<Voice<Channel, Params>, 2> voice; bool same = true; double alike = 0, sr = 48000, heat = 0; Params last;
};
}
