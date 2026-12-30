// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "Design.h"
#include "LoopResponse.h"

namespace converse::ui
{
inline constexpr std::size_t kLoopEstimateBands = 28;

inline std::array<double, 400> estimateLevels (const Model& m, bool& sustaining)
{
    const auto feedback = m.get (params::Id::Feedback) / 100.0;
    const converse::LoopResponse response {
        static_cast<int> (m.get (params::Id::Mode)), m.get (params::Id::Wear) / 100.0,
        feedback, m.get (params::Id::LowCut), m.get (params::Id::HighCut), m.sampleRate
    };
    std::array<double, kLoopEstimateBands> bands {}, weights {};
    double total = 0.0;
    for (std::size_t i = 0; i < bands.size(); ++i)
    {
        const auto hz = 40.0 * std::pow (400.0, static_cast<double> (i) / static_cast<double> (bands.size() - 1));
        bands[i] = response.gainAt (hz);
        weights[i] = 1.0 / (1.0 + hz / 300.0);
        total += weights[i];
    }

    std::array<double, 400> levels {};
    for (auto& level : levels)
    {
        double energy = 0.0;
        for (std::size_t i = 0; i < bands.size(); ++i)
        {
            const auto term = weights[i] * bands[i] * bands[i];
            energy += term;
            weights[i] = term * feedback * feedback;
        }
        level = std::min (1.0, std::sqrt (energy / total));
        if (level < 0.001) break;
    }
    sustaining = feedback * *std::max_element (bands.begin(), bands.end()) >= 1.0;
    return levels;
}
} // namespace converse::ui
