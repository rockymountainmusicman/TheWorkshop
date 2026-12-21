#pragma once
// Quiet On The Set: spectral noise suppression (JUCE-free, header only).
//
// How it works
//  * The signal is cut into overlapping frames (sqrt-Hann window, 75 % overlap) and taken to the frequency domain.
//    The frame is 2048 samples at 44.1 / 48 kHz, 4096 at 88.2 / 96 kHz and 8192 above, so the resolution in Hz (and the
//    sound) is the same at every sample rate. The latency is one frame (about 43 ms) and never changes while running.
//  * The noise level in every frequency bin comes from a learned noise PRINT (press Learn while only the noise plays),
//    from an ADAPTIVE estimate that follows the quietest level in each bin, or from both (the louder of the two).
//  * Each bin is turned down by how far it stands above the noise times the Sensitivity: bins well above the noise pass,
//    bins at the noise go down by Reduction (a Wiener curve, never below the Reduction floor).
//  * The gains follow a decision-directed SNR estimate (Smoothing) and are smoothed over time (fast attack, Release),
//    which keeps the "musical noise" (twittering) of plain spectral subtraction away. Only bins between Low and High are touched.
//  * Listen to noise plays what is being taken away (dry minus processed), handy to check you are not eating the source.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace quiet
{
constexpr double pi = 3.14159265358979323846;

enum Mode { modePrint = 0, modeAdaptive, modeBoth, kNumModes };
inline const char* modeName (int m)
{
    static const char* n[] = { "Noise print", "Adaptive", "Print + adaptive" };
    return n[std::clamp (m, 0, kNumModes - 1)];
}

struct Params
{
    double reductionDb = 18.0;    // how far the noise is pushed down, 0 .. 60 dB
    double sensitivityDb = 6.0;   // threshold above the noise level, -12 .. +24 dB (higher = more is treated as noise)
    double releaseMs = 150.0;     // how fast a bin closes again after a sound stops, 10 .. 1000 ms
    double smoothing = 0.5;       // 0 .. 1: more = smoother, fewer artefacts, a little slower to open
    double lowHz = 20.0;          // only bins between lowHz and highHz are processed (20 Hz / 20 kHz = no limit)
    double highHz = 20000.0;
    int mode = modeBoth;
    bool link = true;             // stereo link: both sides get the same gains
    bool listenNoise = false;     // output what is removed
    double mix = 1.0;             // 0 .. 1 (dry is delayed to line up)
    double outputDb = 0.0;
};

// A learned noise print: noise power on a fixed grid of frequencies from 0 to `nyquist`.
constexpr int kGrid = 2048;
struct NoisePrint
{
    double nyquist = 0.0;
    std::vector<float> power = std::vector<float> (kGrid, 0.0f);
    bool valid() const { return nyquist > 0.0; }
};

// Data for the spectrum display, written by the audio thread, read by the editor (lock-free, races are harmless).
constexpr int kDisplay = 240;
struct Display
{
    std::array<std::atomic<float>, kDisplay> in {}, out {}, noise {}, thresh {};
    std::atomic<float> reductionDb { 0.0f };   // average reduction over the band, for the meter
    std::atomic<int> frames { 0 };
    static double freqOf (int i) { return 20.0 * std::pow (1000.0, (double) i / (double) (kDisplay - 1)); }   // 20 Hz .. 20 kHz
};

//==============================================================================
class Fft
{
public:
    void init (int n)
    {
        size = n; bits = 0;
        while ((1 << bits) < n) ++bits;
        tw.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * pi * i / n);
        rev.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t) i] = r;
        }
    }
    // in place; inverse is unscaled (divide by n yourself)
    void run (std::complex<double>* x, bool inverse) const
    {
        for (int i = 0; i < size; ++i) if (i < rev[(size_t) i]) std::swap (x[i], x[rev[(size_t) i]]);
        for (int len = 2; len <= size; len <<= 1)
        {
            const int half = len >> 1, step = size / len;
            for (int i = 0; i < size; i += len)
                for (int j = 0; j < half; ++j)
                {
                    auto w = tw[(size_t) (j * step)];
                    if (inverse) w = std::conj (w);
                    const auto u = x[i + j], v = x[i + j + half] * w;
                    x[i + j] = u + v;
                    x[i + j + half] = u - v;
                }
        }
    }
