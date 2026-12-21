#pragma once
// Measures aliasing of a per-sample process: feeds a sine that sits exactly on an FFT bin, so true harmonics sit
// exactly on multiples of that bin and anything else is aliasing (or noise). Returns aliasing relative to the
// fundamental, in dB. No window is needed: the signal is periodic in the block.
#include <cmath>
#include <complex>
#include <vector>
#include <functional>
#include <set>

// M_PI is not standard C++: MSVC only defines it with _USE_MATH_DEFINES, so the Windows build failed on it
static constexpr double kTestPi = 3.14159265358979323846;

namespace aliasprobe
{
    inline void fft (std::vector<std::complex<double>>& a)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double ang = -2.0 * kTestPi / (double) len; const std::complex<double> wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < n; i += len) { std::complex<double> w (1); for (size_t j = 0; j < len / 2; ++j) { auto u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } }
        }
    }

    struct Result { double aliasDb, harmonicsDb, fundamentalDb; };

    // fs: sample rate; bin: the sine's bin (pick a prime); amp: its peak; proc: one sample in, one out
    inline Result measure (std::function<double (double)> proc, int bin, double amp, int log2n = 16, double maxAudibleHz = 20000.0, double fs = 48000.0)
    {
        const int n = 1 << log2n;
        for (int i = 0; i < 2 * n; ++i) proc (amp * std::sin (2.0 * kTestPi * bin * i / n));    // settle
        std::vector<std::complex<double>> a ((size_t) n);
        for (int i = 0; i < n; ++i) a[(size_t) i] = proc (amp * std::sin (2.0 * kTestPi * bin * i / n));
        fft (a);
        std::set<int> harm; for (long k = 1; (long) bin * k < n / 2; ++k) harm.insert ((int) (bin * k));
        const int maxBin = (int) (maxAudibleHz / fs * n);
        double pf = 0, ph = 0, pa = 0;
        for (int i = 1; i < n / 2 && i <= maxBin; ++i)
        {
            const double p = std::norm (a[(size_t) i]);
            if (i == bin) pf += p; else if (harm.count (i)) ph += p; else pa += p;
        }
        auto db = [] (double v) { return 10.0 * std::log10 (v + 1e-300); };
        return { db (pa) - db (pf), db (ph) - db (pf), db (pf) };
    }
}
