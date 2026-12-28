// SPDX-License-Identifier: AGPL-3.0-only
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include "Sources.h"

using namespace converse::tools;

namespace
{

constexpr double kPeak = 0.501187;
constexpr std::array<Source, 5> kSources { Source::Phrase, Source::Snare, Source::Drums, Source::Pad,
                                           Source::Pluck };
constexpr std::array<const char*, 5> kNames { "phrase", "snare", "drums", "pad", "pluck" };

AudioBuffer atDefaultLength (Source source, double rate)
{
    return makeSource (source, rate, defaultSeconds (source));
}

float peakOf (const AudioBuffer& buffer)
{
    float peak = 0.0f;
    for (const auto& channel : buffer.channels)
        for (const auto v : channel)
            peak = std::max (peak, std::abs (v));
    return peak;
}

// Residual of high against low, in dB relative to low, without any gain compensation.
double residualDb (const AudioBuffer& low, const AudioBuffer& high, std::size_t lowStep, std::size_t highStep)
{
    double error = 0.0, reference = 0.0;
    for (std::size_t c = 0; c < low.channels.size(); ++c)
    {
        for (std::size_t i = 0; i * lowStep < low.frames() && i * highStep < high.frames(); ++i)
        {
            const double a = low.channels[c][i * lowStep];
            const double d = a - high.channels[c][i * highStep];
            error += d * d;
            reference += a * a;
        }
    }
    return 10.0 * std::log10 ((error + 1.0e-30) / reference);
}

void fft (std::vector<std::complex<double>>& data)
{
    const auto size = data.size();
    for (std::size_t i = 1, j = 0; i < size; ++i)
    {
        auto bit = size >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (data[i], data[j]);
    }

    for (std::size_t length = 2; length <= size; length <<= 1)
    {
        for (std::size_t k = 0; k < length / 2; ++k)
        {
            const auto twiddle = std::polar (1.0, -2.0 * std::numbers::pi * static_cast<double> (k)
                                                      / static_cast<double> (length));
            for (std::size_t i = k; i < size; i += length)
            {
                const auto odd = data[i + length / 2] * twiddle;
                data[i + length / 2] = data[i] - odd;
                data[i] += odd;
            }
        }
    }
}

double energyAboveDb (const AudioBuffer& buffer, double cutoffHz)
{
    double above = 0.0, total = 0.0;
    for (const auto& channel : buffer.channels)
    {
        std::size_t size = 1;
        while (size < channel.size())
            size <<= 1;

        // Every source starts and ends at zero, so no analysis window is needed.
        std::vector<std::complex<double>> data (size);
        std::copy (channel.begin(), channel.end(), data.begin());
        fft (data);

        for (std::size_t i = 0; i <= size / 2; ++i)
        {
            const auto power = std::norm (data[i]);
            total += power;
            if (static_cast<double> (i) * buffer.sampleRate / static_cast<double> (size) > cutoffHz)
                above += power;
        }
    }
    return 10.0 * std::log10 (above / total);
}

} // namespace

TEST_CASE ("source names and default lengths")
{
    for (std::size_t i = 0; i < kSources.size(); ++i)
        CHECK (sourceFromName (kNames[i]) == kSources[i]);
    CHECK_FALSE (sourceFromName ("Phrase").has_value());
    CHECK_FALSE (sourceFromName ("").has_value());
    CHECK (defaultSeconds (Source::Phrase) == 8.0);
    CHECK (defaultSeconds (Source::Snare) == 2.0);
    CHECK (defaultSeconds (Source::Drums) == 8.0);
    CHECK (defaultSeconds (Source::Pad) == 10.0);
    CHECK (defaultSeconds (Source::Pluck) == 8.0);
}

