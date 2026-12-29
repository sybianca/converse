// SPDX-License-Identifier: AGPL-3.0-only
// The Clean echo: position and level of the repeats, neutrality at zero, independence from the block size.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Engine.h"
#include "RenderCore.h"
#include "Sources.h"

using namespace converse;
using params::Id;
using tools::AudioBuffer;
using Values = std::vector<std::pair<Id, double>>;

namespace
{
constexpr std::array kRates { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

Values clean (double timeMs, double feedback, Values more = {})
{
    Values v { { Id::Mode, 0.0 }, { Id::Time, timeMs }, { Id::Feedback, feedback }, { Id::Mix, 100.0 },
               { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } };
    v.insert (v.end(), more.begin(), more.end());
    return v;
}

AudioBuffer impulse (double rate, double seconds, float level = 0.4f)
{
    AudioBuffer b { rate, { std::vector<float> (static_cast<std::size_t> (seconds * rate)) } };
    b.channels[0][0] = level;
    return b;
}

std::size_t peakIndex (const std::vector<float>& x, double from, double to)
{
    const auto first = x.begin() + static_cast<std::ptrdiff_t> (std::max (0.0, from));
    const auto last = x.begin() + static_cast<std::ptrdiff_t> (std::min (to, static_cast<double> (x.size())));
    return static_cast<std::size_t> (std::max_element (first, last, [] (float a, float b) { return std::abs (a) < std::abs (b); }) - x.begin());
}
} // namespace

TEST_CASE ("R02 Repeats land on Time, within one host sample, from 44.1 to 192 kHz", "[R02]")
{
    for (const double ms : { 20.0, 375.0, 2000.0 })
    {
        double worst = 0.0;
        for (const double rate : kRates)
        {
            const double period = ms * rate / 1000.0;
            const auto y = tools::render (impulse (rate, 5.4 * ms / 1000.0), { clean (ms, 100.0) }).channels[0];
            for (int k = 1; k <= 5; ++k)
            {
                const double error = std::abs (static_cast<double> (peakIndex (y, (k - 0.5) * period, (k + 0.39) * period)) - k * period);
                worst = std::max (worst, error);
            }
        }
        std::printf ("R02 | %.0f ms, 6 rates, 5 repeats | worst %.2f sample | 1\n", ms, worst);
        CHECK (worst <= 1.0);
    }
}

TEST_CASE ("Nothing comes out before Time", "[R02]")
{
    // The conversions ring a little around each repeat, 24 host samples each way.
    const auto y = tools::render (impulse (48000.0, 0.5), { clean (375.0, 0.0) }).channels[0];
    for (std::size_t n = 0; n < 18000 - 48; ++n)
        REQUIRE (y[n] == 0.0f);
}

TEST_CASE ("Clean at Drive, Wear and Wobble 0 is neutral: the fiftieth repeat equals the first", "[clean]")
{
    // Time between two samples on purpose: the head sits on the nearest one and loses nothing.
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
        for (const double hz : { 200.0, 1000.0, 10000.0, 16000.0 })
        {
            const double ms = 100.0037;
            AudioBuffer x { rate, { std::vector<float> (static_cast<std::size_t> (5.2 * rate)) } };
            const auto burst = static_cast<std::size_t> (0.08 * rate);
            for (std::size_t n = 0; n < burst; ++n)
            {
                const double window = std::sin (std::numbers::pi * static_cast<double> (n) / static_cast<double> (burst));
                x.channels[0][n] = static_cast<float> (0.25 * window * window * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (n) / rate));
            }
            const auto y = tools::render (x, { clean (ms, 100.0) }).channels[0];
            const auto energy = [&] (int repeat)
            {
                double sum = 0.0;
                const auto start = static_cast<std::size_t> (repeat * ms * rate / 1000.0);
                for (std::size_t n = start; n < start + static_cast<std::size_t> (0.09 * rate); ++n)
                    sum += static_cast<double> (y[n]) * static_cast<double> (y[n]);
                return sum;
            };
            const double change = 10.0 * std::log10 (energy (50) / energy (1));
            CAPTURE (rate, hz, change);
            // What is left is the 5 Hz DC blocker: 0.0027 dB per pass at 200 Hz.
            CHECK (std::abs (change) < (hz < 500.0 ? 0.15 : 0.02));
        }
}

TEST_CASE ("Feedback is a linear gain, and 100 % means 1", "[clean]")
{
    for (const double feedback : { 25.0, 80.0, 100.0 })
    {
        const auto y = tools::render (impulse (96000.0, 0.5, 0.2f), { clean (100.0, feedback) }).channels[0];
        const double first = static_cast<double> (std::abs (y[9600])), third = static_cast<double> (std::abs (y[28800]));
        CAPTURE (feedback, first, third);
        // The DC blocker takes 0.0014 dB off a single sample at each pass.
        CHECK (std::abs (third / first - std::pow (feedback / 100.0, 2.0)) < 5e-4);
    }
}

TEST_CASE ("Mix goes from the dry sound to the echo alone", "[clean]")
{
    const auto y = tools::render (impulse (96000.0, 0.2), { clean (100.0, 0.0, { { Id::Mix, 25.0 } }) }).channels[0];
    CHECK (std::abs (y[0] - 0.3f) < 1e-6f);
    CHECK (std::abs (y[9600] - 0.1f) < 1e-3f);
}

