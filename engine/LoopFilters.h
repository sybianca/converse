// SPDX-License-Identifier: AGPL-3.0-only
// The filters of the echo loop. Two rules drive them: no gain above 1 at any frequency, since they apply at
// every pass, and the same curve at every sample rate. Hence coefficients matched to the analogue response
// instead of the plain bilinear transform, which would darken the highs near Nyquist (docs/adr/0002).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace converse
{

// Two integrators (trapezoidal state-variable form), which stay stable while the cutoff moves.
// The output is a mix of the three responses of the same poles.
struct SecondOrderCoefficients
{
    double g = 0.0, k = 0.0, scale = 1.0;
    double low = 0.0, band = 0.0, high = 1.0;

    // Butterworth, 12 dB per octave. Bilinear: the cutoff stays far below Nyquist (1 kHz against 44.1 kHz).
    static SecondOrderCoefficients highPass (double cutoffHz, double sampleRate) noexcept
    {
        SecondOrderCoefficients c;
        c.g = std::tan (std::numbers::pi * cutoffHz / sampleRate);
        c.k = std::numbers::sqrt2;
        c.finish();
        return c;
    }

    // 12 dB per octave, Butterworth unless `q` says otherwise (above 0.5, for the sections of a steeper filter).
    // Poles of the analogue filter, and zeros that give the exact level at 0 Hz and at the cutoff
    // (M. Vicanek, "Matched Second Order Digital Filters", 2016).
    static SecondOrderCoefficients lowPass (double cutoffHz, double sampleRate, double q = 1.0 / std::numbers::sqrt2) noexcept
    {
        const double w = 2.0 * std::numbers::pi * cutoffHz / sampleRate;
        const double decay = std::exp (-w / (2.0 * q));
        const double a1 = -2.0 * decay * std::cos (w * std::sqrt (1.0 - 1.0 / (4.0 * q * q)));
        const double a2 = decay * decay;

        const double atDc = 1.0 + a1 + a2, atNyquist = 1.0 - a1 + a2;
        const double s = std::sin (0.5 * w), p1 = s * s, p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
        const double powerAtCutoff = q * q * (atDc * atDc * p0 + atNyquist * atNyquist * p1 - 4.0 * a2 * p2);
        const double root0 = atDc;
        const double root1 = std::sqrt (std::max (0.0, (powerAtCutoff - atDc * atDc * p0) / p1));
        const double b0 = 0.5 * (root0 + root1), b1 = root0 - b0;

        SecondOrderCoefficients c;
        const double d = 4.0 / atNyquist;
        c.g = std::sqrt (atDc / atNyquist);
        c.k = (1.0 - a2) * d / (2.0 * c.g);
        c.low = 1.0; // (b0 + b1) d / (4 g^2)
        c.high = (b0 - b1) * d / 4.0;
        c.band = b0 * d / (2.0 * c.g);
        c.finish();
        return c;
    }

    // The same poles by the bilinear transform. Its highs fall faster near Nyquist, but it delays the sound by the same
    // time at every sample rate, where the matched form adds a fraction of a sample. Digital needs that: its clock
    // must cut the same wave at the same place.
    static SecondOrderCoefficients evenLowPass (double cutoffHz, double sampleRate, double q = 1.0 / std::numbers::sqrt2) noexcept
    {
        SecondOrderCoefficients c;
        c.g = std::tan (std::numbers::pi * cutoffHz / sampleRate);
        c.k = 1.0 / q;
        c.low = 1.0;
        c.high = 0.0;
        c.finish();
        return c;
    }

    // A bell of height `peak` (1 or more), divided by it: 1 at the centre and less elsewhere. The loop only knows losses.
    static SecondOrderCoefficients bump (double centreHz, double sampleRate, double q, double peak) noexcept
    {
        SecondOrderCoefficients c;
        c.g = std::tan (std::numbers::pi * centreHz / sampleRate);
        c.k = 1.0 / q;
        c.low = c.high = 1.0 / peak;
        c.band = c.k;
        c.finish();
        return c;
    }

    // Gain at one frequency.
    double gainAt (double hz, double sampleRate) const noexcept
    {
        const std::complex<double> s { 0.0, -g / std::tan (std::numbers::pi * hz / sampleRate) }; // of one integrator
        return std::abs ((high + s * (band + s * low)) / (1.0 + s * (k + s)));
    }

private:
    void finish() noexcept { scale = 1.0 / (1.0 + g * (g + k)); }
};

class SecondOrderFilter
{
public:
    void reset() noexcept { s1_ = s2_ = 0.0; }

    double process (double x, const SecondOrderCoefficients& c) noexcept
    {
        const double high = (x - (c.g + c.k) * s1_ - s2_) * c.scale;
        const double band = c.g * high + s1_;
        const double low = c.g * band + s2_;
        s1_ = c.g * high + band;
        s2_ = c.g * band + low;
        return c.low * low + c.band * band + c.high * high;
    }

private:
    double s1_ = 0.0, s2_ = 0.0;
};

// Butterworth low-pass of order 2 * Sections, one section after the other. `Even`: see evenLowPass.
template <int Sections, bool Even = false>
struct SteepLowPass
{
    struct Coefficients
    {
        std::array<SecondOrderCoefficients, Sections> sections;

        static Coefficients at (double cutoffHz, double sampleRate) noexcept
        {
            Coefficients c;
            for (int i = 0; i < Sections; ++i) // the most resonant section comes last
            {
                const double angle = std::numbers::pi * (2.0 * (Sections - 1 - i) + 1.0) / (4.0 * Sections);
                const double q = 0.5 / std::sin (angle);
                c.sections[static_cast<std::size_t> (i)] = Even ? SecondOrderCoefficients::evenLowPass (cutoffHz, sampleRate, q)
                                                                : SecondOrderCoefficients::lowPass (cutoffHz, sampleRate, q);
            }
            return c;
        }
    };

    std::array<SecondOrderFilter, Sections> filters;

    void reset() noexcept
    {
        for (auto& f : filters)
            f.reset();
    }

    double process (double x, const Coefficients& c) noexcept
    {
        for (std::size_t i = 0; i < filters.size(); ++i)
            x = filters[i].process (x, c.sections[i]);
        return x;
    }

    // Two channels at once: the same operations, section by section, so that one does not wait for the other.
    static std::array<double, 2> processBoth (SteepLowPass& left, SteepLowPass& right, std::array<double, 2> x, const Coefficients& c) noexcept
    {
        double a = x[0], b = x[1];
        for (std::size_t i = 0; i < left.filters.size(); ++i)
        {
            a = left.filters[i].process (a, c.sections[i]);
            b = right.filters[i].process (b, c.sections[i]);
        }
        return { a, b };
    }
};

// One pole, 6 dB per octave.
struct FirstOrderCoefficients
{
    double gain = 0.0;
    double low = 0.0, high = 1.0;

    static FirstOrderCoefficients highPass (double cutoffHz, double sampleRate) noexcept
    {
        const double g = std::tan (std::numbers::pi * cutoffHz / sampleRate);
        return { g / (1.0 + g), 0.0, 1.0 };
    }

    // Pole of the analogue filter, exact level at 0 Hz and at Nyquist. The cutoff may lie above Nyquist.
    static FirstOrderCoefficients lowPass (double cutoffHz, double sampleRate) noexcept
    {
        const double pole = std::exp (-2.0 * std::numbers::pi * cutoffHz / sampleRate);
        const double ratio = 0.5 * sampleRate / cutoffHz;
        return { 0.5 * (1.0 - pole), 1.0, 1.0 / std::sqrt (1.0 + ratio * ratio) };
    }

    double gainAt (double hz, double sampleRate) const noexcept
    {
        const std::complex<double> s { 0.0, -gain / (1.0 - gain) / std::tan (std::numbers::pi * hz / sampleRate) };
        return std::abs ((high + s * low) / (1.0 + s));
    }
};

class FirstOrderFilter
{
public:
    void reset() noexcept { state_ = 0.0; }

    double process (double x, const FirstOrderCoefficients& c) noexcept
    {
        const double v = (x - state_) * c.gain;
        const double low = v + state_;
        state_ = low + v;
        return c.low * low + c.high * (x - low);
    }

private:
    double state_ = 0.0;
};

} // namespace converse