TEST_CASE ("sources reject invalid rates and durations")
{
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    for (const auto rate : { 7999.0, 384001.0, 0.0, nan })
        CHECK_THROWS_AS (makeSource (Source::Snare, rate, 1.0), std::invalid_argument);
    for (const auto seconds : { 0.0, -1.0, 600.5, nan })
        CHECK_THROWS_AS (makeSource (Source::Snare, 48000.0, seconds), std::invalid_argument);
    CHECK_NOTHROW (makeSource (Source::Snare, 8000.0, 0.05));
}

TEST_CASE ("sources are reproducible bit for bit")
{
    const auto source = GENERATE (from_range (kSources));
    const auto a = atDefaultLength (source, 44100.0);
    const auto b = atDefaultLength (source, 44100.0);
    CHECK (a.channels == b.channels);
}

TEST_CASE ("sources are stereo, finite, peak at -6 dBFS and end at zero")
{
    const auto source = GENERATE (from_range (kSources));
    const auto rate = GENERATE (44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0);
    const auto buffer = atDefaultLength (source, rate);

    REQUIRE (buffer.channels.size() == 2);
    REQUIRE (buffer.sampleRate == rate);
    REQUIRE (buffer.frames() == static_cast<std::size_t> (std::llround (rate * defaultSeconds (source))));
    REQUIRE (buffer.channels[1].size() == buffer.frames());

    for (const auto& channel : buffer.channels)
    {
        CHECK (std::all_of (channel.begin(), channel.end(), [] (float v) { return std::isfinite (v); }));
        CHECK (std::abs (channel.front()) < 1.0e-4f);
        CHECK (std::abs (channel.back()) < 1.0e-4f);
    }

    const auto errorDb = 20.0 * std::log10 (static_cast<double> (peakOf (buffer)) / kPeak);
    std::printf ("peak   %d %6.0f Hz: %+.4f dB\n", static_cast<int> (source), rate, errorDb);
    CHECK (std::abs (errorDb) < 0.1);
    if (rate == 48000.0)
        CHECK (std::abs (static_cast<double> (peakOf (buffer)) - kPeak) < 1.0e-4);
}

TEST_CASE ("a cut buffer still ends at zero")
{
    const auto source = GENERATE (from_range (kSources));
    const auto buffer = makeSource (source, 48000.0, 0.3);
    for (const auto& channel : buffer.channels)
        CHECK (std::abs (channel.back()) < 1.0e-4f);
}

TEST_CASE ("phrase has real silences and varies from one block to the next")
{
    const auto buffer = atDefaultLength (Source::Phrase, 48000.0);
    std::size_t longest = 0, run = 0;
    for (std::size_t i = 0; i < buffer.frames(); ++i)
    {
        run = buffer.channels[0][i] == 0.0f && buffer.channels[1][i] == 0.0f ? run + 1 : 0;
        longest = std::max (longest, run);
    }
    CHECK (static_cast<double> (longest) / 48000.0 >= 1.2);

    const auto& left = buffer.channels[0];
    CHECK_FALSE (std::equal (left.begin(), left.begin() + 192000, left.begin() + 192000));

    // A longer render repeats the two blocks.
    const auto twice = makeSource (Source::Phrase, 48000.0, 16.0);
    CHECK (std::equal (left.begin(), left.begin() + 192000, twice.channels[0].begin() + 384000));
}

TEST_CASE ("pluck is bright")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    const auto buffer = atDefaultLength (Source::Pluck, rate);
    const auto above4k = std::pow (10.0, energyAboveDb (buffer, 4000.0) / 10.0);
    const auto above8k = std::pow (10.0, energyAboveDb (buffer, 8000.0) / 10.0);
    std::printf ("bright %6.0f Hz: %.2f %% above 4 kHz, %.2f %% above 8 kHz\n", rate, 100.0 * above4k,
                 100.0 * above8k);
    CHECK (above4k > 0.03);
    CHECK (above4k < 0.15);
    CHECK (above8k > 0.003);
}

