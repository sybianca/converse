// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Design.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace converse::ui
{
inline float clamp01 (float v) { return std::clamp (v, 0.0f, 1.0f); }

inline float smooth (float a, float b, float x)
{
    const auto t = clamp01 ((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

inline float random01 (int k, int j)
{
    auto x = (static_cast<std::uint32_t> (k) * 374761393u + static_cast<std::uint32_t> (j) * 668265263u) * 1274126177u;
    x = (x ^ (x >> 13)) * 1274126177u;
    return static_cast<float> (x ^ (x >> 16)) / 4294967296.0f;
}

// Vertical profile for one repeat, matching the five mode shapes in the UI mockup.
inline float outline (const Model& m, int repeat, int channel, float u)
{
    constexpr float pi = 3.14159265358979323846f;
    const auto mode = static_cast<int> (m.get (params::Id::Mode));
    const float wear = static_cast<float> (m.get (params::Id::Wear) / 100.0);
    const float drive = static_cast<float> (m.get (params::Id::Drive) / 100.0);
    const float wobble = static_cast<float> (m.get (params::Id::Wobble) / 100.0);
    const float age = 1.0f - std::pow (1.0f - 0.42f * wear, static_cast<float> (repeat));
    float v = u;
    if (mode == 3)
    {
        const auto n = std::max (4, static_cast<int> (std::round (26.0 * std::pow (1.0 - 0.8 * age, 1.15))));
        v = (std::floor (u * static_cast<float> (n)) + 0.5f) / static_cast<float> (n);
    }
    const auto pluck = [] (float x) {
        return std::min (1.0f, x / 0.045f) * (std::exp (-2.1f * x) * (0.86f + 0.14f * std::cos (x * 31.0f)) + 0.02f) * smooth (0.0f, 0.12f, 1.0f - x);
    };
    float a = pluck (v);
    if (mode == 0) a *= 1.0f - 0.25f * age * (1.0f - u);
    if (mode == 1)
    {
        const auto mix = 0.55f + 0.45f * age;
        a = a * (1.0f - mix) + mix * 0.92f * std::pow (std::max (0.f, std::sin (pi * clamp01 (v))), 0.8f);
    }
    if (mode == 2)
    {
        const auto s = 0.18f + 0.12f * age;
        a = smooth (0.0f, s, v) * std::exp (-1.5f * v) * 1.1f * smooth (0.0f, 0.25f, 1.0f - v);
        a *= 1.0f + (0.10f + 0.42f * age) * (0.35f + 0.65f * wobble) * std::sin (2.0f * pi * (v * (4.2f + random01 (repeat, channel)) + random01 (repeat, 7 + channel)));
        const auto cut = 0.3f + 0.5f * random01 (repeat, 3);
        a *= 1.0f - 0.75f * smooth (0.25f, 1.0f, age) * std::exp (-std::pow ((v - cut) / 0.05f, 2.0f));
    }
    if (mode == 3)
    {
        const auto q = std::max (3.0f, std::round (14.0f * (1.0f - 0.82f * age)));
        a = std::ceil (a * q - 0.35f) / q;
    }
    if (mode == 4)
    {
        const auto s = 0.17f + 0.05f * age;
        a = a * std::pow (1.0f - age, 1.6f) * 0.9f + (0.15f + 0.85f * age) * (1.0f - 0.42f * age) * std::exp (-std::pow ((v - 0.34f) / (s * 1.35f), 2.0f));
    }
    if (mode != 2 && mode != 3)
        a *= 1.0f + 0.10f * wobble * std::sin (2.0f * pi * (3.0f * v + (mode == 1 ? 0.25f : random01 (repeat, 1))));
    if (drive > 0.0f) a = std::tanh (a * (1.0f + 2.6f * drive)) / std::tanh (1.0f + 2.6f * drive);

    const auto motion = static_cast<int> (m.get (params::Id::MotionType));
    const auto n = m.get (params::Id::MotionPlace) > 0.5 ? 1.0 : static_cast<double> (repeat);
    if (motion == 1)
    {
        const auto depth = 1.0 - std::pow (1.0 - 0.5 * m.get (params::Id::PhaserDepth) / 100.0, n);
        const auto spread = 0.075 - 0.035 * m.get (params::Id::PhaserRes) / 100.0;
        for (const auto centre : { 0.2, 0.46, 0.72 })
            a *= static_cast<float> (1.0 - depth * std::exp (-std::pow ((v - centre - 0.05 * std::sin (n * 0.8)) / spread, 2.0)));
    }
    if (motion == 2)
    {
        const auto depth = 1.0 - std::pow (0.62, n);
        const auto centre = 0.2 + 0.45 * clamp01 (static_cast<float> (std::log (m.get (params::Id::FilterFreq) / 80.0) / std::log (100.0)));
        const auto res = m.get (params::Id::FilterRes) / 100.0;
        const auto spread = 0.3 - 0.16 * res;
        const auto type = static_cast<int> (m.get (params::Id::FilterType));
        if (type == 0) a *= 1.0f - static_cast<float> (depth * smooth (static_cast<float> (centre), static_cast<float> (centre + 0.3), v) * 0.95);
        if (type == 1) a *= 1.0f - static_cast<float> (depth * (1.0 - std::exp (-std::pow ((v - centre) / spread, 2.0))));
        if (type == 2) a *= 1.0f - static_cast<float> (depth * std::exp (-std::pow ((v - centre) / (spread * 0.6), 2.0)));
    }
    return std::clamp (a, 0.0f, 1.05f);
}

// Horizontal displacement used by Shift motion in the mockup.
inline float outlineLean (const Model& m, int repeat)
{
    if (static_cast<int> (m.get (params::Id::MotionType)) != 3) return 0.0f;
    const auto shift = m.get (params::Id::ShiftHz);
    const auto n = m.get (params::Id::MotionPlace) > 0.5 ? 1.0 : static_cast<double> (repeat);
    return static_cast<float> (std::clamp (std::copysign (std::cbrt (std::abs (shift) / 1000.0), shift) * n * 0.42, -1.5, 1.5));
}
}
