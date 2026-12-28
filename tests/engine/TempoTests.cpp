// SPDX-License-Identifier: AGPL-3.0-only
#include "ParamTable.h"
#include "Tempo.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string_view>

using namespace converse;
using Catch::Approx;

namespace
{
// "1/8." in quarter-note beats, read from the name itself.
double beatsFromName (std::string_view name)
{
    double factor = 1.0;
    if (name.back() == 'T')
        factor = 2.0 / 3.0;
    else if (name.back() == '.')
        factor = 1.5;
    if (factor != 1.0)
        name.remove_suffix (1);

    const auto number = [] (std::string_view text)
    {
        int value = 0;
        for (const char c : text)
            value = value * 10 + (c - '0');
        return static_cast<double> (value);
    };
    const auto slash = name.find ('/');
    return 4.0 * number (name.substr (0, slash)) / number (name.substr (slash + 1)) * factor;
}

constexpr int kTimeNotes = static_cast<int> (tempo::kTimeSyncBeats.size());
constexpr int kMotionNotes = static_cast<int> (tempo::kMotionSyncBeats.size());
} // namespace

TEST_CASE ("note tables match the names of the parameter table", "[tempo]")
{
    STATIC_REQUIRE (tempo::kTimeSyncBeats.size() + 1 == params::kTimeSyncNames.size());
    STATIC_REQUIRE (tempo::kMotionSyncBeats.size() + 1 == params::kMotionSyncNames.size());
    for (std::size_t i = 0; i < tempo::kTimeSyncBeats.size(); ++i)
    {
        CAPTURE (params::kTimeSyncNames[i + 1]);
        CHECK (tempo::kTimeSyncBeats[i] == Approx (beatsFromName (params::kTimeSyncNames[i + 1])).epsilon (1.0e-12));
        if (i > 0)
            CHECK (tempo::kTimeSyncBeats[i] > tempo::kTimeSyncBeats[i - 1]);
    }
    for (std::size_t i = 0; i < tempo::kMotionSyncBeats.size(); ++i)
    {
        CAPTURE (params::kMotionSyncNames[i + 1]);
        CHECK (tempo::kMotionSyncBeats[i] == Approx (beatsFromName (params::kMotionSyncNames[i + 1])).epsilon (1.0e-12));
        if (i > 0)
            CHECK (tempo::kMotionSyncBeats[i] < tempo::kMotionSyncBeats[i - 1]);
    }
}

TEST_CASE ("note durations, halved and doubled into 20..2000 ms", "[tempo]")
{
    const auto at = [] (int note, double bpm) { return tempo::noteDuration (note, bpm, 20.0, 2000.0); };

    CHECK (at (13, 120.0).ms == Approx (375.0)); // 1/8.
    CHECK (at (13, 120.0).halvings == 0);

    CHECK (at (21, 40.0).ms == Approx (1125.0)); // 1/1. = 9000 ms
    CHECK (at (21, 40.0).halvings == 3);
    CHECK (at (21, 120.0).ms == Approx (1500.0)); // 3000 ms
    CHECK (at (21, 120.0).halvings == 1);
    CHECK (at (21, 400.0).ms == Approx (900.0));
    CHECK (at (21, 400.0).halvings == 0);

    CHECK (at (1, 40.0).ms == Approx (62.5)); // 1/64T
    CHECK (at (1, 40.0).halvings == 0);
    CHECK (at (1, 120.0).ms == Approx (250.0 / 12.0));
    CHECK (at (1, 120.0).halvings == 0);
    CHECK (at (1, 400.0).ms == Approx (25.0)); // 6.25 ms
    CHECK (at (1, 400.0).halvings == -2);
}

TEST_CASE ("every note at every tempo lands inside its limits", "[tempo]")
{
    int outside = 0;
    for (int bpm = 1; bpm <= 10000; ++bpm)
    {
        for (int note = 1; note <= kTimeNotes; ++note)
        {
            const auto d = tempo::noteDuration (note, bpm, 20.0, 2000.0);
            const double expected = std::ldexp (tempo::beatsAt (tempo::kTimeSyncBeats, note) * 60000.0 / bpm, -d.halvings);
            if (d.ms < 20.0 || d.ms > 2000.0 || std::abs (d.ms - expected) > tempo::kToleranceMs)
                ++outside;
        }
        for (int note = 1; note <= kMotionNotes; ++note)
        {
            const double hz = tempo::noteRateHz (note, bpm, 0.02, 12.0);
            // Only powers of two away from the note's own rate.
            const double octaves = std::log2 (hz * 60.0 * tempo::beatsAt (tempo::kMotionSyncBeats, note) / bpm);
            if (hz < 0.02 || hz > 12.0 || std::abs (octaves - std::round (octaves)) > 1.0e-4)
                ++outside;
        }
    }
    CHECK (outside == 0);
}

TEST_CASE ("note rates", "[tempo]")
{
    CHECK (tempo::noteRateHz (8, 120.0, 0.02, 12.0) == Approx (2.0));    // 1/4
    CHECK (tempo::noteRateHz (1, 120.0, 0.02, 12.0) == Approx (0.125));  // 4/1
    CHECK (tempo::noteRateHz (13, 400.0, 0.02, 12.0) == Approx (80.0 / 12.0)); // 26.7 Hz halved twice
    CHECK (tempo::noteRateHz (1, 1.0, 0.02, 12.0) == Approx (1.0 / 960.0 * 32.0)); // doubled five times
}

TEST_CASE ("no tempo means 120 BPM", "[tempo]")
{
    for (const double bpm : { 0.0, -90.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() })
    {
        CHECK (tempo::sanitiseBpm (bpm) == 120.0);
        CHECK (tempo::noteDuration (14, bpm, 20.0, 2000.0).ms == 500.0);
    }
}

TEST_CASE ("a tempo a hair under 120 keeps the note at the 2000 ms edge", "[tempo]")
{
    const auto d = tempo::noteDuration (20, 119.99999, 20.0, 2000.0); // 1/1
    CHECK (d.halvings == 0);
    CHECK (d.ms == 2000.0);
}

TEST_CASE ("tempo changes under 0.1 percent are ignored", "[tempo]")
{
    CHECK_FALSE (tempo::tempoChanged (120.0, 120.0));
    CHECK_FALSE (tempo::tempoChanged (120.0, 119.99999));
    CHECK_FALSE (tempo::tempoChanged (1000.0, 1000.999));
    CHECK (tempo::tempoChanged (1000.0, 1001.0));
    CHECK (tempo::tempoChanged (1000.0, 999.0));
    CHECK_FALSE (tempo::tempoChanged (120.0, 0.0)); // no tempo is 120
    CHECK (tempo::tempoChanged (90.0, 0.0));
}

TEST_CASE ("a sync index out of range takes the nearest note", "[tempo]")
{
    CHECK (tempo::noteDuration (0, 120.0, 0.0, 1.0e9).ms == tempo::noteDuration (1, 120.0, 0.0, 1.0e9).ms);
    CHECK (tempo::noteDuration (-5, 120.0, 0.0, 1.0e9).ms == tempo::noteDuration (1, 120.0, 0.0, 1.0e9).ms);
    CHECK (tempo::noteDuration (99, 120.0, 0.0, 1.0e9).ms == 3000.0);
    CHECK (tempo::noteRateHz (0, 120.0, 0.02, 12.0) == tempo::noteRateHz (1, 120.0, 0.02, 12.0));
    CHECK (tempo::noteRateHz (99, 120.0, 0.02, 12.0) == tempo::noteRateHz (13, 120.0, 0.02, 12.0));
}