TEST_CASE ("pluck leaves a silence between its two gestures")
{
    const auto buffer = atDefaultLength (Source::Pluck, 48000.0);
    const auto floor = peakOf (buffer) * 0.001f; // -60 dB
    const auto silent = [floor] (float v) { return std::abs (v) <= floor; };
    for (const auto& channel : buffer.channels)
    {
        for (const std::size_t block : { 0u, 192000u })
        {
            const auto at = channel.begin() + static_cast<std::ptrdiff_t> (block);
            CHECK_FALSE (std::all_of (at, at + 62400, silent));       // first gesture, up to 1.3 s
            CHECK (std::all_of (at + 67200, at + 96000, silent));     // 1.4 to 2.0 s
            CHECK_FALSE (std::all_of (at + 96000, at + 192000, silent));
        }
    }
}

TEST_CASE ("snare is one hit between exact zeros")
{
    const auto buffer = makeSource (Source::Snare, 48000.0, 4.0);
    for (const auto& channel : buffer.channels)
    {
        CHECK (std::all_of (channel.begin(), channel.begin() + 4800, [] (float v) { return v == 0.0f; }));
        CHECK (std::any_of (channel.begin() + 4800, channel.begin() + 5280,
                            [] (float v) { return std::abs (v) > 0.1f; }));
        CHECK (std::all_of (channel.begin() + 21600, channel.end(), [] (float v) { return v == 0.0f; }));
    }
}

TEST_CASE ("drums repeat bar after bar")
{
    const auto buffer = makeSource (Source::Drums, 48000.0, 6.0);
    const AudioBuffer later { 48000.0,
                              { { buffer.channels[0].begin() + 96000, buffer.channels[0].end() },
                                { buffer.channels[1].begin() + 96000, buffer.channels[1].end() } } };
    const AudioBuffer first { 48000.0,
                              { { buffer.channels[0].begin(), buffer.channels[0].begin() + 96000 },
                                { buffer.channels[1].begin(), buffer.channels[1].begin() + 96000 } } };
    CHECK (residualDb (first, later, 1, 1) < -120.0);
}

TEST_CASE ("the pad is wide and holds when stretched")
{
    const auto buffer = makeSource (Source::Pad, 48000.0, 20.0);
    CHECK (buffer.channels[0] != buffer.channels[1]);

    float middle = 0.0f;
    for (std::size_t i = 15u * 48000u; i < 16u * 48000u; ++i)
        middle = std::max (middle, std::abs (buffer.channels[0][i]));
    CHECK (middle > 0.2f);
}

TEST_CASE ("sample rates describe the same signal")
{
    const auto source = GENERATE (from_range (kSources));
    const auto at48 = atDefaultLength (source, 48000.0);
    const auto at192 = atDefaultLength (source, 192000.0);
    const auto at44 = atDefaultLength (source, 44100.0);
    const auto at88 = atDefaultLength (source, 88200.0);
    const auto at96 = atDefaultLength (source, 96000.0);

    const auto db192 = residualDb (at48, at192, 1, 4);
    const auto db44 = residualDb (at44, at88, 1, 2);
    const auto db96 = residualDb (at48, at96, 1, 2);
    std::printf ("rates  %d: 48/192 %.1f dB, 44.1/88.2 %.1f dB, 48/96 %.1f dB\n",
                 static_cast<int> (source), db192, db44, db96);
    CHECK (db192 < -60.0);
    CHECK (db44 < -60.0);
    CHECK (db96 < -60.0);

    // 44.1 and 48 kHz share the instants that are multiples of 1/300 s.
    const auto dbCross = residualDb (at44, at48, 147, 160);
    std::printf ("rates  %d: 44.1/48 %.1f dB\n", static_cast<int> (source), dbCross);
    CHECK (dbCross < -60.0);
}

TEST_CASE ("nothing above 20 kHz")
{
    const auto source = GENERATE (from_range (kSources));
    const auto db = energyAboveDb (atDefaultLength (source, 96000.0), 20000.0);
    std::printf ("above20k %d: %.1f dB\n", static_cast<int> (source), db);
    CHECK (db < -80.0);
}
