// SPDX-License-Identifier: AGPL-3.0-only
// The filters of the echo loop. Two rules drive them: no gain above 1 at any frequency, since they apply at
// every pass, and the same curve at every sample rate. Hence coefficients matched to the analogue response
// instead of the plain bilinear transform, which would darken the highs near Nyquist (docs/adr/0002).
#pragma once

#include <algorithm>
#include <cmath>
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

    // Butterworth, 12 dB per octave. Poles of the analogue filter, and zeros that give the exact level at 0 Hz
    // and at the cutoff (M. Vicanek, "Matched Second Order Digital Filters", 2016).
    static SecondOrderCoefficients lowPass (double cutoffHz, double sampleRate) noexcept
    {
        const double w = 2.0 * std::numbers::pi * cutoffHz / sampleRate;
        const double decay = std::exp (-w / std::numbers::sqrt2);
        const double a1 = -2.0 * decay * std::cos (w / std::numbers::sqrt2);
        const double a2 = decay * decay;

        const double atDc = 1.0 + a1 + a2, atNyquist = 1.0 - a1 + a2;
        const double s = std::sin (0.5 * w), p1 = s * s, p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
        const double powerAtCutoff = 0.5 * (atDc * atDc * p0 + atNyquist * atNyquist * p1 - 4.0 * a2 * p2);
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
