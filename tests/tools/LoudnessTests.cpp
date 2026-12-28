// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Loudness.h"

using namespace converse::tools;

namespace
{

// Sine whose peak level follows a list of { dBFS, seconds } segments, the same in every channel.
AudioBuffer sine (double sampleRate, double hz, std::size_t channels,
                  const std::vector<std::pair<double, double>>& segments)
{
    std::vector<float> samples;
    for (const auto& [db, seconds] : segments)
    {
        const double amplitude = std::pow (10.0, db / 20.0);
        const auto count = static_cast<std::size_t> (std::llround (seconds * sampleRate));
        for (std::size_t i = 0; i < count; ++i)
        {
            const double t = static_cast<double> (samples.size()) / sampleRate;
            samples.push_back (static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * hz * t)));
        }
    }
    return { sampleRate, std::vector<std::vector<float>> (channels, samples) };
}

AudioBuffer scaled (AudioBuffer audio, double gain)
{
    for (auto& channel : audio.channels)
        for (float& x : channel)
            x = static_cast<float> (static_cast<double> (x) * gain);
    return audio;
}

double db (double linear) { return 20.0 * std::log10 (linear); }

} // namespace

TEST_CASE ("997 Hz sine at 0 dBFS in one channel reads -3.01 LUFS at any rate")
{
    const double rate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const double lufs = integratedLufs (sine (rate, 997.0, 1, { { 0.0, 5.0 } }));
    INFO ("rate " << rate << ", measured " << lufs);
    CHECK (std::abs (lufs - (-3.01)) <= 0.05);
}

TEST_CASE ("stereo 1 kHz sine at -23 dBFS reads -23 LUFS")
{
    const double rate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const double lufs = integratedLufs (sine (rate, 1000.0, 2, { { -23.0, 20.0 } }));
    INFO ("rate " << rate << ", measured " << lufs);
    CHECK (std::abs (lufs - (-23.0)) <= 0.1);
}

TEST_CASE ("gating, after EBU Tech 3341 cases 3, 4 and 5")
{
    const auto segments = GENERATE (
        std::vector<std::pair<double, double>> { { -36, 10 }, { -23, 60 }, { -36, 10 } },
        std::vector<std::pair<double, double>> { { -72, 10 }, { -36, 10 }, { -23, 60 }, { -36, 10 }, { -72, 10 } },
        std::vector<std::pair<double, double>> { { -26, 20 }, { -20, 20.1 }, { -26, 20 } });
    const double lufs = integratedLufs (sine (48000.0, 1000.0, 2, segments));
    INFO (segments.size() << " segments, measured " << lufs);
    CHECK (std::abs (lufs - (-23.0)) <= 0.1);
}

TEST_CASE ("silence, emptiness and material below the absolute gate have no loudness")
{
    CHECK (integratedLufs ({ 48000.0, { std::vector<float> (48000, 0.0f) } }) == kSilenceLufs);
    CHECK (integratedLufs ({ 48000.0, {} }) == kSilenceLufs);
    CHECK (integratedLufs (sine (48000.0, 1000.0, 1, { { -80.0, 2.0 } })) == kSilenceLufs);
}

TEST_CASE ("material shorter than one block is zero-padded to 400 ms")
{
    // 100 ms of sound in a 400 ms block: a quarter of the energy, -6.02 dB.
    const double lufs = integratedLufs (sine (48000.0, 997.0, 1, { { 0.0, 0.1 } }));
    INFO ("measured " << lufs);
    CHECK (std::abs (lufs - (-9.03)) <= 0.1);
}

TEST_CASE ("loudness follows the gain")
{
    const auto audio = sine (48000.0, 440.0, 2, { { -20.0, 3.0 } });
    const double reference = integratedLufs (audio);
    for (const double gainDb : { -20.0, -6.0, 6.0, 12.0 })
        CHECK (std::abs (integratedLufs (scaled (audio, std::pow (10.0, gainDb / 20.0))) - reference - gainDb)
               < 0.001);
}

TEST_CASE ("sample peak is the largest magnitude of any channel")
{
    CHECK (samplePeak ({ 48000.0, { { 0.1f, -0.2f }, { -0.75f, 0.5f } } }) == 0.75);
}

TEST_CASE ("unsupported material is refused")
{
    CHECK_THROWS_AS (integratedLufs (sine (48000.0, 1000.0, 3, { { -20.0, 1.0 } })), std::invalid_argument);
    CHECK_THROWS_AS (integratedLufs ({ 48000.0, { { 0.0f, std::nanf ("") } } }), std::invalid_argument);
}

TEST_CASE ("matching reaches the target and leaves silence alone")
{
    const auto quiet = sine (48000.0, 997.0, 1, { { -40.0, 3.0 } });
    const auto loud = sine (44100.0, 300.0, 2, { { -6.0, 3.0 } });
    // Part of this one sits just below the absolute gate and comes above it once amplified.
    const auto gated = sine (48000.0, 1000.0, 1, { { -50.0, 3.0 }, { -68.0, 3.0 } });
    const AudioBuffer silent { 48000.0, { std::vector<float> (48000, 0.0f) } };

    const Match match = matchLoudness ({ &quiet, &loud, &silent, &gated }, -20.0, -1.0);
    REQUIRE (match.gains.size() == 4);
    CHECK (std::abs (match.lufs - (-20.0)) < 0.001);
    CHECK (match.gains[2] == 1.0);
    CHECK (std::abs (integratedLufs (scaled (quiet, match.gains[0])) - (-20.0)) <= 0.05);
    CHECK (std::abs (integratedLufs (scaled (loud, match.gains[1])) - (-20.0)) <= 0.05);
    CHECK (std::abs (integratedLufs (scaled (gated, match.gains[3])) - (-20.0)) <= 0.05);
}

TEST_CASE ("a peak above the ceiling lowers the whole group")
{
    const auto steady = sine (48000.0, 997.0, 1, { { -12.0, 5.0 } });
    auto spiky = sine (48000.0, 997.0, 1, { { -30.0, 5.0 } });
    spiky.channels[0][1000] = 0.9f;

    const Match match = matchLoudness ({ &steady, &spiky }, -20.0, -1.0);
    CHECK (match.lufs < -25.0);

    const auto a = scaled (steady, match.gains[0]);
    const auto b = scaled (spiky, match.gains[1]);
    CHECK (std::abs (integratedLufs (a) - match.lufs) <= 0.05);
    CHECK (std::abs (integratedLufs (b) - match.lufs) <= 0.05);
    CHECK (db (samplePeak (b)) <= -1.0 + 1.0e-5);
    CHECK (db (samplePeak (b)) >= -1.0 - 0.01); // no lower than needed
    CHECK (db (samplePeak (a)) <= -1.0);
}

TEST_CASE ("an all-silent group stays as it is")
{
    const AudioBuffer silent { 48000.0, { std::vector<float> (48000, 0.0f) } };
    const Match match = matchLoudness ({ &silent }, -20.0, -1.0);
    CHECK (match.lufs == kSilenceLufs);
    CHECK (match.gains == std::vector<double> { 1.0 });
}
