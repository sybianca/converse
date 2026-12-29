// SPDX-License-Identifier: AGPL-3.0-only
// What the loop does when it is pushed: R04 to R07 in Clean. Each case prints "requirement | case | measure | limit".
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Engine.h"
#include "Sources.h"

using namespace converse;
using params::Id;
using Values = std::vector<std::pair<Id, double>>;

namespace
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 128;

double dbfs (double x) { return x > 0.0 ? 20.0 * std::log10 (x) : -999.0; }

void configure (Engine& engine, const Values& values)
{
    for (const auto& [id, value] : values)
        engine.setParameter (id, value);
}

Values clean (Values more)
{
    Values v { { Id::Mode, 0.0 }, { Id::Mix, 100.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } };
    v.insert (v.end(), more.begin(), more.end());
    return v;
}

// Runs one block in place, both channels.
void run (Engine& engine, std::array<std::vector<float>, 2>& block)
{
    const std::array<float*, 2> p { block[0].data(), block[1].data() };
    { const tools::AudioThread audio; engine.process (p.data(), 2, p.data(), 2, static_cast<int> (block[0].size())); }
}

struct Setting
{
    const char* name;
    Values values;
};

const std::vector<Setting>& loopSettings()
{
    static const std::vector<Setting> all {
        { "neutral", {} },
        { "Drive 100", { { Id::Drive, 100.0 } } },
        { "Wear 100", { { Id::Wear, 100.0 } } },
        { "Wobble 100", { { Id::Wobble, 100.0 } } },
        { "Low cut 20 Hz edge", { { Id::LowCut, 21.0 } } },
        { "cuts 1 kHz, 19.5 kHz", { { Id::LowCut, 1000.0 }, { Id::HighCut, 19500.0 } } },
        { "all at once", { { Id::Drive, 100.0 }, { Id::Wear, 100.0 }, { Id::Wobble, 100.0 }, { Id::LowCut, 60.0 }, { Id::HighCut, 8000.0 } } },
    };
    return all;
}

struct Runaway
{
    Engine engine;
    std::array<std::vector<float>, 2> block { std::vector<float> (kBlock), std::vector<float> (kBlock) };

    // The snare, then 10 s in all at 125 %.
    explicit Runaway (const Values& values, double timeMs)
    {
        const auto snare = tools::makeSource (tools::Source::Snare, kRate, 2.0);
        configure (engine, values);
        configure (engine, { { Id::Time, timeMs }, { Id::Feedback, 125.0 } });
        engine.prepare (kRate, kBlock);
        for (std::size_t start = 0; start < static_cast<std::size_t> (10.0 * kRate); start += kBlock)
        {
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < kBlock; ++i)
                    block[c][i] = start + i < snare.frames() ? snare.channels[c][start + i] : 0.0f;
            run (engine, block);
        }
    }

    // Peak of the block, with no input.
    double next()
    {
        for (auto& channel : block)
            std::fill (channel.begin(), channel.end(), 0.0f);
        run (engine, block);
        double peak = 0.0;
        for (const auto& channel : block)
            for (const float x : channel)
                peak = std::max (peak, static_cast<double> (std::abs (x)));
        return peak;
    }
};
} // namespace

TEST_CASE ("R04 Feedback from 125 % to 0 brings silence in one pass", "[R04]")
{
    for (const auto& setting : loopSettings())
        for (const double ms : { 20.0, 375.0, 2000.0 })
        {
            Runaway r (clean (setting.values), ms);
            r.engine.setParameter (Id::Feedback, 0.0);
            const int wait = static_cast<int> (std::ceil ((ms + 250.0) * kRate / 1000.0 / kBlock));
            double before = 0.0, after = 0.0;
            for (int b = 0; b < wait + 400; ++b)
                (b < wait ? before : after) = std::max (b < wait ? before : after, r.next());
            std::printf ("R04 | %s, %.0f ms, was %.1f dBFS | %.1f dBFS | -90\n", setting.name, ms, dbfs (before), dbfs (after));
            CAPTURE (setting.name, ms, dbfs (after));
            CHECK (dbfs (before) > -40.0);
            CHECK (dbfs (after) < -90.0);
        }
}