TEST_CASE ("Synced Time follows the tempo", "[clean]")
{
    tools::RenderSettings settings { clean (375.0, 0.0, { { Id::TimeSync, 13.0 } }) }; // 1/8.
    settings.bpm = 90.0;
    const auto y = tools::render (impulse (48000.0, 1.0), settings).channels[0];
    CHECK (peakIndex (y, 0, 48000) == 24000);
}

// The targets are computed again only after a change: a tempo and a new sample rate are changes too.
TEST_CASE ("A new tempo or a new sample rate counts even when no setting moves", "[clean]")
{
    const auto echoAt = [] (bool tempo, bool rate)
    {
        Engine engine;
        for (const auto& [id, value] : clean (375.0, 0.0, { { params::Id::TimeSync, 13.0 } })) // 1/8.
            engine.setParameter (id, value);
        std::vector<float> x (128), y (48000);
        float* const block = x.data();
        const auto play = [&] { const tools::AudioThread audio; engine.process (&block, 1, &block, 1, 128); };
        engine.prepare (rate ? 96000.0 : 48000.0, 128);
        play();
        if (rate)
            engine.prepare (48000.0, 128);
        if (tempo)
            engine.setTempo (90.0);
        for (int n = 0; n < 48000 / 128; ++n) // the move of Time ends
        {
            std::fill (x.begin(), x.end(), 0.0f);
            play();
        }
        for (std::size_t n = 0; n < y.size(); n += 128)
        {
            std::fill (x.begin(), x.end(), 0.0f);
            x[0] = n == 0 ? 0.4f : 0.0f;
            play();
            std::copy (x.begin(), x.end(), y.begin() + static_cast<std::ptrdiff_t> (n));
        }
        return peakIndex (y, 0, 48000);
    };
    CHECK (echoAt (false, false) == 18000);
    CHECK (echoAt (true, false) == 24000);
    CHECK (echoAt (false, true) == 18000);
}

TEST_CASE ("A setting changed on the way applies from its time on", "[tools]")
{
    auto x = impulse (96000.0, 1.0);
    x.channels[0][48000] = 0.4f;
    tools::RenderSettings settings { clean (100.0, 0.0), { { 0.4, Id::Mix, 0.0 } } };
    const auto y = tools::render (x, settings).channels[0];
    CHECK (std::abs (y[9600] - 0.4f) < 2e-3f);
    CHECK (y[48000] == 0.4f);
    CHECK (y[57600] == 0.0f);
}

TEST_CASE ("The block size changes nothing, bit for bit", "[R20]")
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, 48000.0, 3.0);
    tools::RenderSettings settings { clean (210.0, 90.0, { { Id::Drive, 60.0 }, { Id::Wear, 70.0 }, { Id::Wobble, 80.0 }, { Id::LowCut, 120.0 }, { Id::HighCut, 7000.0 } }) };
    const auto reference = tools::render (phrase, settings);
    for (const int block : { 1, 32, 333, 2048 })
    {
        settings.blockSize = block;
        const auto other = tools::render (phrase, settings);
        std::size_t differences = 0;
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t n = 0; n < reference.frames(); ++n)
                differences += std::bit_cast<std::uint32_t> (reference.channels[c][n]) != std::bit_cast<std::uint32_t> (other.channels[c][n]) ? 1u : 0u;
        CAPTURE (block);
        CHECK (differences == 0);
    }
}

TEST_CASE ("reset gives the same render again, bit for bit", "[R21]")
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, 44100.0, 1.0);
    Engine engine;
    for (const auto& [id, value] : clean (130.0, 95.0, { { Id::Wobble, 100.0 }, { Id::Wear, 100.0 }, { Id::Drive, 80.0 } }))
        engine.setParameter (id, value);
    engine.prepare (44100.0, 512);
    std::array<std::vector<float>, 2> renders;
    for (auto& y : renders)
    {
        engine.reset();
        y = phrase.channels[0];
        float* const channel = y.data();
        { const tools::AudioThread audio; engine.process (&channel, 1, &channel, 1, static_cast<int> (y.size())); }
    }
    CHECK (renders[0] == renders[1]);
}

TEST_CASE ("Drive 0, Wear 0 and Wobble 0 remove their stage", "[clean]")
{
    // Leaving a stage and coming back to zero ends on the same samples as never having used it.
    const auto phrase = tools::makeSource (tools::Source::Phrase, 96000.0, 4.0);
    std::array<std::vector<float>, 2> renders;
    for (std::size_t visit = 0; visit < 2; ++visit)
    {
        Engine engine;
        for (const auto& [id, value] : clean (100.0, 0.0))
            engine.setParameter (id, value);
        engine.prepare (96000.0, 48000);
        auto& y = renders[visit];
        y = phrase.channels[0];
        for (std::size_t block = 0; block < 8; ++block)
        {
            const double amount = visit == 1 && block == 1 ? 70.0 : 0.0;
            for (const auto id : { Id::Drive, Id::Wear, Id::Wobble })
                engine.setParameter (id, amount);
            float* const channel = y.data() + block * 48000;
            { const tools::AudioThread audio; engine.process (&channel, 1, &channel, 1, 48000); }
        }
    }
    // Wobble comes back over a second, then the DC blocker forgets over a few of its time constants.
    float worst = 0.0f;
    for (std::size_t n = 3 * 96000; n < 4 * 96000; ++n)
        worst = std::max (worst, std::abs (renders[0][n] - renders[1][n]));
    CAPTURE (worst);
    CHECK (worst < 1e-6f);
}
