// SPDX-License-Identifier: AGPL-3.0-only
// Loudness after ITU-R BS.1770-4, to compare renders at equal level.
#pragma once

#include <limits>
#include <vector>

#include "Wav.h"

namespace converse::tools
{

inline constexpr double kSilenceLufs = -std::numeric_limits<double>::infinity();

// Integrated loudness, gated at -70 LUFS and -10 LU. kSilenceLufs when nothing passes the gate.
double integratedLufs (const AudioBuffer&);

double samplePeak (const AudioBuffer&) noexcept; // linear

// Gains (linear) that bring every buffer to the same loudness: `targetLufs`, or lower for the whole group if a
// peak would pass `ceilingDbfs`. A silent buffer gets 1. The buffers are not modified.
struct Match
{
    double lufs = 0.0; // what was really reached
    std::vector<double> gains;
};
Match matchLoudness (const std::vector<const AudioBuffer*>&, double targetLufs, double ceilingDbfs);

} // namespace converse::tools
