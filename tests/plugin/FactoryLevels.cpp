// SPDX-License-Identifier: AGPL-3.0-only
#include "../../plugin/Factory.h"
#include "Loudness.h"
#include "RenderCore.h"
#include "Sources.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>

TEST_CASE ("Factory levels stay within 3 LU and sample peaks stay below full scale", "[factory][CNVS50]")
{
    using namespace converse;
    using namespace converse::tools;
    constexpr double rate = 48000, referenceLufs = -20, tailSeconds = 4;
    for (const auto name : { "phrase", "snare", "drums", "pad" })
    {
        DYNAMIC_SECTION (name)
        {
            const auto source = sourceFromName (name).value();
            const auto dry = makeSource (source, rate, defaultSeconds (source));
            const auto reference = matchLoudness ({ &dry }, referenceLufs, -3);
            double quietest = 0, loudest = kSilenceLufs, peak = 0;
            for (const bool fullScale : { false, true })
            {
                auto input = dry;
                const double gain = fullScale ? 1 / samplePeak (dry) : reference.gains.front();
                for (auto& channel : input.channels)
                    for (auto& sample : channel)
                        sample = static_cast<float> (sample * gain);
                if (! fullScale) REQUIRE (std::abs (integratedLufs (input) - referenceLufs) < 0.01);
                for (const auto& preset : factoryPresets)
                {
                    CAPTURE (preset.name, fullScale);
                    RenderSettings settings;
                    settings.bpm = 120;
                    settings.tailSeconds = tailSeconds;
                    for (std::size_t i = 0; i < params::kCount; ++i)
                        settings.values.emplace_back (static_cast<params::Id> (i), preset.values[i]);
                    const auto output = render (input, settings);
                    for (const auto& channel : output.channels)
                        REQUIRE (std::all_of (channel.begin(), channel.end(), [] (float x) { return std::isfinite (x); }));
                    peak = std::max (peak, samplePeak (output));
                    CHECK (samplePeak (output) <= 1.0);
                    if (fullScale || preset.name == "Runaway clock") continue;
                    const double level = integratedLufs (output);
                    REQUIRE (std::isfinite (level));
                    quietest = std::min (quietest, level);
                    loudest = std::max (loudest, level);
                }
            }
            std::cout << name << ": " << loudest - quietest << " LU, peak " << 20 * std::log10 (peak) << " dBFS\n";
            CHECK (loudest - quietest <= 3.0);
        }
    }
}