private:
    int size = 0, bits = 0;
    std::vector<std::complex<double>> tw;
    std::vector<int> rev;
};

//==============================================================================
class Denoiser
{
public:
    static int frameSizeFor (double sr) { return sr <= 50000.0 ? 2048 : (sr <= 100000.0 ? 4096 : 8192); }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        N = frameSizeFor (sr); H = N / 4; bins = N / 2 + 1;
        fft.init (N);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (0.5 - 0.5 * std::cos (2.0 * pi * i / N));   // periodic sqrt-Hann
        olaScale = 0.5;   // analysis x synthesis window = Hann, and Hann frames at 75 % overlap add up to 2
        for (auto& c : ch)
        {
            c.ring.assign ((size_t) N, 0.0f);
            c.acc.assign ((size_t) N, 0.0f);
            c.spec.assign ((size_t) N, {});
            c.power.assign ((size_t) bins, 0.0);
            c.smooth.assign ((size_t) bins, 0.0);
            c.minimum.assign ((size_t) bins, 1e9);
            c.gain.assign ((size_t) bins, 1.0);
            c.raw.assign ((size_t) bins, 1.0);
            c.cleanPrev.assign ((size_t) bins, 0.0);
        }
        printBins.assign ((size_t) bins, 0.0);
        learnAcc.assign ((size_t) bins, 0.0);
        noiseBins.assign ((size_t) bins, 0.0);
        pos = 0; hop = 0; learnFrames = 0; framesSeen = 0;
        loadedPrintVersion = -1;
        update (params);
    }

    int latencySamples() const { return N; }
    int frameSize() const { return N; }
    double sampleRate() const { return sr; }

    void update (const Params& p)
    {
        params = p;
        floorGain = std::pow (10.0, -std::clamp (p.reductionDb, 0.0, 80.0) / 20.0);
        threshold = std::pow (10.0, p.sensitivityDb / 10.0);
        const double hopSec = (double) H / sr;
        relCoef = 1.0 - std::exp (-hopSec / (std::max (p.releaseMs, 1.0) * 0.001));
        attCoef = 1.0 - std::exp (-hopSec / 0.004);
        riseCoef = std::pow (10.0, 3.0 / 10.0 * hopSec);   // the adaptive floor may rise 3 dB a second
        outGain = std::pow (10.0, p.outputDb / 20.0);
    }

    // ---- noise print (learn / set / get) -------------------------------------------------------------------------
    // Learning is switched from the editor; the audio thread does the work and publishes the print when it stops.
    void setLearning (bool on) { learnWanted.store (on); }
    bool isLearning() const { return learnWanted.load(); }

    void setPrint (const NoisePrint& p)   // message thread (state restore, clear)
    {
        printNyquist.store (p.valid() ? p.nyquist : 0.0);
        for (int g = 0; g < kGrid; ++g) printGrid[(size_t) g].store (g < (int) p.power.size() ? p.power[(size_t) g] : 0.0f);
        printVersion.fetch_add (1);
    }
    NoisePrint getPrint() const
    {
        NoisePrint p;
        p.nyquist = printNyquist.load();
        for (int g = 0; g < kGrid; ++g) p.power[(size_t) g] = printGrid[(size_t) g].load();
        return p;
    }
    bool hasPrint() const { return printNyquist.load() > 0.0; }
    int getPrintVersion() const { return printVersion.load(); }

    Display display;

    // ---- audio --------------------------------------------------------------------------------------------------------
    void process (float& l, float& r)
    {
        float* io[2] = { &l, &r };
        float y[2], dry[2];
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            y[c] = s.acc[(size_t) pos];
            s.acc[(size_t) pos] = 0.0f;
            dry[c] = s.ring[(size_t) pos];
            s.ring[(size_t) pos] = *io[c];
        }
        if (++pos == N) pos = 0;
        if (++hop == H) { hop = 0; processFrame(); }

        for (int c = 0; c < 2; ++c)
        {
            const double wet = params.listenNoise ? (double) dry[c] - (double) y[c]
                                                  : (double) dry[c] + params.mix * ((double) y[c] - (double) dry[c]);
            *io[c] = (float) (wet * outGain);
        }
    }

