// SPDX-License-Identifier: AGPL-3.0-only
// Spectra for the tests.
#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace converse::analysis
{

inline double decibels (double power) { return power > 0.0 ? 10.0 * std::log10 (power) : -999.0; }

inline void fft (std::vector<std::complex<double>>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (std::size_t length = 2; length <= n; length <<= 1)
    {
        std::vector<std::complex<double>> turn (length / 2);
        for (std::size_t k = 0; k < turn.size(); ++k)
            turn[k] = std::polar (1.0, -2.0 * std::numbers::pi * static_cast<double> (k) / static_cast<double> (length));
        for (std::size_t i = 0; i < n; i += length)
            for (std::size_t k = 0; k < turn.size(); ++k)
            {
                const auto u = a[i + k], v = a[i + k + turn.size()] * turn[k];
                a[i + k] = u + v;
                a[i + k + turn.size()] = u - v;
            }
    }
}

struct Spectrum
{
    double binHz = 1.0;
    std::vector<double> power; // up to Nyquist, in energy per second of signal at any rate

    double band (double fromHz, double toHz) const
    {
        // Each bin counts for the part of it that lies in the band.
        double sum = 0.0;
        for (auto k = static_cast<std::size_t> (std::max (0.0, fromHz / binHz - 0.5)); k < power.size(); ++k)
        {
            const double low = (static_cast<double> (k) - 0.5) * binHz;
            if (low >= toHz)
                break;
            sum += power[k] * std::clamp ((std::min (toHz, low + binHz) - std::max (fromHz, low)) / binHz, 0.0, 1.0);
        }
        return sum;
    }
};

// `window`: four-term Blackman-Harris, side lobes under -92 dB, for steady tones.
inline Spectrum spectrum (const std::vector<float>& x, std::size_t from, std::size_t to, double rate, bool window)
{
    to = std::min (to, x.size());
    const std::size_t count = to - from;
    std::vector<std::complex<double>> a (4 * std::bit_ceil (count)); // zeros after it: finer bins
    for (std::size_t i = 0; i < count; ++i)
    {
        const double t = 2.0 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (count);
        const double w = window ? 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t) : 1.0;
        a[i] = w * static_cast<double> (x[from + i]);
    }
    fft (a);
    Spectrum s;
    s.binHz = rate / static_cast<double> (a.size());
    const double scale = 2.0 / (static_cast<double> (a.size()) * rate);
    for (std::size_t k = 0; k <= a.size() / 2; ++k)
        s.power.push_back (scale * std::norm (a[k]));
    return s;
}

// Third-octave centres from 50 Hz to `highestHz`.
inline std::vector<double> thirdOctaves (double highestHz)
{
    std::vector<double> centres;
    for (int i = -13; i <= 13; ++i)
        if (const double hz = 1000.0 * std::pow (2.0, i / 3.0); hz < 1.05 * highestHz)
            centres.push_back (hz);
    return centres;
}

inline double thirdOctave (const Spectrum& s, double centre)
{
    const double half = std::pow (2.0, 1.0 / 6.0);
    return s.band (centre / half, centre * half);
}

} // namespace converse::analysis
