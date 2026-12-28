// SPDX-License-Identifier: AGPL-3.0-only
#include "Converter.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <vector>

using converse::Converter;

namespace
{
constexpr int kLength = 256; // host samples, longer than any response

Converter prepared (int factor)
{
    Converter converter;
    converter.prepare (factor);
    return converter;
}

// Internal-rate response of the up direction to a host impulse.
std::vector<double> upResponse()
{
    auto converter = prepared (2);
    std::vector<double> h;
    for (int n = 0; n < kLength; ++n)
    {
        float out[2] {};
        converter.up (n == 0 ? 1.0f : 0.0f, out);
        h.push_back (out[0]);
        h.push_back (out[1]);
    }
    return h;
}

// The down filter seen at the internal rate: h[2n - m] from impulses at internal samples m = 0 and 1.
std::vector<double> downResponse()
{
    std::vector<double> h (2 * kLength, 0.0);
    for (int m = 0; m < 2; ++m)
    {
        auto converter = prepared (2);
        for (int n = 0; n < kLength; ++n)
        {
            const float in[2] { n == 0 && m == 0 ? 1.0f : 0.0f, n == 0 && m == 1 ? 1.0f : 0.0f };
            const float y = converter.down (in);
            if (2 * n - m >= 0)
                h[static_cast<std::size_t> (2 * n - m)] = y;
            else
                REQUIRE (y == 0.0f);
        }
    }
    return h;
}

std::vector<double> roundTripResponse()
{
    auto converter = prepared (2);
    std::vector<double> h;
    for (int n = 0; n < kLength; ++n)
    {
        float internal[2] {};
        converter.up (n == 0 ? 1.0f : 0.0f, internal);
        h.push_back (converter.down (internal));
    }
    return h;
}

double gainAt (const std::vector<double>& h, double cyclesPerSample)
{
    std::complex<double> sum {};
    for (std::size_t n = 0; n < h.size(); ++n)
        sum += h[n] * std::polar (1.0, -2.0 * std::numbers::pi * cyclesPerSample * static_cast<double> (n));
    return std::abs (sum);
}

std::size_t peakIndex (const std::vector<double>& h)
{
    const auto peak = std::max_element (h.begin(), h.end(), [] (double a, double b) { return std::abs (a) < std::abs (b); });
    return static_cast<std::size_t> (peak - h.begin());
}

double sumAbs (const std::vector<double>& h)
{
    double sum = 0.0;
    for (const double v : h)
        sum += std::abs (v);
    return sum;
}

bool symmetricAround (const std::vector<double>& h, std::size_t centre, double tolerance)
{
    for (std::size_t k = 1; k < h.size() - centre; ++k)
    {
        const double before = k <= centre ? h[centre - k] : 0.0;
        if (std::abs (before - h[centre + k]) > tolerance)
            return false;
    }
    return true;
}
} // namespace

TEST_CASE ("oversampling factor follows the host rate", "[converter]")
{
    STATIC_REQUIRE (Converter::factorFor (44100.0) == 2);
    STATIC_REQUIRE (Converter::factorFor (48000.0) == 2);
    STATIC_REQUIRE (Converter::factorFor (79999.0) == 2);
    STATIC_REQUIRE (Converter::factorFor (80000.0) == 1);
    STATIC_REQUIRE (Converter::factorFor (192000.0) == 1);

    const auto two = prepared (2);
    CHECK (two.factor() == 2);
    CHECK (two.upLatency() == 24);
    CHECK (two.roundTripLatency() == 48);
    const auto one = prepared (1);
    CHECK (one.factor() == 1);
    CHECK (one.upLatency() == 0);
    CHECK (one.roundTripLatency() == 0);
}

TEST_CASE ("latency: up peaks at internal 48, round trip at host 48, both symmetric", "[converter]")
{
    const auto up = upResponse();
    CHECK (peakIndex (up) == 48);
    CHECK (symmetricAround (up, 48, 0.0));

    const auto down = downResponse();
    CHECK (peakIndex (down) == 48);
    CHECK (symmetricAround (down, 48, 0.0));

    const auto round = roundTripResponse();
    CHECK (peakIndex (round) == 48);
    CHECK (symmetricAround (round, 48, 1.0e-7));
}

TEST_CASE ("round-trip pass-band up to 0.4 of the host rate", "[converter]")
{
    const auto h = roundTripResponse();
    double worstDb = 0.0;
    constexpr int kPoints = 2000;
    for (int i = 0; i <= kPoints; ++i)
        worstDb = std::max (worstDb, std::abs (20.0 * std::log10 (gainAt (h, 0.4 * i / kPoints))));
    std::printf ("round-trip ripple, 0 to 0.4 fs: %.3g dB\n", worstDb);
    CHECK (worstDb <= 0.0015); // measured 0.00145
}

TEST_CASE ("image and alias rejection from 0.55 of the host rate", "[converter]")
{
    const auto up = upResponse();
    const auto down = downResponse();
    double image = 0.0, alias = 0.0;
    constexpr int kPoints = 4000;
    constexpr double kFrom = 0.55 / 2.0; // cycles per internal sample
    for (int i = 0; i <= kPoints; ++i)
    {
        const double f = kFrom + (0.5 - kFrom) * i / kPoints;
        image = std::max (image, gainAt (up, f) / gainAt (up, 0.0));
        alias = std::max (alias, gainAt (down, f) / gainAt (down, 0.0));
    }
    const double imageDb = -20.0 * std::log10 (image), aliasDb = -20.0 * std::log10 (alias);
    std::printf ("image rejection: %.2f dB, alias rejection: %.2f dB\n", imageDb, aliasDb);
    CHECK (imageDb >= 81.0); // measured 81.55
    CHECK (aliasDb >= 81.0);
}

TEST_CASE ("sum of absolute taps bounds the overshoot", "[converter]")
{
    const auto up = upResponse();
    double even = 0.0, odd = 0.0;
    for (std::size_t n = 0; n < up.size(); n += 2)
    {
        even += std::abs (up[n]);
        odd += std::abs (up[n + 1]);
    }
    const double down = sumAbs (downResponse());
    std::printf ("sum of |taps|: down %.6f, up even phase %.6f, up odd phase %.6f\n", down, even, odd);
    CHECK (down <= 1.842); // measured 1.841425
    CHECK (even == 1.0);
    CHECK (odd <= 2.683); // measured 2.682850
}

TEST_CASE ("factor 1 is a bit-exact pass-through", "[converter]")
{
    auto converter = prepared (1);
    for (const float x : { 0.0f, -0.0f, 1.0f, -0.3f, 1.0e-40f, 123456.75f })
    {
        float out[2] {}; // gcc cannot tell that factor 1 never touches the second
        converter.up (x, out);
        CHECK (out[0] == x);
        CHECK (std::signbit (out[0]) == std::signbit (x));
        CHECK (converter.down (out) == x);
    }
}

TEST_CASE ("reset gives identical output", "[converter]")
{
    auto converter = prepared (2);
    const auto run = [&converter]
    {
        std::vector<float> out;
        for (int n = 0; n < kLength; ++n)
        {
            float internal[2] {};
            converter.up (static_cast<float> ((n * 37 % 101) - 50) / 50.0f, internal);
            out.push_back (internal[0]);
            out.push_back (internal[1]);
            out.push_back (converter.down (internal));
        }
        return out;
    };
    const auto first = run();
    converter.reset();
    CHECK (run() == first);
}