private:
    struct Channel
    {
        std::vector<float> ring, acc;
        std::vector<std::complex<double>> spec;
        std::vector<double> power, smooth, minimum, gain, raw, cleanPrev;
    };

    void loadPrintIntoBins()
    {
        const double nyq = printNyquist.load();
        for (int k = 0; k < bins; ++k)
        {
            if (nyq <= 0.0) { printBins[(size_t) k] = 0.0; continue; }
            const double f = (double) k * sr / N;
            const double gpos = std::min (f / nyq * (kGrid - 1), (double) (kGrid - 1));
            const int g0 = (int) gpos, g1 = std::min (g0 + 1, kGrid - 1);
            const double t = gpos - g0;
            printBins[(size_t) k] = (1.0 - t) * printGrid[(size_t) g0].load() + t * printGrid[(size_t) g1].load();
        }
    }

    void finishLearning()
    {
        if (learnFrames >= 4)
        {
            const double nyq = sr * 0.5;
            for (int g = 0; g < kGrid; ++g)
            {
                const double bpos = (double) g / (kGrid - 1) * (bins - 1);
                const int b0 = (int) bpos, b1 = std::min (b0 + 1, bins - 1);
                const double t = bpos - b0;
                printGrid[(size_t) g].store ((float) (((1.0 - t) * learnAcc[(size_t) b0] + t * learnAcc[(size_t) b1]) / learnFrames));
            }
            printNyquist.store (nyq);
            printVersion.fetch_add (1);
        }
        learnFrames = 0;
        std::fill (learnAcc.begin(), learnAcc.end(), 0.0);
    }

    static double bandWeight (double f, double lo, double hi)
    {
        // 1 inside [lo, hi], fading out over a third of an octave outside. Low at 20 Hz or less and High at 20 kHz or more
        // mean no limit on that side (so the band reaches DC and Nyquist).
        const double fade = 0.3333;
        double w = 1.0;
        if (lo > 20.0 && f < lo) w = f <= 0.0 ? 0.0 : std::max (0.0, 1.0 - std::log2 (lo / f) / fade);
        if (hi < 20000.0 && f > hi) w = std::min (w, std::max (0.0, 1.0 - std::log2 (f / hi) / fade));
        return w;
    }

    void processFrame()
    {
        ++framesSeen;
        const double norm = 2.0 / N;   // |X|^2 * 2/N: white noise of variance s^2 reads s^2 in every bin, at any frame size

        // analysis
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            for (int i = 0; i < N; ++i) s.spec[(size_t) i] = { s.ring[(size_t) ((pos + i) % N)] * win[(size_t) i], 0.0 };
            fft.run (s.spec.data(), false);
            for (int k = 0; k < bins; ++k)
            {
                const double p = std::norm (s.spec[(size_t) k]) * norm;
                s.power[(size_t) k] = p;
                s.smooth[(size_t) k] = framesSeen == 1 ? p : 0.75 * s.smooth[(size_t) k] + 0.25 * p;
                double& m = s.minimum[(size_t) k];
                m = std::min (m * riseCoef, std::max (s.smooth[(size_t) k], 1e-24));
            }
        }

        // learning
        const bool learning = learnWanted.load();
        if (learning)
        {
            for (int k = 0; k < bins; ++k) learnAcc[(size_t) k] += 0.5 * (ch[0].power[(size_t) k] + ch[1].power[(size_t) k]);
            ++learnFrames;
        }
        else if (wasLearning) finishLearning();
        wasLearning = learning;

        const int v = printVersion.load();
        if (v != loadedPrintVersion) { loadPrintIntoBins(); loadedPrintVersion = v; }
        const bool havePrint = printNyquist.load() > 0.0;
        const int mode = (params.mode == modePrint && ! havePrint) ? modeAdaptive : params.mode;

        // gains: decision-directed (Ephraim-Malah style) a-priori SNR, then a Wiener curve. The a-priori SNR leans on the
        // previous frame's clean estimate, so lone noise peaks (the "musical noise" of plain subtraction) stay down while
        // steady sounds keep their level. Smoothing sets how much it leans on the previous frame.
        const double alpha = 0.90 + 0.09 * std::clamp (params.smoothing, 0.0, 1.0);
        double redSum = 0.0, redW = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            for (int k = 0; k < bins; ++k)
            {
                const double adaptive = s.minimum[(size_t) k] * kMinBias;   // the minimum sits below the mean of the noise
                const double printed = printBins[(size_t) k];
                const double n = mode == modePrint ? printed : (mode == modeAdaptive ? adaptive : std::max (printed, adaptive));
                noiseBins[(size_t) k] = c == 0 ? n : 0.5 * (noiseBins[(size_t) k] + n);
                const double nt = threshold * n + 1e-24;
                const double post = s.power[(size_t) k] / nt;
                const double prio = alpha * s.cleanPrev[(size_t) k] / nt + (1.0 - alpha) * std::max (post - 1.0, 0.0);
                const double g = prio / (1.0 + prio);
                s.raw[(size_t) k] = g;
                s.cleanPrev[(size_t) k] = g * g * s.power[(size_t) k];
            }
        }
        if (params.link)
            for (int k = 0; k < bins; ++k) ch[0].raw[(size_t) k] = ch[1].raw[(size_t) k] = 0.5 * (ch[0].raw[(size_t) k] + ch[1].raw[(size_t) k]);

        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            for (int k = 0; k < bins; ++k)
            {
                double target = floorGain + (1.0 - floorGain) * s.raw[(size_t) k];
                const double w = bandWeight ((double) k * sr / N, params.lowHz, params.highHz);
                target = 1.0 - w * (1.0 - target);
                double& g = s.gain[(size_t) k];
                g += (target - g) * (target > g ? attCoef : relCoef);
                if (w > 0.5) { redSum += -20.0 * std::log10 (std::max (g, 1e-6)); redW += 1.0; }
                s.spec[(size_t) k] *= g;
                if (k > 0 && k < N / 2) s.spec[(size_t) (N - k)] = std::conj (s.spec[(size_t) k]);
            }
            s.spec[0] = { s.spec[0].real(), 0.0 };
            s.spec[(size_t) (N / 2)] = { s.spec[(size_t) (N / 2)].real(), 0.0 };
            fft.run (s.spec.data(), true);
            const double scale = olaScale / N;
            for (int i = 0; i < N; ++i)
                s.acc[(size_t) ((pos + i) % N)] += (float) (s.spec[(size_t) i].real() * win[(size_t) i] * scale);
        }

        // display
        for (int i = 0; i < kDisplay; ++i)
        {
            const double f = Display::freqOf (i);
            const int k = std::clamp ((int) std::lround (f * N / sr), 1, bins - 1);
            const double pin = 0.5 * (ch[0].smooth[(size_t) k] + ch[1].smooth[(size_t) k]);
            const double g = 0.5 * (ch[0].gain[(size_t) k] + ch[1].gain[(size_t) k]);
            auto db = [] (double p) { return (float) (10.0 * std::log10 (p + 1e-14)); };
            display.in[(size_t) i].store (db (pin));
            display.out[(size_t) i].store (db (pin * g * g));
            display.noise[(size_t) i].store (db (noiseBins[(size_t) k]));
            display.thresh[(size_t) i].store (db (noiseBins[(size_t) k] * threshold));
        }
        display.reductionDb.store (redW > 0.0 ? (float) (redSum / redW) : 0.0f);
        display.frames.fetch_add (1);
    }

    static constexpr double kMinBias = 1.8;
    double sr = 48000.0;
    int N = 2048, H = 512, bins = 1025, pos = 0, hop = 0;
    Fft fft;
    std::vector<double> win;
    double olaScale = 1.0;
    Channel ch[2];
    Params params;
    double floorGain = 0.125, threshold = 4.0, relCoef = 0.1, attCoef = 0.9, riseCoef = 1.0, outGain = 1.0;
    std::vector<double> printBins, learnAcc, noiseBins;
    int learnFrames = 0, loadedPrintVersion = -1;
    long long framesSeen = 0;
    bool wasLearning = false;

    std::atomic<bool> learnWanted { false };
    std::atomic<double> printNyquist { 0.0 };
    std::array<std::atomic<float>, kGrid> printGrid {};
    std::atomic<int> printVersion { 0 };
};
}
