// SPDX-License-Identifier: AGPL-3.0-only
// The filters of the loop apply at every pass: no gain above 1, and one curve for every sample rate.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "LoopFilters.h"

using namespace converse;

namespace
{
constexpr std::array kInternalRates { 88200.0, 96000.0, 176400.0, 192000.0 };

template <typename Filter, typename Shape>
std::vector<double> impulseResponse (const Shape& shape, int length)
{
    Filter filter;
    std::vector<double> h;
    for (int n = 0; n < length; ++n)
        h.push_back (filter.process (n == 0 ? 1.0 : 0.0, shape));
    return h;
}

double gainAt (const std::vector<double>& h, double hz, double rate)
{
    const auto turn = std::polar (1.0, -2.0 * std::numbers::pi * hz / rate);
    std::complex<double> phase = 1.0, sum = 0.0;
    for (const double v : h)
    {
        sum += v * phase;
        phase *= turn;
    }
    return std::abs (sum);
}

double decibels (double gain) { return 20.0 * std::log10 (gain); }

template <typename Filter, typename Shape>
double highestGain (const Shape& shape, double rate, int length)
{
    const auto h = impulseResponse<Filter> (shape, length);
    double most = 0.0;
    for (int i = 0; i <= 400; ++i)
        most = std::max (most, gainAt (h, rate / 2.0 * std::pow (1e-4, 1.0 - i / 400.0), rate));
    return most;
}
} // namespace

TEST_CASE ("No filter of the loop ever amplifies", "[filters]")
{
    double most = 0.0;
    for (const double rate : kInternalRates)
    {
        for (const double hz : { 1000.0, 1500.0, 3000.0, 6000.0, 10000.0, 14000.0, 19500.0 })
            most = std::max (most, highestGain<SecondOrderFilter> (SecondOrderCoefficients::lowPass (hz, rate), rate, 4000));
        for (const double hz : { 200.0, 500.0, 1000.0 })
            most = std::max (most, highestGain<SecondOrderFilter> (SecondOrderCoefficients::highPass (hz, rate), rate, 12000));
        for (const double hz : { 4500.0, 10000.0, 20000.0, 40000.0 })
            most = std::max (most, highestGain<FirstOrderFilter> (FirstOrderCoefficients::lowPass (hz, rate), rate, 2000));
        for (const double hz : { 100.0, 220.0 })
            most = std::max (most, highestGain<FirstOrderFilter> (FirstOrderCoefficients::highPass (hz, rate), rate, 12000));
    }
    CAPTURE (most);
    CHECK (most <= 1.0 + 1e-9);
}

TEST_CASE ("The cuts are Butterworth curves, 3 dB down at their setting, at every rate", "[filters]")
{
    double worst = 0.0;
    for (const double rate : kInternalRates)
    {
        for (const double cut : { 1000.0, 5000.0, 10000.0 })
        {
            const auto h = impulseResponse<SecondOrderFilter> (SecondOrderCoefficients::lowPass (cut, rate), 4000);
            CHECK (std::abs (decibels (gainAt (h, cut, rate)) + 3.0103) < 0.01);
            for (const double hz : { 50.0, 1000.0, 2500.0, 5000.0, 8000.0, 10000.0 })
                worst = std::max (worst, std::abs (decibels (gainAt (h, hz, rate)) + 10.0 * std::log10 (1.0 + std::pow (hz / cut, 4.0))));
        }
        for (const double cut : { 100.0, 1000.0 })
        {
            const auto h = impulseResponse<SecondOrderFilter> (SecondOrderCoefficients::highPass (cut, rate), 30000);
            CHECK (std::abs (decibels (gainAt (h, cut, rate)) + 3.0103) < 0.01);
            for (const double hz : { 50.0, 200.0, 1000.0, 5000.0, 10000.0 })
                worst = std::max (worst, std::abs (decibels (gainAt (h, hz, rate)) + 10.0 * std::log10 (1.0 + std::pow (cut / hz, 4.0))));
        }
    }
    // Per pass, against the analogue curve, up to 10 kHz: R11 allows 1 dB after five of them.
    CAPTURE (worst);
    CHECK (worst < 0.2);
}

TEST_CASE ("Wear follows the same one-pole curves at every rate", "[filters]")
{
    double worst = 0.0;
    for (const double rate : kInternalRates)
        for (const double cut : { 4500.0, 9000.0, 40000.0 })
        {
            const auto h = impulseResponse<FirstOrderFilter> (FirstOrderCoefficients::lowPass (cut, rate), 2000);
            for (const double hz : { 50.0, 1000.0, 4500.0, 10000.0 })
                worst = std::max (worst, std::abs (decibels (gainAt (h, hz, rate)) + 10.0 * std::log10 (1.0 + std::pow (hz / cut, 2.0))));
        }
    CAPTURE (worst);
    CHECK (worst < 0.2);
}