TEST_CASE ("R04 Feedback from 125 % to a lower value dies out in the computed time", "[R04]")
{
    for (const double feedback : { 50.0, 80.0, 90.0 })
        for (const double ms : { 100.0, 375.0 })
        {
            Runaway r (clean ({}), ms);
            r.engine.setParameter (Id::Feedback, feedback);
            // docs/ARCHITECTURE.md, Fin de l'echo: passes to lose 90 dB, then one to empty the line.
            const double passes = std::ceil (90.0 / -dbfs (feedback / 100.0)) + 1.0;
            const double limit = 1.1 * passes * ms / 1000.0;
            double last = 0.0;
            for (int b = 0; b * kBlock < 1.5 * limit * kRate; ++b)
                if (dbfs (r.next()) >= -90.0)
                    last = (b + 1) * kBlock / kRate;
            std::printf ("R04 | back to %.0f %%, %.0f ms | %.2f s | %.2f s\n", feedback, ms, last, limit);
            CAPTURE (feedback, ms, last, limit);
            CHECK (last <= limit);
        }
}

TEST_CASE ("R05 True silence, 60 s after the phrase", "[R05]")
{
    for (const auto& [name, more] : std::vector<Setting> { { "Wear 100", { { Id::Wear, 100.0 } } },
                                                           { "Wear 0", {} },
                                                           { "Wear, Drive, Wobble 100", { { Id::Wear, 100.0 }, { Id::Drive, 100.0 }, { Id::Wobble, 100.0 } } } })
    {
        const auto phrase = tools::makeSource (tools::Source::Phrase, kRate, 5.0);
        Engine engine;
        configure (engine, clean (more));
        configure (engine, { { Id::Time, 100.0 }, { Id::Feedback, 95.0 } });
        engine.prepare (kRate, kBlock);
        std::array<std::vector<float>, 2> block { std::vector<float> (kBlock), std::vector<float> (kBlock) };
        double peak = 0.0;
        for (std::size_t start = 0; start < static_cast<std::size_t> (65.0 * kRate); start += kBlock)
        {
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < kBlock; ++i)
                    block[c][i] = start + i < phrase.frames() ? phrase.channels[c][start + i] : 0.0f;
            run (engine, block);
            if (start >= static_cast<std::size_t> (64.0 * kRate))
                for (const auto& channel : block)
                    for (const float x : channel)
                        peak = std::max (peak, static_cast<double> (std::abs (x)));
        }
        std::printf ("R05 | %s | %.1f dBFS | -120\n", name, dbfs (peak));
        CAPTURE (name, dbfs (peak));
        CHECK (dbfs (peak) < -120.0);
    }
}

TEST_CASE ("R06 No DC builds up", "[R06]")
{
    // Asymmetric sine: a sine and its second harmonic, peak at -6 dBFS, with no DC of its own; then the same wave
    // standing on a constant, which the loop must reject.
    // R06 is written for Drive 100 %: there the worst second counts. At Drive 0 the clip itself does the bending, and a
    // loop at 125 % never repeats itself exactly: its waveform wanders under 1 Hz, seen as a mean that changes sign
    // from one second to the next. What must not exist is a constant, so the whole minute is averaged; the worst
    // second is printed too.
    for (const double drive : { 100.0, 0.0 })
        for (const double hz : { 60.0, 220.0, 997.0 })
            for (const double offset : { 0.0, 0.2 })
            {
                Engine engine;
                configure (engine, clean ({ { Id::Drive, drive }, { Id::Feedback, 125.0 } }));
                engine.prepare (kRate, kBlock);
                std::array<std::vector<float>, 2> block { std::vector<float> (kBlock), std::vector<float> (kBlock) };
                constexpr double kPeak = 1.7601725; // of sin a + 0.76 cos 2a, reached downwards
                const auto total = static_cast<std::size_t> (60.0 * kRate);
                double sum = 0.0, worst = 0.0, whole = 0.0;
                int seconds = 0;
                std::size_t counted = 0;
                for (std::size_t start = 0; start < total; start += kBlock)
                {
                    for (std::size_t i = 0; i < kBlock; ++i)
                    {
                        const double a = 2.0 * std::numbers::pi * hz * static_cast<double> (start + i) / kRate;
                        const double x = (0.5 - offset) * (std::sin (a) + 0.7601725 * std::cos (2.0 * a)) / kPeak + offset;
                        block[0][i] = block[1][i] = static_cast<float> (x);
                    }
                    run (engine, block);
                    // Each whole second, from the second one: the effect alone, since Mix is at 100 %.
                    for (const float x : block[0])
                    {
                        sum += static_cast<double> (x);
                        if (++counted == static_cast<std::size_t> (kRate))
                        {
                            if (start > static_cast<std::size_t> (2.0 * kRate))
                            {
                                worst = std::max (worst, std::abs (sum / kRate));
                                whole += sum / kRate;
                                ++seconds;
                            }
                            sum = 0.0;
                            counted = 0;
                        }
                    }
                }
                std::printf ("R06 | Drive %.0f, %.0f Hz, input offset %.1f | worst second %.1f, whole minute %.1f dBFS | -60\n", drive, hz, offset,
                             dbfs (worst), dbfs (std::abs (whole / seconds)));
                CAPTURE (drive, hz, offset, dbfs (worst), dbfs (std::abs (whole / seconds)));
                CHECK (dbfs (drive > 0.0 ? worst : std::abs (whole / seconds)) < -60.0);
            }
}

