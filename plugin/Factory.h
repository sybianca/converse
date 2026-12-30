// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "../engine/ParamTable.h"

#include <array>
#include <string_view>

namespace converse
{

struct FactoryPreset
{
    std::string_view name;
    std::array<float, params::kCount> values;
};

namespace factory_detail
{
constexpr auto defaults() noexcept
{
    std::array<float, params::kCount> values {};
    for (std::size_t i = 0; i < params::kCount; ++i)
        values[i] = static_cast<float> (params::kAll[i].def);
    return values;
}

constexpr void set (std::array<float, params::kCount>& values, params::Id id, float value) noexcept
{
    values[params::index (id)] = value;
}

constexpr FactoryPreset preset (std::string_view name, int mode) noexcept
{
    auto values = defaults();
    set (values, params::Id::Mode, static_cast<float> (mode));
    return { name, values };
}
} // namespace factory_detail

inline constexpr std::array<FactoryPreset, 10> factoryPresets = []
{
    using params::Id;
    std::array<FactoryPreset, 10> presets {
        factory_detail::preset ("Plain reply", 0),
        factory_detail::preset ("Thin air", 0),
        factory_detail::preset ("Dim corridor", 1),
        factory_detail::preset ("Runaway clock", 1),
        factory_detail::preset ("Second-hand reel", 2),
        factory_detail::preset ("Chewed ribbon", 2),
        factory_detail::preset ("Short memory", 3),
        factory_detail::preset ("Broken counter", 3),
        factory_detail::preset ("Soft crowd", 4),
        factory_detail::preset ("Weather front", 4)
    };
    const auto put = [&presets] (std::size_t presetIndex, Id id, float value) constexpr
    {
        factory_detail::set (presets[presetIndex].values, id, value);
    };

    put (0, Id::TimeSync, 13); put (0, Id::Feedback, 45); put (0, Id::Mix, 30); put (0, Id::Drive, 0); put (0, Id::Wear, 12); put (0, Id::Wobble, 0);
    put (1, Id::Time, 140); put (1, Id::Feedback, 97); put (1, Id::Mix, 50); put (1, Id::Drive, 45); put (1, Id::Wear, 85); put (1, Id::Wobble, 40); put (1, Id::MotionType, 3); put (1, Id::ShiftHz, 28); put (1, Id::Stereo, 2);
    put (2, Id::Time, 310); put (2, Id::Feedback, 58); put (2, Id::Drive, 25); put (2, Id::Wear, 40); put (2, Id::Wobble, 20);
    put (3, Id::Time, 460); put (3, Id::Feedback, 104); put (3, Id::Mix, 50); put (3, Id::Drive, 70); put (3, Id::Wear, 80); put (3, Id::Wobble, 55); put (3, Id::LowCut, 140);
    put (5, Id::Time, 520); put (5, Id::Feedback, 94); put (5, Id::Mix, 50); put (5, Id::Drive, 75); put (5, Id::Wear, 95); put (5, Id::Wobble, 85); put (5, Id::MotionType, 2); put (5, Id::FilterType, 1); put (5, Id::FilterFreq, 1200); put (5, Id::FilterRes, 60); put (5, Id::MotionRate, 0.12f); put (5, Id::Stereo, 1);
    put (6, Id::TimeSync, 11); put (6, Id::Feedback, 52); put (6, Id::Mix, 32); put (6, Id::Drive, 15); put (6, Id::Wear, 35); put (6, Id::Wobble, 8); put (6, Id::LowCut, 180);
    put (7, Id::Time, 187); put (7, Id::Feedback, 92); put (7, Id::Mix, 50); put (7, Id::Drive, 45); put (7, Id::Wear, 55); put (7, Id::Wobble, 45); put (7, Id::MotionType, 4); put (7, Id::PitchSemi, -5); put (7, Id::PitchGrain, 22); put (7, Id::Stereo, 2);
    put (8, Id::Time, 640); put (8, Id::Feedback, 62); put (8, Id::Drive, 10); put (8, Id::Wear, 15); put (8, Id::Wobble, 15); put (8, Id::Stereo, 1); put (8, Id::Width, 120);
    put (9, Id::Time, 900); put (9, Id::Feedback, 82); put (9, Id::Mix, 50); put (9, Id::Drive, 35); put (9, Id::Wear, 90); put (9, Id::Wobble, 70); put (9, Id::MotionType, 4); put (9, Id::PitchSemi, 12); put (9, Id::PitchGrain, 80); put (9, Id::LowCut, 120); put (9, Id::HighCut, 4200); put (9, Id::MotionPlace, 1); put (9, Id::Stereo, 1); put (9, Id::Width, 150);
    // Output trims from the four-source factory listening test (CNVS-50).
    put (1, Id::Output, -5.9f);
    put (2, Id::Output, -0.6f);
    put (3, Id::Output, -1.0f);
    put (5, Id::Output, 2.4f);
    put (6, Id::Output, -1.5f);
    put (7, Id::Output, -5.7f);
    put (9, Id::Output, -2.7f);
    return presets;
}();

} // namespace converse
