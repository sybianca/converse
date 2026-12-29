// SPDX-License-Identifier: AGPL-3.0-only
// R01: the dry sound comes out untouched and on time.
#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Engine.h"
#include "RenderCore.h"

using namespace converse;
using params::Id;

namespace
{
constexpr std::array kRates { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

std::vector<float> noise (std::size_t n, std::uint32_t seed)
{
    std::vector<float> x (n);
    for (auto& v : x)
    {
        seed = seed * 1664525u + 1013904223u;
        v = static_cast<float> (static_cast<std::int32_t> (seed)) / 2147483648.0f;
    }
    // Values that arithmetic would betray: both zeros, a denormal, and a level far above 0 dBFS.
    x[10] = -0.0f;
    x[11] = 0.0f;
    x[12] = std::numeric_limits<float>::denorm_min();
    x[13] = 8.5f;
    return x;
}

std::size_t differences (const std::vector<float>& a, const std::vector<float>& b)
{
    std::size_t count = a.size() == b.size() ? 0 : 1;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i)
        count += std::bit_cast<std::uint32_t> (a[i]) != std::bit_cast<std::uint32_t> (b[i]) ? 1u : 0u;
    return count;
}
} // namespace

TEST_CASE ("R01 Mix 0 % gives back the input bit for bit, in every mode, at every rate", "[R01]")
{
    for (const double rate : kRates)
        for (int mode = 0; mode < 5; ++mode)
        {
            const tools::AudioBuffer input { rate, { noise (48000, 1), noise (48000, 2) } };
            const auto output = tools::render (input, { { { Id::Mode, mode }, { Id::Mix, 0.0 }, { Id::Feedback, 125.0 }, { Id::Drive, 100.0 } } });
            CAPTURE (rate, mode);
            CHECK (differences (input.channels[0], output.channels[0]) == 0);
            CHECK (differences (input.channels[1], output.channels[1]) == 0);
        }
    STATIC_CHECK (Engine::latencySamples() == 0);
}

TEST_CASE ("R01 Bypass gives back the input bit for bit, once its 20 ms ramp is over", "[R01]")
{
    for (const double rate : kRates)
    {
        const auto input = noise (48000, 3);
        auto output = input;
        Engine engine;
        engine.setParameter (Id::Mix, 100.0);
        engine.setParameter (Id::Output, -6.0);
        engine.prepare (rate, 128);
        float* const channel = output.data();
        { const tools::AudioThread audio; engine.process (&channel, 1, &channel, 1, 24000); }
        engine.setParameter (Id::Bypass, 1.0);
        float* const rest = output.data() + 24000;
        { const tools::AudioThread audio; engine.process (&rest, 1, &rest, 1, 24000); }

        const auto settled = static_cast<std::ptrdiff_t> (24000 + 0.020 * rate + 1);
        CAPTURE (rate);
        CHECK (differences (input, output) > 20000);
        CHECK (differences ({ input.begin() + settled, input.end() }, { output.begin() + settled, output.end() }) == 0);
    }
}

TEST_CASE ("A non-finite input never reaches the output", "[engine]")
{
    std::vector<float> x (256, 0.25f);
    x[5] = std::numeric_limits<float>::quiet_NaN();
    x[6] = std::numeric_limits<float>::infinity();
    for (const double mix : { 0.0, 50.0, 100.0 })
    {
        const auto y = tools::render ({ 48000.0, { x } }, { { { Id::Mix, mix } } });
        for (const float v : y.channels[0])
            REQUIRE (std::isfinite (v));
    }
}

TEST_CASE ("A mono input feeds both outputs", "[engine]")
{
    const auto input = noise (512, 4);
    std::vector<float> left (512), right (512);
    Engine engine;
    engine.setParameter (Id::Mix, 0.0);
    engine.prepare (48000.0, 512);
    const float* const in = input.data();
    const std::array<float*, 2> out { left.data(), right.data() };
    { const tools::AudioThread audio; engine.process (&in, 1, out.data(), 2, 512); }
    CHECK (differences (input, left) == 0);
    CHECK (differences (input, right) == 0);
}

TEST_CASE ("The resampler keeps a sine in place", "[tools]")
{
    tools::AudioBuffer input { 48000.0, { std::vector<float> (24000) } };
    for (std::size_t n = 0; n < 24000; ++n)
        input.channels[0][n] = static_cast<float> (0.5 * std::sin (2.0 * 3.14159265358979 * 1000.0 * static_cast<double> (n) / 48000.0));
    for (const double rate : { 44100.0, 192000.0 })
    {
        const auto output = tools::resample (input, rate);
        double worst = 0.0;
        for (std::size_t n = output.frames() / 4; n < output.frames() / 2; ++n)
            worst = std::max (worst, std::abs (static_cast<double> (output.channels[0][n]) - 0.5 * std::sin (2.0 * 3.14159265358979 * 1000.0 * static_cast<double> (n) / rate)));
        CAPTURE (rate, worst);
        CHECK (worst < 1e-4);
    }
}