namespace
{
void boundedEnergy (const Setting& setting, double rate, double seconds, double timeMs)
{
    Engine engine;
    configure (engine, clean (setting.values));
    configure (engine, { { Id::Feedback, 125.0 }, { Id::Time, timeMs } });
    engine.prepare (rate, kBlock);
    std::array<std::vector<float>, 2> block { std::vector<float> (kBlock), std::vector<float> (kBlock) };
    std::uint32_t seed = 1;
    float peak = 0.0f;
    bool finite = true;
    for (double done = 0.0; done < seconds * rate; done += kBlock)
    {
        for (auto& channel : block)
            for (auto& x : channel)
            {
                seed = seed * 1664525u + 1013904223u;
                x = static_cast<float> (static_cast<std::int32_t> (seed)) / 2147483648.0f;
            }
        run (engine, block);
        for (const auto& channel : block)
            for (const float x : channel)
            {
                peak = std::max (peak, std::abs (x));
                finite = finite && std::isfinite (x);
            }
    }
    const double level = dbfs (static_cast<double> (peak));
    std::printf ("R07 | %s, %.0f Hz, %.0f ms, %.0f s | %.2f dBFS | +6\n", setting.name, rate, timeMs, seconds, level);
    CAPTURE (setting.name, rate, level);
    CHECK (finite);
    CHECK (level <= 6.0);
}
} // namespace

// Ten minutes of signal each: one test per setting, so that ctest runs them side by side.
TEST_CASE ("R07 Bounded energy for 10 min, neutral", "[R07][neutral]") { boundedEnergy (loopSettings()[0], kRate, 600.0, 375.0); }
TEST_CASE ("R07 Bounded energy for 10 min, Drive 100", "[R07][drive]") { boundedEnergy (loopSettings()[1], kRate, 600.0, 375.0); }
TEST_CASE ("R07 Bounded energy for 10 min, all at once", "[R07][all]") { boundedEnergy (loopSettings()[6], kRate, 600.0, 375.0); }
TEST_CASE ("R07 Bounded energy for 10 min, Wobble 100 at 20 ms", "[R07][wobble]") { boundedEnergy (loopSettings()[3], kRate, 600.0, 20.0); }

TEST_CASE ("R07 Bounded energy at every other rate, 30 s", "[R07][rates]")
{
    for (const double rate : { 44100.0, 88200.0, 96000.0, 192000.0 })
        for (const std::size_t setting : { std::size_t { 0 }, std::size_t { 1 } })
            boundedEnergy (loopSettings()[setting], rate, 30.0, 375.0);
}

TEST_CASE ("The loop gives nothing back above its input at 100 %, at any frequency", "[stability]")
{
    // A quiet impulse that goes round for 80 s: with every stage at a gain of 1 at most, its energy never grows.
    // A moving head squeezes and stretches time, so the energy swings with Wobble: it is summed over 20 s:
    // three full swings, and exactly 1000 repeats.
    // At 96 kHz the loop is heard as it is: at 48 kHz the conversion that follows it would add a ripple of its own
    // near 24 kHz.
    constexpr double kLoopRate = 96000.0;
    constexpr int kSpanBlocks = 15000;
    for (const auto& setting : loopSettings())
    {
        Engine engine;
        configure (engine, clean (setting.values));
        configure (engine, { { Id::Time, 20.0 }, { Id::Feedback, 100.0 } });
        engine.prepare (kLoopRate, kBlock);
        std::array<std::vector<float>, 2> block { std::vector<float> (kBlock), std::vector<float> (kBlock) };
        block[0][0] = 0.001f;
        std::array<double, 4> energy {};
        for (auto& span : energy)
            for (int b = 0; b < kSpanBlocks; ++b)
            {
                run (engine, block);
                for (float& x : block[0])
                {
                    span += static_cast<double> (x) * static_cast<double> (x);
                    x = 0.0f;
                }
            }
        for (std::size_t i = 1; i < energy.size(); ++i)
        {
            CAPTURE (setting.name, i, energy[i - 1], energy[i]);
            CHECK (energy[i] <= energy[i - 1]);
        }
    }
}
