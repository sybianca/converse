// SPDX-License-Identifier: AGPL-3.0-only
// Adapted from Confine, engine/Tempo.h (commit 1b2580a), AGPL-3.0-only.
// Tempo sync: the duration or rate of a note value at a given tempo. Pure functions, no state.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace converse::tempo
{

inline constexpr double kDefaultBpm = 120.0; // when the host gives no tempo
// A change of tempo smaller than this is ignored: each one moves the synced delay, which wears down
// an endless tail.
inline constexpr double kIgnoredBpmRatio = 0.001;
inline constexpr double kMinBpm = 1.0, kMaxBpm = 10000.0; // keeps the halving and doubling short
inline constexpr double kBeatMsAtOneBpm = 60000.0;        // a quarter note
inline constexpr double kSecondsPerMinute = 60.0;
inline constexpr double kToleranceMs = 0.01;      // under one sample: a tempo of 119.99999 is 120
inline constexpr double kRateToleranceRatio = 1.0e-5; // the same slack on a rate, relative

// Lengths in quarter-note beats. Entry i is index i + 1 of kTimeSyncNames (index 0 is Off).
inline constexpr std::array<double, 21> kTimeSyncBeats {
    1.0 / 24.0, 1.0 / 16.0, 1.0 / 12.0, 3.0 / 32.0, 1.0 / 8.0, 1.0 / 6.0, 3.0 / 16.0,
    1.0 / 4.0,  1.0 / 3.0,  3.0 / 8.0,  1.0 / 2.0,  2.0 / 3.0, 3.0 / 4.0, 1.0,
    4.0 / 3.0,  3.0 / 2.0,  2.0,        8.0 / 3.0,  3.0,       4.0,       6.0
};

// Same, for kMotionSyncNames.
inline constexpr std::array<double, 13> kMotionSyncBeats {
    16.0, 8.0, 4.0, 3.0, 2.0, 3.0 / 2.0, 4.0 / 3.0, 1.0, 3.0 / 4.0, 2.0 / 3.0, 1.0 / 2.0, 1.0 / 3.0, 1.0 / 4.0
};

struct Duration
{
    double ms;
    int halvings; // times the note was halved to fit; negative: times it was doubled
};

inline double sanitiseBpm (double bpm) noexcept
{
    return std::isfinite (bpm) && bpm > 0.0 ? std::clamp (bpm, kMinBpm, kMaxBpm) : kDefaultBpm;
}

// Sync indices start at 1 (0 is Off); one outside the table takes the nearest entry.
template <std::size_t Size>
double beatsAt (const std::array<double, Size>& table, int syncIndex) noexcept
{
    return table[static_cast<std::size_t> (std::clamp (syncIndex, 1, static_cast<int> (Size)) - 1)];
}

// Halved while longer than maxMs, doubled while shorter than minMs (0: no minimum).
inline Duration noteDuration (int timeSyncIndex, double bpm, double minMs, double maxMs) noexcept
{
    double ms = beatsAt (kTimeSyncBeats, timeSyncIndex) * kBeatMsAtOneBpm / sanitiseBpm (bpm);
    int halvings = 0;
    while (ms > maxMs + kToleranceMs)
    {
        ms *= 0.5;
        ++halvings;
    }
    while (ms < minMs - kToleranceMs)
    {
        ms *= 2.0;
        --halvings;
    }
    return { std::clamp (ms, minMs, maxMs), halvings };
}

// The same rule on a frequency: one cycle per note, halved above maxHz, doubled under minHz.
inline double noteRateHz (int motionSyncIndex, double bpm, double minHz, double maxHz) noexcept
{
    double hz = sanitiseBpm (bpm) / (kSecondsPerMinute * beatsAt (kMotionSyncBeats, motionSyncIndex));
    while (hz > maxHz * (1.0 + kRateToleranceRatio))
        hz *= 0.5;
    while (hz > 0.0 && hz < minHz * (1.0 - kRateToleranceRatio))
        hz *= 2.0;
    return std::clamp (hz, minHz, maxHz);
}

// Whether a new tempo differs enough from the one in use to be followed.
inline bool tempoChanged (double heldBpm, double newBpm) noexcept
{
    const double held = sanitiseBpm (heldBpm);
    return std::abs (sanitiseBpm (newBpm) - held) / held >= kIgnoredBpmRatio;
}

} // namespace converse::tempo
