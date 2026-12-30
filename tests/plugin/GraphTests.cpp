// SPDX-License-Identifier: AGPL-3.0-only
#include "../../ui/Design.h"
#include "../../ui/Outline.h"
#include "EchoLoop.h"
#include "LoopResponse.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <iostream>
#include <numbers>

TEST_CASE ("Predicted linear gain matches successive echoes of a quiet tone", "[CNVS41][engine]")
{
    using namespace converse;
    constexpr double rate = 96000, hz = 1000, feedback = 0.75;
    constexpr int period = 9600; // 100 ms
    for (const auto mode : { Mode::Clean, Mode::Bucket, Mode::Tape })
    {
        EchoLoop loop;
        loop.prepare (rate, 200);
        EchoLoop::Settings settings;
        settings.mode = mode;
        settings.timeMs = 100;
        settings.feedback = feedback;
        settings.wear = 0.55;
        settings.lowCutHz = 400;
        settings.highCutHz = 1300;
        loop.set (settings);
        loop.reset();
        loop.settle();
        std::array<double, 3> energy {};
        for (int i = 0; i < period * 3; ++i)
        {
            const auto phase = 2 * std::numbers::pi * hz * i / rate;
            const auto input = i < period / 2 ? static_cast<float> (0.01 * std::sin (phase)) : 0.f;
            float output = 0;
            loop.process (&input, &output, 1);
            // Skip both edges of each burst, keeping an integer number of cycles.
            if (i % period >= period / 5 && i % period < 2 * period / 5)
                energy[static_cast<std::size_t> (i / period)] += output * output;
        }
        const LoopResponse response (static_cast<int> (mode), settings.wear, feedback,
                                     settings.lowCutHz, settings.highCutHz, rate);
        const auto predicted = feedback * response.gainAt (hz);
        REQUIRE (energy[1] > 0);
        const auto measured = std::sqrt (energy[2] / energy[1]);
        CAPTURE (mode, predicted, measured);
        CHECK (std::abs (20 * std::log10 (measured / predicted)) < 0.1);
    }
}

TEST_CASE ("Native graph redraws five moving modes within a 30 Hz frame", "[CNVS41][graph]")
{
    using namespace converse;
    using params::Id;
    juce::ScopedJuceInitialiser_GUI gui;
    ui::Model m;
    for (std::size_t i = 0; i < m.values.size(); ++i)
        m.values[i] = params::info (static_cast<Id> (i)).def;
    juce::Image image (juce::Image::RGB, 2000, 432, true);
    juce::Graphics g (image);
    g.addTransform (juce::AffineTransform::scale (2));
    constexpr int frames = 100;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    for (int i = 0; i < frames; ++i)
    {
        m.values[params::index (Id::Mode)] = i % 5;
        m.values[params::index (Id::MotionType)] = (i / 5) % 5;
        m.values[params::index (Id::Feedback)] = 80 + i % 46;
        m.values[params::index (Id::Wear)] = i;
        m.values[params::index (Id::Time)] = 200 + i * 4;
        ui::drawGraph (g, m, true, 0);
    }
    const auto ms = std::chrono::duration<double, std::milli> (Clock::now() - start).count() / frames;
    std::cout << "Graph 2000 x 432: " << ms << " ms/frame (" << frames << " frames)\n";
    CHECK (ms < 1000.0 / 30);
    for (int mode = 0; mode < 5; ++mode)
    {
        m.values[params::index (Id::Mode)] = mode;
        for (int i = 0; i <= 100; ++i)
            REQUIRE (std::isfinite (ui::outline (m, 1, 0, static_cast<float> (i) / 100)));
    }
}
