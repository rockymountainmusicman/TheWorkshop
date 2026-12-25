#pragma once
// The Volume knob's taper. The circuit's own volume control is far too loud for most of its travel: a third of the way up it
// is already about 6 dB louder than the pedal switched off. So the knob is spread out over the useful part:
//   12 o'clock  as loud as 3 out of 10 on the circuit's control (with the Soft clipping)
//   10          6 dB above that
// The four clipping settings differ by up to 9 dB in the circuit. They are evened out here, so changing the diodes changes the
// sound and not the loudness. Measured on Telecaster recordings (three pickups, K-weighted, Gain at 5).
#include <algorithm>
#include <cmath>

namespace king
{
constexpr double volumeMiddle = 0.3 * 0.3;       // output gain at 12 o'clock: the circuit's volume is squared
constexpr double volumeTopDb  = 6.0;             // 10, above 12 o'clock

// by clipping setting: Off, Soft, Hard, Asymmetric
inline double clipTrimDb (int clipMode)
{
    constexpr double db[] { -9.1, 0.0, -4.5, -2.5 };
    return db[std::clamp (clipMode, 0, 3)];
}

inline double fromDb (double db)     { return std::pow (10.0, db / 20.0); }
inline double toDb (double gain)     { return 20.0 * std::log10 (std::max (gain, 1.0e-12)); }

// knob 0..1 to output gain
inline double volumeExponent()       { return volumeTopDb / toDb (2.0); }
inline double volumeGain (double knob, int clipMode)
{
    return knob <= 0.0 ? 0.0 : volumeMiddle * std::pow (2.0 * knob, volumeExponent()) * fromDb (clipTrimDb (clipMode));
}

// Songs and presets saved before this taper may be louder than the knob now goes. What is missing above 10 is kept with them
// (keptDb) and only counts at the very top of the knob, so turning it down brings the volume back to normal.
inline double keptShare (double knob) { return std::clamp ((knob - 0.9) / 0.1, 0.0, 1.0); }

// The value for ChannelParams::volume, which the circuit squares.
inline double circuitVolume (double knob, int clipMode, double keptDb)
{
    return std::sqrt (volumeGain (knob, clipMode) * fromDb (keptDb * keptShare (knob)));
}

// A volume saved on the old scale (0..1, squared) as a knob position on this one, with the same loudness.
struct ConvertedVolume { double knob = 0.0, keptDb = 0.0; };
inline ConvertedVolume convertOldVolume (double old, int clipMode)
{
    const double gain = old * old, top = volumeGain (1.0, clipMode);
    if (gain <= 0.0) return {};
    if (gain > top)  return { 1.0, toDb (gain / top) };
    double knob = 0.5 * std::pow (gain / (volumeMiddle * fromDb (clipTrimDb (clipMode))), 1.0 / volumeExponent());
    return { std::min (knob, 1.0), 0.0 };
}
} // namespace king
