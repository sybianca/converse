// SPDX-License-Identifier: AGPL-3.0-only
#include "Interpolation.h"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <type_traits>
#include <vector>

namespace
{
    using Four = std::integral_constant<int, 4>;
    using Six = std::integral_constant<int, 6>;
    using Eight = std::integral_constant<int, 8>;

    constexpr int kFractionSteps = 256;

    template <int Points>
    std::array<double, Points> weightsAt (double fraction)
    {
        std::array<double, Points> w {};
        converse::lagrangeWeights<Points> (fraction, w);
        return w;
    }

    // Reads the history exactly as the documented convention says.
    template <int Points>
    double readDelayed (const std::vector<double>& x, int n, int delay, double fraction)
    {
        const auto w = weightsAt<Points> (fraction);
        double sum = 0.0;

        for (int k = 0; k < Points; ++k)
            sum += w[static_cast<std::size_t> (k)] * x[static_cast<std::size_t> (n - (delay - (Points / 2 - 1) + k))];

        return sum;
    }
}

TEMPLATE_TEST_CASE ("fraction zero is an exact integer delay", "[interpolation]", Four, Six, Eight)
{
    constexpr int points = TestType::value;
    const auto w = weightsAt<points> (0.0);

    for (int k = 0; k < points; ++k)
        CHECK (w[static_cast<std::size_t> (k)] == (k == points / 2 - 1 ? 1.0 : 0.0));
}

TEMPLATE_TEST_CASE ("weights sum to one and are mirror symmetric", "[interpolation]", Four, Six, Eight)
{
    constexpr int points = TestType::value;
    double worstSum = 0.0;
    double worstSymmetry = 0.0;

    for (int step = 0; step <= kFractionSteps; ++step)
    {
        const double f = static_cast<double> (step) / kFractionSteps;
        const auto w = weightsAt<points> (f);
        const auto mirrored = weightsAt<points> (1.0 - f);
        double sum = 0.0;

        for (std::size_t k = 0; k < w.size(); ++k)
        {
            sum += w[k];
            worstSymmetry = std::max (worstSymmetry, std::abs (w[k] - mirrored[w.size() - 1 - k]));
        }

        worstSum = std::max (worstSum, std::abs (sum - 1.0));
    }

    CHECK (worstSum < 1.0e-14);
    CHECK (worstSymmetry < 1.0e-14);
}

TEMPLATE_TEST_CASE ("polynomials up to degree points minus one are exact", "[interpolation]", Four, Six, Eight)
{
    constexpr int points = TestType::value;
    double worst = 0.0;

    for (int degree = 0; degree < points; ++degree)
    {
        for (int step = 0; step < kFractionSteps; ++step)
        {
            const double f = static_cast<double> (step) / kFractionSteps;
            const auto w = weightsAt<points> (f);
            double value = 0.0;

            // Nodes and target expressed relative to the integer delay.
            for (int k = 0; k < points; ++k)
                value += w[static_cast<std::size_t> (k)] * std::pow (static_cast<double> (k - (points / 2 - 1)), degree);

            const double expected = std::pow (f, degree);
            const double scale = std::pow (static_cast<double> (points / 2), degree);
            worst = std::max (worst, std::abs (value - expected) / scale);
        }
    }

    CHECK (worst < 1.0e-14);
}

TEMPLATE_TEST_CASE ("gain never exceeds one", "[interpolation]", Four, Six, Eight)
{
    constexpr int points = TestType::value;
    constexpr int kFrequencySteps = 4096; // 0 to Nyquist inclusive
    double maxGain = 0.0;

    for (int step = 0; step <= kFractionSteps; ++step)
    {
        const auto w = weightsAt<points> (static_cast<double> (step) / kFractionSteps);

        for (int bin = 0; bin <= kFrequencySteps; ++bin)
        {
            const double omega = std::numbers::pi * bin / kFrequencySteps;
            const auto z = std::polar (1.0, -omega);
            std::complex<double> power = 1.0;
            std::complex<double> response = 0.0;

            for (double weight : w)
            {
                response += weight * power;
                power *= z;
            }

            maxGain = std::max (maxGain, std::abs (response));
        }
    }

    CHECK (maxGain <= 1.0 + 1.0e-12);
}

TEMPLATE_TEST_CASE ("a larger fraction reads further into the past", "[interpolation]", Four, Six, Eight)
{
    constexpr int points = TestType::value;
    constexpr int kLength = 512;
    constexpr int kDelay = 37;
    constexpr double kFraction = 0.3;
    constexpr double kOmega = 0.05; // rad per sample, low enough for every order

    std::vector<double> ramp (kLength);
    std::vector<double> sine (kLength);

    for (int n = 0; n < kLength; ++n)
    {
        ramp[static_cast<std::size_t> (n)] = static_cast<double> (n);
        sine[static_cast<std::size_t> (n)] = std::sin (kOmega * n);
    }

    double worstRamp = 0.0;
    double worstSine = 0.0;

    for (int n = 100; n < kLength; ++n)
    {
        const double past = n - (kDelay + kFraction);
        worstRamp = std::max (worstRamp, std::abs (readDelayed<points> (ramp, n, kDelay, kFraction) - past));
        worstSine = std::max (worstSine, std::abs (readDelayed<points> (sine, n, kDelay, kFraction) - std::sin (kOmega * past)));
    }

    CHECK (worstRamp < 1.0e-11);
    CHECK (worstSine < 3.0e-7); // 4-point truncation error at this frequency is about 1.5e-7
}
