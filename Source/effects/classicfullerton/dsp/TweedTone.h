#pragma once
// The tone and volume circuits of eight American amps, 1946 to 1965, as networks for classicfullertonamp::Net. JUCE-free and free of any
// plugin, so a pedal or an amp can use them alike. Each one starts at node "from" and returns the node the next grid listens to.
// Knobs are 0..1 positions; the pot tapers are applied here.
//
// Part values are the ones printed on the factory drawings, as transcribed and checked by the Circuit Codex project
// (circuitcodex.com).
// The 1946 amp comes from the drawing on robrobinette.com.
#include "AmpCore.h"

namespace tweedtone
{
struct Knobs { double volume = 0.5, treble = 0.5, middle = 0.5, bass = 0.5; bool bright = false; };

// The 1946 wooden amp. Its Volume is wired backwards like the mid-fifties tweed's, with nothing hopping over it.
inline int woodVolume (classicfullertonamp::Net& n, int from, const Knobs& k)
{
    const int wiper = n.node(), grid = n.node(); const double v = classicfullertonamp::audioTaper (k.volume);
    n.C (from, wiper, 0.02e-6); n.R (wiper, 0, 1.0e6 * v + 100.0); n.R (wiper, grid, 1.0e6 * (1.0 - v) + 100.0); n.R (grid, 0, 1.0e6);
    return grid;
}
// ...and its Tone, which sits across the power tubes' plates: a capacitor and a 2M pot over about 8k of output transformer. Drawn here
// 500 times larger, so that the tube before it does not feel it.
inline int woodTone (classicfullertonamp::Net& n, int from, const Knobs& k)
{
    const int out = n.node(), leg = n.node(); n.R (from, out, 500 * 8.0e3); n.C (out, leg, 0.05e-6 / 500); n.R (leg, 0, 500 * (2.0e6 * classicfullertonamp::audioTaper (k.treble) + 50.0));
    return out;
}

// The smallest tweed, 1955: a Volume and nothing else.
inline int champVolume (classicfullertonamp::Net& n, int from, const Knobs& k)
{
    const int top = n.node(), grid = n.node(); n.C (from, top, 0.02e-6); n.pot (top, grid, 0, 1.0e6, classicfullertonamp::audioTaper (k.volume)); return grid;
}

// Small tweed, 1957. One Tone knob: up, highs hop over the Volume control; down, they bleed to ground.
inline int smallTweed (classicfullertonamp::Net& n, int from, const Knobs& k)
{
    const int top = n.node(), grid = n.node(), dark = n.node(), bright = n.node();
    n.C (from, top, 0.02e-6); n.pot (top, grid, 0, 1.0e6, classicfullertonamp::audioTaper (k.volume));
    n.pot (bright, top, dark, 1.0e6, k.treble);                      // the coupler feeds the Tone pot's wiper
    n.C (dark, 0, 0.005e-6); n.C (bright, grid, 500.0e-12);
    return grid;
}

// Mid-fifties tweed. The Volume pot is wired backwards, fed on its wiper, so Volume and Tone lean on each other.
inline int wideTweed (classicfullertonamp::Net& n, int from, const Knobs& k)
{
    const int wiper = n.node(), grid = n.node(), bright = n.node(), dark = n.node();
    const double v = classicfullertonamp::audioTaper (k.volume);
    n.C (from, wiper, 0.1e-6); n.R (wiper, 0, 1.0e6 * v + 100.0); n.R (wiper, grid, 1.0e6 * (1.0 - v) + 100.0);
    n.R (grid, 0, 1.0e6);                                                  // the other channel's Volume, turned down
    n.C (wiper, bright, 500.0e-12); n.pot (bright, grid, dark, 1.0e6, classicfullertonamp::audioTaper (k.treble)); n.C (dark, 0, 0.005e-6);
    return grid;
}

// Big tweed, 1957 to 1960. The Volume and mixer ahead of the second tube...
inline int bigTweedVolume (classicfullertonamp::Net& n, int from, const Knobs& k)
{
    const int top = n.node(), wiper = n.node(), grid = n.node();
    n.C (from, top, 0.02e-6); n.pot (top, wiper, 0, 1.0e6, classicfullertonamp::audioTaper (k.volume)); n.C (top, wiper, k.bright ? 100.0e-12 : 1.0e-15);
    n.R (wiper, grid, 270.0e3); n.R (grid, 0, 270.0e3);                    // the other channel's mixing resistor, its Volume down
    return grid;
}
// ...and the tone network after the cathode follower: treble and bass on separate branches. "tap" gets the bass branch, where the
// amp takes its feedback from.
inline int bigTweedTone (classicfullertonamp::Net& n, int from, const Knobs& k, int& tap)
{
    const int hot = n.node(), out = n.node(), cold = n.node(), bassIn = n.node(), bassW = n.node(), leg = n.node();
    n.C (from, hot, 250.0e-12); n.pot (hot, out, cold, 1.0e6, k.treble); n.C (cold, 0, 0.01e-6);
    n.C (from, bassIn, 0.1e-6); n.R (bassIn, 0, 220.0e3); n.R (bassIn, bassW, 100.0e3);
    n.pot (leg, bassW, 0, 1.0e6, classicfullertonamp::audioTaper (k.bass)); n.C (leg, 0, 0.005e-6); n.R (bassW, out, 220.0e3);
    tap = bassIn; return out;
}

// The four-speaker tweed, 1958 to 1960, after its cathode follower: treble, middle and bass in one ladder. The whole Middle pot stands in
// the ground leg, with a capacitor on its wiper.
inline int fourTenTone (classicfullertonamp::Net& n, int from, const Knobs& k)
{
    const int hot = n.node(), out = n.node(), slope = n.node(), low = n.node(), top = n.node(), mid = n.node();
    n.C (from, hot, 250.0e-12); n.R (from, slope, 56.0e3); n.C (slope, low, 0.02e-6); n.C (slope, mid, 0.02e-6);
    n.pot (hot, out, low, 250.0e3, k.treble); n.R (low, top, 1.0e6 * classicfullertonamp::audioTaper (k.bass) + 20.0); n.pot (top, mid, 0, 25.0e3, k.middle);
    return out;
}

// Black panel, 1963 on: treble, middle and bass in one ladder, driven straight from the plate. The smaller amps have no Middle knob,
// only a 6.8k resistor in its place.
struct Ladder { double slope = 100.0e3, trebleCap = 250.0e-12, bassCap = 0.1e-6, middleCap = 0.047e-6, treblePot = 250.0e3, bassPot = 250.0e3, middlePot = 10.0e3, fixedMiddle = 0.0; };
inline int ladder (classicfullertonamp::Net& n, int from, const Knobs& k, const Ladder& p)
{
    const int hot = n.node(), out = n.node(), slope = n.node(), low = n.node(), mid = n.node();
    n.C (from, hot, p.trebleCap); n.R (from, slope, p.slope); n.C (slope, low, p.bassCap); n.C (slope, mid, p.middleCap);
    n.pot (hot, out, low, p.treblePot, classicfullertonamp::audioTaper (k.treble));
    n.R (low, mid, p.bassPot * classicfullertonamp::audioTaper (k.bass) + 20.0);
    n.R (mid, 0, p.fixedMiddle > 0.0 ? p.fixedMiddle : p.middlePot * classicfullertonamp::audioTaper (k.middle) + 20.0);
    return out;
}
inline int blackface (classicfullertonamp::Net& n, int from, const Knobs& k, bool big)
{
    Ladder p; if (! big) p.fixedMiddle = 6800.0;
    const int top = ladder (n, from, k, p), grid = n.node();
    n.pot (top, grid, 0, 1.0e6, classicfullertonamp::audioTaper (k.volume)); n.C (top, grid, ! k.bright ? 1.0e-15 : big ? 120.0e-12 : 47.0e-12);
    return grid;
}
}
