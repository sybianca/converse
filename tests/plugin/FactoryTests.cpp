// SPDX-License-Identifier: AGPL-3.0-only
#include "Factory.h"
#include "Processor.h"

#include <catch2/catch_test_macros.hpp>

#include <array>

TEST_CASE ("Each listening preset restores all 33 settings as one edit", "[plugin][factory]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    using namespace converse;
    REQUIRE (factoryPresets.size() == 10);
    for (std::size_t n = 0; n < factoryPresets.size(); ++n)
    {
        const auto& preset = factoryPresets[n];
        INFO (preset.name);
        // Deliberately dirty every parameter, including ducking and bypass.
        for (auto* p : processor.getParameters())
            p->setValueNotifyingHost (1.0f);
        constexpr std::array duckParameters { params::Id::Duck, params::Id::DuckDry };
        for (const auto id : duckParameters)
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (
                processor.getParameters()[static_cast<int> (params::index (id))]);
            REQUIRE (p != nullptr);
            CHECK (p->convertFrom0to1 (p->getValue()) > 0.0f);
        }
        REQUIRE (processor.loadFactory (static_cast<int> (n)));
        CHECK (processor.presetName() == preset.name.data());
        for (std::size_t i = 0; i < params::kCount; ++i)
        {
            const auto& info = params::kAll[i];
            INFO (info.id);
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (processor.getParameters()[static_cast<int> (i)]);
            REQUIRE (p != nullptr);
            REQUIRE (p->paramID == info.id.data());
            if (info.id == "duck" || info.id == "duck_dry")
            {
                REQUIRE (preset.values[i] == 0.0f);
                CHECK (p->convertFrom0to1 (p->getValue()) == 0.0f);
                continue;
            }
            if (info.id == "bypass") REQUIRE (preset.values[i] == 0.0f);
            const auto value = info.id == "bypass" ? 1.0f : preset.values[i];
            // Round once through the actual float range used by the host.
            const auto expected = p->convertFrom0to1 (p->convertTo0to1 (value));
            CHECK (p->convertFrom0to1 (p->getValue()) == expected);
        }
        REQUIRE (processor.undo());
        for (auto* p : processor.getParameters())
            CHECK (p->getValue() == 1.0f);
        REQUIRE (processor.redo());
        CHECK (processor.presetName() == preset.name.data());
    }
    CHECK_FALSE (processor.loadFactory (-1));
    CHECK_FALSE (processor.loadFactory (10));
}
