// JUCE-free sanity checks for the circuit model.
#include "../dsp/KingCircuit.h"
#include "../dsp/VolumeTaper.h"
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } } while (0)

static double measureRms (king::ChannelParams p, double freq, double amp, double fs)
{
    king::KingChannel ch;
    ch.setTarget (p);
    ch.prepare (fs);
    const int n = (int) fs;   // 1 second
    double acc = 0; int cnt = 0;
    for (int i = 0; i < n; ++i)
    {
        if (i % 64 == 0) ch.updateCoefficients();
        const double y = ch.process (amp * std::sin (2 * king::pi * freq * i / fs));
        if (i > n / 2) { acc += y * y; ++cnt; }
    }
    return std::sqrt (acc / cnt);
}

static void volumeTaper()
{
    using namespace king;
    auto near = [] (double a, double b) { return std::abs (a - b) < 1.0e-9; };
    CHECK (near (circuitVolume (0.5, 1, 0.0), 0.3), "volume at 12 o'clock is 3 on the circuit's control");
    CHECK (volumeGain (0.0, 1) == 0.0, "volume 0 is silent");
    for (int clip = 0; clip < 4; ++clip)
    {
        CHECK (near (toDb (volumeGain (1.0, clip) / volumeGain (0.5, clip)), 6.0), "volume at 10 is 6 dB above 12 o'clock");
        for (int i = 0; i <= 100; ++i)
        {
            const double old = i / 100.0, v = circuitVolume (convertOldVolume (old, clip).knob, clip, convertOldVolume (old, clip).keptDb);
            CHECK (std::abs (v - old) < 1.0e-6, "an old volume keeps its loudness");
        }
    }
    CHECK (near (circuitVolume (0.9, 1, 12.0), circuitVolume (0.9, 1, 0.0)), "turning an old song's volume down brings it back to normal");
}

int main()
{
    volumeTaper();
    const double fs = 192000.0;

    // 1. Stage 1 gain: DC gain 1 (knob 0) -> HF gain ~ 1 + Rg/(R3+R5) with knob 1
    {
        auto c = king::gainStageCoeffs (1.0, fs);
        const double mid = king::biquadMagnitude (c, 1000.0, fs);
        const double expected = 1.0 + 100e3 / 37e3;
        CHECK (std::abs (mid - expected) / expected < 0.15, "stage1 gain at 1 kHz ~ 3.7x");
        auto c0 = king::gainStageCoeffs (0.0, fs);
        CHECK (std::abs (king::biquadMagnitude (c0, 1000.0, fs) - 1.0) < 0.02, "stage1 unity at gain 0");
    }

    // 2. Tone network: more tone = brighter; presence adds treble
    {
        auto dark   = king::toneCoeffs (0.0, 0.0, fs);
        auto bright = king::toneCoeffs (1.0, 0.0, fs);
        CHECK (king::biquadMagnitude (bright, 8000, fs) > 2.0 * king::biquadMagnitude (dark, 8000, fs),
               "tone knob opens treble");
        auto p0 = king::toneCoeffs (0.0, 0.0, fs);
        auto p1 = king::toneCoeffs (0.0, 1.0, fs);
        CHECK (king::biquadMagnitude (p0, 10000, fs) > 0.0, "tone finite");
        CHECK (king::biquadMagnitude (p0, 20, fs) > 0.97 && king::biquadMagnitude (p1, 20, fs) > 0.97,
               "tone unity at low frequencies");
    }

    // 3. Clipper: output bounded by ~diode drop and monotonic
    {
        king::DiodeClipper d;
        double prev = -10;
        bool mono = true;
        for (double v = -4; v <= 4; v += 0.01)
        {
            const double y = d.process (v, 1);
            if (y < prev - 1e-6) mono = false;
            prev = y;
        }
        CHECK (mono, "clipper monotonic");
        d.reset();
        const double y = d.process (3.0, 1);
        CHECK (y > 0.4 && y < 0.9, "1-diode clip level 0.4..0.9 V");
        d.reset();
        const double y2 = d.process (3.0, 2);
        CHECK (y2 > y, "2-diode clips higher than 1-diode");
        d.reset();
        const double up = d.process (3.0, 3);
        d.reset();
        const double dn = d.process (-3.0, 3);
        CHECK (std::abs (dn) > 1.5 * std::abs (up), "asymmetric mode clips harder one way");
    }

    // 4. Whole channel: bounded, grows with gain, silent in -> silent out
    {
        king::ChannelParams p;
        p.volume = 1.0;
        p.gain = 0.2;  const double lo = measureRms (p, 440, 0.005, fs);
        p.gain = 1.0;  const double hi = measureRms (p, 440, 0.005, fs);
        CHECK (hi > lo, "more gain -> more output");
        CHECK (std::isfinite (hi) && hi < 10.0, "output finite");
        CHECK (measureRms (p, 440, 0.0, fs) < 1e-6, "silence stays silent");
        std::printf ("rms gain0.2=%.3f gain1.0=%.3f\n", lo, hi);
    }

    std::printf (failures ? "%d FAILURES\n" : "All DSP tests passed\n", failures);
    return failures ? 1 : 0;
}
