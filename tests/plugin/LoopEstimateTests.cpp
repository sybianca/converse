// SPDX-License-Identifier: AGPL-3.0-only
#include "../../ui/LoopEstimate.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Converter.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
using converse::params::Id;
using converse::ui::Model;

Model modelAtDefaults (double sampleRate = 48000.0)
{
    Model model;
    for (std::size_t i = 0; i < converse::params::kCount; ++i)
        model.values[i] = converse::params::kAll[i].def;
    model.sampleRate = sampleRate;
    return model;
}

void set (Model& model, Id id, double value)
{
    model.values[converse::params::index (id)] = value;
}

double sampledEngineGain (const Model& model)
{
    const converse::LoopResponse response {
        static_cast<int> (model.get (Id::Mode)), model.get (Id::Wear) / 100.0,
        model.get (Id::Feedback) / 100.0, model.get (Id::LowCut), model.get (Id::HighCut), model.sampleRate
    };
    double peak = 0.0;
    for (std::size_t i = 0; i < converse::ui::kLoopEstimateBands; ++i)
    {
        const auto hz = 40.0 * std::pow (400.0, static_cast<double> (i) / (converse::ui::kLoopEstimateBands - 1));
        peak = std::max (peak, response.gainAt (hz));
    }
    return peak;
}
} // namespace

TEST_CASE ("The loop estimate keeps the Clean neutral limit and zero Feedback", "[plugin][CNVS41]")
{
    auto model = modelAtDefaults();
    set (model, Id::Mode, 0.0);
    set (model, Id::Wear, 0.0);
    set (model, Id::LowCut, 20.0);
    set (model, Id::HighCut, 20000.0);
    set (model, Id::Feedback, 100.0);

    bool sustaining = false;
    const auto full = converse::ui::estimateLevels (model, sustaining);
    CHECK (sustaining);
    CHECK (std::all_of (full.begin (), full.end (), [] (double level) { return level == Catch::Approx (1.0); }));

    set (model, Id::Feedback, 0.0);
    const auto zero = converse::ui::estimateLevels (model, sustaining);
    CHECK_FALSE (sustaining);
    CHECK (zero.front() == Catch::Approx (1.0));
    CHECK (std::all_of (zero.begin () + 1, zero.end (), [] (double level) { return level == 0.0; }));
}

TEST_CASE ("The estimate applies the engine's tight Clean cut responses", "[plugin][CNVS41]")
{
    auto model = modelAtDefaults (44100.0);
    set (model, Id::Mode, 0.0);
    set (model, Id::Wear, 0.0);
    set (model, Id::LowCut, 400.0);
    set (model, Id::HighCut, 2500.0);
    set (model, Id::Feedback, 100.0);

    const auto internalRate = model.sampleRate * converse::Converter::factorFor (model.sampleRate);
    const auto low = converse::SecondOrderCoefficients::highPass (400.0, internalRate);
    const auto high = converse::SecondOrderCoefficients::lowPass (2500.0, internalRate);
    const converse::LoopResponse response { 0, 0.0, 1.0, 400.0, 2500.0, model.sampleRate };
    for (const double hz : { 40.0, 120.0, 400.0, 1000.0, 2500.0, 8000.0, 16000.0 })
        CHECK (response.gainAt (hz) == Catch::Approx (low.gainAt (hz, internalRate) * high.gainAt (hz, internalRate)).margin (1e-12));

    bool sustaining = false;
    static_cast<void> (converse::ui::estimateLevels (model, sustaining));
    CHECK_FALSE (sustaining);
}

TEST_CASE ("Cut activation follows the engine's exact off thresholds", "[plugin][CNVS41]")
{
    auto model = modelAtDefaults (96000.0);
    set (model, Id::Mode, 0.0);
    set (model, Id::Wear, 0.0);
    set (model, Id::Feedback, 100.0);
    set (model, Id::LowCut, 20.999);
    set (model, Id::HighCut, 19500.001);
    const converse::LoopResponse off { 0, 0.0, 1.0, 20.999, 19500.001, model.sampleRate };
    CHECK (off.gainAt (1000.0) == Catch::Approx (1.0));

    set (model, Id::LowCut, 21.0);
    set (model, Id::HighCut, 19500.0);
    const converse::LoopResponse on { 0, 0.0, 1.0, 21.0, 19500.0, model.sampleRate };
    CHECK (on.gainAt (1000.0) < off.gainAt (1000.0));
}

TEST_CASE ("The gain estimate follows LoopResponse for all modes and host rates", "[plugin][CNVS41]")
{
    constexpr std::array rates { 44100.0, 48000.0, 96000.0, 192000.0 };
    for (const double rate : rates)
        for (int mode = 0; mode < 5; ++mode)
        {
            auto model = modelAtDefaults (rate);
            set (model, Id::Mode, static_cast<double> (mode));
            set (model, Id::Wear, 63.0);
            set (model, Id::Feedback, 117.0);
            set (model, Id::LowCut, 83.0);
            set (model, Id::HighCut, 7200.0);
            INFO ("host rate " << rate << ", mode " << mode);

            bool sustaining = false;
            const auto levels = converse::ui::estimateLevels (model, sustaining);
            CHECK (levels.front() > 0);
            CHECK (levels.front() <= sampledEngineGain (model));
            CHECK (std::all_of (levels.begin(), levels.end(), [] (double x) { return x >= 0 && x <= 1; }));
            CHECK (sustaining == (model.get (Id::Feedback) / 100.0 * sampledEngineGain (model) >= 1.0));
        }
}

TEST_CASE ("Sustain status changes at the modeled runaway threshold", "[plugin][CNVS41]")
{
    auto model = modelAtDefaults (48000.0);
    set (model, Id::Mode, 0.0);
    set (model, Id::Wear, 0.0);
    set (model, Id::LowCut, 20.0);
    set (model, Id::HighCut, 20000.0);

    set (model, Id::Feedback, 99.999);
    bool sustaining = false;
    static_cast<void> (converse::ui::estimateLevels (model, sustaining));
    CHECK_FALSE (sustaining);

    set (model, Id::Feedback, 100.0);
    static_cast<void> (converse::ui::estimateLevels (model, sustaining));
    CHECK (sustaining);

    set (model, Id::Feedback, 125.0);
    static_cast<void> (converse::ui::estimateLevels (model, sustaining));
    CHECK (sustaining);
}


TEST_CASE ("Runaway clock sustains until narrow cuts hold back the loop", "[plugin][CNVS41]")
{
    auto m = modelAtDefaults();
    set (m, Id::Mode, 1);
    set (m, Id::Wear, 80);
    set (m, Id::Feedback, 104);
    set (m, Id::LowCut, 140);
    bool sustaining = false;
    static_cast<void> (converse::ui::estimateLevels (m, sustaining));
    CHECK (sustaining);
    set (m, Id::LowCut, 1000);
    set (m, Id::HighCut, 1000);
    static_cast<void> (converse::ui::estimateLevels (m, sustaining));
    CHECK_FALSE (sustaining);
}
