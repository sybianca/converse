// SPDX-License-Identifier: AGPL-3.0-only
#include <algorithm>
#include <cmath>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "HeadPath.h"

using converse::HeadPath;

namespace
{
constexpr double kRate = 96000.0;
constexpr int kLag = 96;

HeadPath makePath (double ms, double wobble)
{
    HeadPath path;
    path.prepare (kRate, kLag);
    path.setTimeMs (ms);
    path.setWobble (wobble);
    path.reset();
    return path;
}
} // namespace

TEST_CASE ("A head at rest sits on a whole sample", "[heads]")
{
    auto path = makePath (333.337, 0.0);
    for (int n = 0; n < 1000; ++n)
    {
        path.advance();
        REQUIRE (path.now().to == std::round (0.333337 * kRate));
        REQUIRE (path.now().fade == 1.0);
    }
}

TEST_CASE ("The loop head follows the output head exactly D samples later", "[heads]")
{
    auto path = makePath (200.0, 0.6);
    std::vector<HeadPath::Position> past;
    for (int n = 0; n < 40000; ++n)
    {
        if (n == 5000)
            path.setTimeMs (300.0);
        path.advance();
        past.push_back (path.now());
        if (n >= kLag)
        {
            const auto& expected = past[static_cast<std::size_t> (n - kLag)];
            REQUIRE (path.late().from == expected.from);
            REQUIRE (path.late().to == expected.to);
            REQUIRE (path.late().fade == expected.fade);
        }
    }
}

TEST_CASE ("Wobble stays within 5 ms and a quarter of Time, and bends the pitch by 9 cents at most", "[heads]")
{
    for (const double ms : { 20.0, 375.0, 2000.0 })
    {
        auto path = makePath (ms, 1.0);
        double most = 0.0, speed = 0.0, previous = path.now().to;
        for (int n = 0; n < static_cast<int> (14.0 * kRate); ++n)
        {
            path.advance();
            most = std::max (most, std::abs (path.now().to - ms * kRate / 1000.0));
            speed = std::max (speed, std::abs (path.now().to - previous));
            previous = path.now().to;
        }
        CAPTURE (ms, most, 1200.0 * std::log2 (1.0 + speed));
        CHECK (most <= std::min (0.005, 0.25 * ms / 1000.0) * kRate + 1e-6);
        CHECK (most > 0.99 * std::min (0.005, 0.25 * ms / 1000.0) * kRate);
        CHECK (1200.0 * std::log2 (1.0 + speed) < 9.0);
    }
}

TEST_CASE ("A new Time crossfades over 50 ms, and moves during a fade wait for its end", "[heads]")
{
    auto path = makePath (100.0, 0.0);
    path.setTimeMs (200.0);
    path.advance();
    CHECK (path.now().from == 9600.0);
    CHECK (path.now().to == 19200.0);
    path.setTimeMs (150.0);
    for (int n = 1; n < 4800; ++n)
    {
        path.advance();
        REQUIRE (path.now().to == 19200.0);
    }
    path.advance();
    CHECK (path.now().fade == 1.0);
    path.advance();
    CHECK (path.now().from == 19200.0);
    CHECK (path.now().to == 14400.0);
    CHECK (path.now().fade < 1e-3);
}

TEST_CASE ("Each mode moves its head in its own way, within its bounds", "[heads]")
{
    using converse::Mode;
    struct Limits { Mode mode; double ms, cents; };
    for (const auto& [mode, longestMs, cents] : { Limits { Mode::Bucket, HeadPath::kBucketMs, 31.0 }, Limits { Mode::Tape, HeadPath::kLongestSwingMs, 75.0 },
                                                  Limits { Mode::Digital, HeadPath::kJitterMs, 50.0 }, Limits { Mode::Diffuse, 0.0, 0.0 } })
        for (const double ms : { 20.0, 375.0 })
        {
            auto path = makePath (ms, 1.0);
            path.setMode (mode);
            path.reset();
            double most = 0.0, speed = 0.0, previous = path.now().to;
            for (int n = 0; n < static_cast<int> (20.0 * kRate); ++n)
            {
                path.advance();
                most = std::max (most, std::abs (path.now().to - ms * kRate / 1000.0));
                speed = std::max (speed, std::abs (path.now().to - previous));
                previous = path.now().to;
            }
            CAPTURE (static_cast<int> (mode), ms, most, 1200.0 * std::log2 (1.0 + speed));
            CHECK (most <= std::min (longestMs, 0.25 * ms) * kRate / 1000.0 + 1e-6);
            CHECK (1200.0 * std::log2 (1.0 + speed) <= cents);
        }
}
