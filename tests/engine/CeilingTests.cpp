// SPDX-License-Identifier: AGPL-3.0-only
#include "Ceiling.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <vector>

using namespace converse;

namespace
{
struct Curve
{
    float knee, ceiling;
};
constexpr Curve kCurves[] { { kLineKnee, kLineCeiling }, { kGuardKnee, kGuardCeiling } };

std::vector<double> impulseResponse (double sampleRate, double cornerHz)
{
    DcBlocker blocker;
    blocker.prepare (sampleRate, cornerHz);
    std::vector<double> h { blocker.process (1.0) };
    for (;;)
    {
        const double y = blocker.process (0.0);
        if (y == 0.0)
            return h;
        h.push_back (y);
    }
}

double gainAt (const std::vector<double>& h, double cyclesPerSample)
{
    const auto step = std::polar (1.0, -2.0 * std::numbers::pi * cyclesPerSample);
    std::complex<double> phase { 1.0, 0.0 }, sum {};
    for (const double v : h)
    {
        sum += v * phase;
        phase *= step;
    }
    return std::abs (sum);
}
} // namespace

TEST_CASE ("soft clip is the identity up to the knee", "[ceiling]")
{
    for (const auto c : kCurves)
    {
        for (int i = -1000; i <= 1000; ++i)
        {
            const float x = c.knee * static_cast<float> (i) / 1000.0f;
            REQUIRE (softClip (x, c.knee, c.ceiling) == x);
        }
    }
}

TEST_CASE ("soft clip is odd, monotone, of slope at most 1 and concave", "[ceiling]")
{
    constexpr float kStep = 1.0f / 1024.0f; // exact in float
    for (const auto c : kCurves)
    {
        float previous = softClip (0.0f, c.knee, c.ceiling);
        for (int i = 1; i <= 8 * 1024; ++i)
        {
            const float x = static_cast<float> (i) * kStep;
            const float y = softClip (x, c.knee, c.ceiling);
            const float rounding = 2.0f * std::numeric_limits<float>::epsilon() * c.ceiling;
            REQUIRE (softClip (-x, c.knee, c.ceiling) == -y);
            REQUIRE (y >= previous);
            REQUIRE (y - previous <= kStep + rounding);
            REQUIRE (y <= c.ceiling);
            previous = y;
        }

        // Concavity on the positive side, at a step wide enough to stay clear of float rounding.
        constexpr float kWide = 1.0f / 16.0f;
        for (int i = 1; i < 64; ++i)
        {
            const float x = static_cast<float> (i) * kWide;
            const float second = softClip (x + kWide, c.knee, c.ceiling) - 2.0f * softClip (x, c.knee, c.ceiling)
                                 + softClip (x - kWide, c.knee, c.ceiling);
            REQUIRE (second <= 4.0f * std::numeric_limits<float>::epsilon() * c.ceiling);
        }
    }
}

TEST_CASE ("soft clip never passes its ceiling", "[ceiling]")
{
    for (const auto c : kCurves)
        for (const float x : { 10.0f, 1.0e3f, 1.0e6f, 1.0e30f, std::numeric_limits<float>::infinity() })
        {
            CHECK (softClip (x, c.knee, c.ceiling) <= c.ceiling);
            CHECK (softClip (-x, c.knee, c.ceiling) >= -c.ceiling);
        }
}

TEST_CASE ("DC blocker never amplifies and is 3 dB down at its corner", "[ceiling]")
{
    constexpr double kCornerHz = 5.0;
    for (const double sampleRate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 384000.0 })
    {
        CAPTURE (sampleRate);
        const auto h = impulseResponse (sampleRate, kCornerHz);
        double peak = std::max (gainAt (h, 0.5), gainAt (h, 0.0));
        // Logarithmic sweep from 0.1 Hz to Nyquist.
        constexpr int kPoints = 60;
        for (int i = 0; i < kPoints; ++i)
        {
            const double hz = 0.1 * std::pow (0.5 * sampleRate / 0.1, static_cast<double> (i) / kPoints);
            peak = std::max (peak, gainAt (h, hz / sampleRate));
        }
        CHECK (peak <= 1.0 + 1.0e-9);
        CHECK (gainAt (h, 0.5) == Catch::Approx (1.0).margin (1.0e-9));
        const double cornerDb = 20.0 * std::log10 (gainAt (h, kCornerHz / sampleRate));
        CHECK (std::abs (cornerDb - 20.0 * std::log10 (std::numbers::sqrt2 / 2.0)) <= 0.05);
    }
}

TEST_CASE ("DC blocker removes a constant and reaches exact zero", "[ceiling]")
{
    for (const double sampleRate : { 44100.0, 192000.0, 384000.0 })
    {
        CAPTURE (sampleRate);
        DcBlocker blocker;
        blocker.prepare (sampleRate, 5.0);
        const int seconds3 = static_cast<int> (3.0 * sampleRate);
        float y = 0.0f;
        for (int i = 0; i < seconds3; ++i)
            y = blocker.process (1.0f);
        CHECK (y == 0.0f);

        // Silence after signal: exact zero, and never a denormal on the way.
        blocker.process (-0.7f);
        bool denormal = false;
        for (int i = 0; i < seconds3; ++i)
        {
            y = blocker.process (0.0f);
            denormal = denormal || std::fpclassify (y) == FP_SUBNORMAL;
        }
        CHECK (y == 0.0f);
        CHECK_FALSE (denormal);
    }
}
