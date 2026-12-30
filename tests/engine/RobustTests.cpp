// SPDX-License-Identifier: AGPL-3.0-only
// What a host can throw at the engine: R20 to R22 and R25 at the ends of the sample rates and block sizes, wild samples,
// and ten minutes of random settings at each rate. Prints "CNVS-24 | case | measure | limit".
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <limits>
#include <memory>
#include <new>
#include <numbers>
#include <random>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AllocationGuard.h"
#include "AudioThread.h"
#include "Engine.h"
#include "Loudness.h"
#include "Sources.h"

using namespace converse;
using params::Id;
using Values = std::vector<std::pair<Id, double>>;
using Channels = std::array<std::vector<float>, 2>;

namespace
{
constexpr std::array kModes { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
constexpr std::array kEffects { "Off", "Phaser", "Filter", "Shift", "Pitch" };
constexpr float kNan = std::numeric_limits<float>::quiet_NaN(), kInf = std::numeric_limits<float>::infinity();
constexpr int kLongestBlock = 2048;

void run (Engine& engine, Channels& x, std::size_t from, int count)
{
    const std::array<float*, 2> p { x[0].data() + from, x[1].data() + from };
    const tools::AudioThread audio;
    engine.process (p.data(), 2, p.data(), 2, count);
}

// `size` gives the length of the next block.
template <typename Size>
void play (Engine& engine, Channels& x, std::size_t from, std::size_t to, Size&& size)
{
    while (from < to)
    {
        const int n = static_cast<int> (std::min (to - from, static_cast<std::size_t> (size())));
        run (engine, x, from, n);
        from += static_cast<std::size_t> (n);
    }
}

constexpr auto k128 = [] { return 128; };

Channels source (tools::Source kind, double rate, double seconds)
{
    const auto s = tools::makeSource (kind, rate, seconds);
    return { s.channels[0], s.channels[s.channels.size() - 1] };
}

void set (Engine& engine, const Values& values)
{
    for (const auto& [id, value] : values)
        engine.setParameter (id, value);
}

// Everything that draws, wears and moves, one effect of Motion per call.
Values busy (int mode, int effect)
{
    return { { Id::Mode, mode }, { Id::MotionType, effect }, { Id::MotionPlace, mode % 2 }, { Id::Stereo, (mode + effect) % 3 }, { Id::Mix, 70.0 },
             { Id::Time, 137.0 }, { Id::Feedback, 90.0 }, { Id::Drive, 60.0 }, { Id::Wear, 70.0 }, { Id::Wobble, 80.0 }, { Id::LowCut, 90.0 },
             { Id::HighCut, 9000.0 }, { Id::Width, 140.0 }, { Id::Duck, 40.0 } };
}

bool sameBits (const Channels& a, const Channels& b)
{
    for (std::size_t c = 0; c < 2; ++c)
        if (! std::equal (a[c].begin(), a[c].end(), b[c].begin(), b[c].end(), [] (float x, float y) { return std::bit_cast<std::uint32_t> (x) == std::bit_cast<std::uint32_t> (y); }))
            return false;
    return true;
}

double peak (const Channels& x, std::size_t from, std::size_t to)
{
    double most = 0.0;
    for (const auto& channel : x)
        for (std::size_t n = from; n < to; ++n)
            most = std::isfinite (channel[n]) ? std::max (most, std::abs (static_cast<double> (channel[n]))) : std::numeric_limits<double>::infinity();
    return most;
}

double lufs (const Channels& x, double rate, double fromSeconds, double toSeconds)
{
    tools::AudioBuffer part { rate, {} };
    for (const auto& c : x)
        part.channels.emplace_back (c.begin() + static_cast<std::ptrdiff_t> (fromSeconds * rate), c.begin() + static_cast<std::ptrdiff_t> (toSeconds * rate));
    return tools::integratedLufs (part);
}

void sameBlocks (double rate)
{
    const auto phrase = source (tools::Source::Phrase, rate, 1.5);
    const std::size_t frames = phrase[0].size();
    int compared = 0;
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
        {
            Engine engine;
            set (engine, busy (mode, effect));
            engine.prepare (rate, kLongestBlock);
            auto reference = phrase;
            play (engine, reference, 0, frames, k128);
            CAPTURE (rate, kModes[static_cast<std::size_t> (mode)], kEffects[static_cast<std::size_t> (effect)]);
            REQUIRE (peak (reference, frames / 2, frames) > 0.01);
            CHECK_FALSE (sameBits (reference, phrase));

            // The same engine after reset(), whatever it was in the middle of: R21 with R20.
            std::mt19937 rng (7);
            std::uniform_int_distribution<int> any (1, kLongestBlock);
            const auto again = [&] (auto&& size)
            {
                set (engine, { { Id::Mode, (mode + 1) % 5 }, { Id::Time, 900.0 }, { Id::Stereo, 1.0 }, { Id::MotionType, (effect + 1) % 5 } });
                auto other = phrase;
                play (engine, other, 0, static_cast<std::size_t> (0.02 * rate), k128); // stops inside a crossfade
                set (engine, busy (mode, effect));
                engine.reset();
                other = phrase;
                play (engine, other, 0, frames, size);
                ++compared;
                return sameBits (reference, other);
            };
            CHECK (again ([] { return 1; }));
            CHECK (again ([] { return kLongestBlock; }));
            CHECK (again ([&] { return any (rng); }));
        }
    std::printf ("CNVS-24 | R20 R21, %.1f kHz | %d renders the same, bit for bit | all\n", rate / 1000.0, compared);
}

// Ten minutes of what no one would do on purpose, always the same for a given rate.
void tenMinutes (double rate)
{
    std::mt19937 rng (static_cast<unsigned> (rate));
    std::uniform_real_distribution<double> unit (0.0, 1.0);
    const auto chance = [&] (double p) { return unit (rng) < p; };
    const auto upTo = [&] (int n) { return static_cast<int> (unit (rng) * n) % n; };

    Engine engine;
    engine.prepare (rate, kLongestBlock);
    std::array<std::vector<float>, 6> memory; // two inputs, two outputs, two side-chains
    for (auto& m : memory)
        m.resize (static_cast<std::size_t> (kLongestBlock));

    const auto gainNow = [&] { return engine.parameter (Id::Bypass) >= 0.5 ? 1.0 : std::pow (10.0, engine.parameter (Id::Output) / 20.0); };
    std::deque<std::pair<long long, double>> gains { { 0, gainNow() } }; // Output glides for 20 ms: the loudest of late counts
    const auto glide = static_cast<long long> (0.025 * rate);
    const long long total = static_cast<long long> (600.0 * rate);
    long long done = 0, bad = 0, changes = 0, blocks = 0;
    double worst = 0.0, phase = 0.0;
    int kind = 0, ins = 2, outs = 2, sides = 0;
    while (done < total)
    {
        if (chance (0.02))
            kind = upTo (6);
        if (chance (0.003))
        {
            ins = 1 + upTo (2);
            outs = 1 + upTo (2);
            sides = upTo (3);
        }
        const int count = chance (0.3) ? 1 + upTo (64) : 1 + upTo (kLongestBlock);
        for (int n = 0; n < count; ++n)
        {
            phase += 220.0 / rate;
            for (std::size_t c = 0; c < memory.size(); ++c)
            {
                const double noise = 2.0 * unit (rng) - 1.0;
                double x = 0.0;
                switch (kind)
                {
                    case 1: x = noise; break;
                    case 2: x = 0.5 * std::sin (2.0 * std::numbers::pi * phase); break;
                    case 3: x = n % 997 == 0 ? 1.0 : 0.0; break;
                    case 4: x = noise * 1.0e-39; break; // denormal
                    case 5: x = std::sin (2.0 * std::numbers::pi * phase) > 0.0 ? 1.0 : -0.3; break;
                    default: break;
                }
                memory[c][static_cast<std::size_t> (n)] = static_cast<float> (x);
            }
        }
        if (chance (0.01))
            memory[static_cast<std::size_t> (2 * upTo (3) % 6)][static_cast<std::size_t> (upTo (count))] = std::array { kNan, kInf, -kInf, 1.0e30f }[static_cast<std::size_t> (upTo (4))];

        const bool inPlace = chance (0.5);
        const std::array<const float*, 2> in { memory[0].data(), memory[1].data() }, side { memory[4].data(), chance (0.05) ? nullptr : memory[5].data() };
        const std::array<float*, 2> out { inPlace ? memory[0].data() : memory[2].data(), inPlace ? memory[1].data() : memory[3].data() };
        std::array<std::vector<float>, 2> dry;
        for (std::size_t c = 0; c < 2; ++c)
            dry[c].assign (in[ins == 2 ? c : 0], in[ins == 2 ? c : 0] + count);

        {
            const tools::AudioThread audio;
            if (chance (0.2))
                for (int k = 1 + upTo (chance (0.1) ? 33 : 3); k > 0; --k, ++changes)
                {
                    const auto id = static_cast<Id> (upTo (static_cast<int> (params::kCount)));
                    const auto& info = params::info (id);
                    double value = info.min + unit (rng) * (info.max - info.min);
                    if (chance (0.2))
                        value = chance (0.5) ? info.min : info.max;
                    if (chance (0.02))
                        value = std::array { 1.0e300, -1.0e300, std::nan (""), std::numeric_limits<double>::infinity() }[static_cast<std::size_t> (upTo (4))];
                    if (id != Id::Bypass || chance (0.1))
                        engine.setParameter (id, value);
                }
            if (engine.parameter (Id::Bypass) >= 0.5 && chance (0.05))
                engine.setParameter (Id::Bypass, 0.0);
            if (chance (0.02))
                engine.setTempo (chance (0.2) ? std::nan ("") : 20.0 + 500.0 * unit (rng));
            if (chance (0.0005))
                engine.reset();
            engine.process (in.data(), ins, out.data(), outs, count, sides > 0 ? side.data() : nullptr, sides);
            const float reduction = engine.takeDuckReductionDb();
            bad += ! (reduction >= 0.0f && reduction <= 24.1f);
        }
        gains.emplace_back (done, gainNow());
        while (gains.size() > 1 && gains[1].first + glide < done)
            gains.pop_front();
        double gain = 0.0;
        for (const auto& g : gains)
            gain = std::max (gain, g.second);

        // Mix goes from the dry sound to the effect, which never passes +6 dBFS (R07). Ducking only lowers.
        for (int ch = 0; ch < outs; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            for (std::size_t n = 0; n < static_cast<std::size_t> (count); ++n)
            {
                const double x = std::isfinite (dry[c][n]) ? std::abs (static_cast<double> (dry[c][n])) : 0.0, y = std::abs (static_cast<double> (out[c][n]));
                const double limit = gain * std::max (x, 1.99527);
                bad += ! (y <= limit * 1.00001);
                worst = std::isfinite (y) && x <= 1.0 ? std::max (worst, y / gain) : worst;
            }
        }
        done += count;
        ++blocks;
    }
    std::printf ("CNVS-24 | ten minutes at %.1f kHz, %lld blocks, %lld changes | %lld samples out of bounds, peak %.2f before Output | 0, 2.00\n", rate / 1000.0,
                 blocks, changes, bad, worst);
    CHECK (bad == 0);
    CHECK (worst > 1.0); // it did play

    // And it comes back: once the echo is over, it plays as a new one would.
    const auto phrase = source (tools::Source::Phrase, rate, 2.0);
    const std::size_t rest = static_cast<std::size_t> (8.0 * rate);
    Channels after, fresh = phrase;
    for (std::size_t c = 0; c < 2; ++c)
    {
        after[c].assign (rest, 0.0f);
        after[c].insert (after[c].end(), phrase[c].begin(), phrase[c].end());
    }
    Engine other;
    for (auto* const e : { &engine, &other })
    {
        for (const auto& info : params::kAll)
            e->setParameter (*params::idOf (info.id), info.def);
        set (*e, { { Id::Mode, 0.0 }, { Id::Feedback, 0.0 }, { Id::Mix, 100.0 }, { Id::Wobble, 0.0 } });
        e->setTempo (120.0);
    }
    other.prepare (rate, 128);
    play (other, fresh, 0, fresh[0].size(), k128);
    play (engine, after, 0, after[0].size(), k128);
    double error = 0.0;
    for (std::size_t n = 0; n < fresh[0].size(); ++n)
        error = std::max (error, std::abs (static_cast<double> (after[0][rest + n] - fresh[0][n])));
    CHECK (peak (fresh, 0, fresh[0].size()) > 0.05);
    CHECK (error < 1.0e-4); // -80 dBFS
}
} // namespace

TEST_CASE ("The guard of R25 sees what is allocated on the audio thread, and nothing else", "[R25]")
{
    // Keep the witness observable in optimized builds, even when a new-expression could be elided.
    (void) tests::takeAudioAllocations();
    void* volatile outside = ::operator new (100);
    ::operator delete (outside);
    CHECK (tests::takeAudioAllocations() == 0);
    {
        const tools::AudioThread audio;
        void* volatile first = ::operator new (100);
        void* volatile second = ::operator new (100);
        ::operator delete (first);
        ::operator delete (second);
    }
    CHECK (tests::takeAudioAllocations() == 4); // two taken, two given back
}

TEST_CASE ("R20 R21 44.1 kHz", "[R20][R21]") { sameBlocks (44100.0); }
TEST_CASE ("R20 R21 96 kHz", "[R20][R21]") { sameBlocks (96000.0); }
TEST_CASE ("R20 R21 192 kHz", "[R20][R21]") { sameBlocks (192000.0); }

TEST_CASE ("Ten minutes of random settings at 44.1 kHz", "[robust]") { tenMinutes (44100.0); }
TEST_CASE ("Ten minutes of random settings at 48 kHz", "[robust]") { tenMinutes (48000.0); }
TEST_CASE ("Ten minutes of random settings at 88.2 kHz", "[robust]") { tenMinutes (88200.0); }
TEST_CASE ("Ten minutes of random settings at 96 kHz", "[robust]") { tenMinutes (96000.0); }
TEST_CASE ("Ten minutes of random settings at 176.4 kHz", "[robust]") { tenMinutes (176400.0); }
TEST_CASE ("Ten minutes of random settings at 192 kHz", "[robust]") { tenMinutes (192000.0); }

TEST_CASE ("Preparing again, at another rate and back, leaves nothing behind", "[R21]")
{
    const auto phrase = source (tools::Source::Phrase, 44100.0, 1.0);
    for (int mode = 0; mode < 5; ++mode)
    {
        Engine used, fresh;
        for (auto* const e : { &used, &fresh })
            set (*e, busy (mode, mode));
        used.prepare (192000.0, 64);
        auto a = phrase;
        play (used, a, 0, a[0].size(), k128);
        used.prepare (44100.0, 2048);
        fresh.prepare (44100.0, 2048);
        a = phrase;
        auto b = phrase;
        play (used, a, 0, a[0].size(), k128);
        play (fresh, b, 0, b[0].size(), k128);
        CAPTURE (mode);
        CHECK (sameBits (a, b));
    }
}

// The echoes from before are gone, and the line takes a few repeats to fill again: that is not a jump. So the sound that
// comes back is compared with an engine that never stopped, but whose old echo has died away. What a level correction
// starting again from nothing would change shows up here. Wobble is off: with it, an engine that never stops already varies
// by up to 1.6 LU on this pad, from one moment to the next (docs/adr/0010).
TEST_CASE ("R22 No jump when the sound comes back after a prepare, a reset or a session opened again", "[R22]")
{
    constexpr double kRate = 48000.0, kCut = 4.0, kEnd = 8.0;
    const auto pad = source (tools::Source::Pad, kRate, kEnd);
    const auto cut = static_cast<std::size_t> (kCut * kRate);
    double worst = 0.0;
    for (int mode = 0; mode < 5; ++mode)
        for (const double drive : { 20.0, 100.0 })
        {
            const auto resumed = [&] (int how)
            {
                auto engine = std::make_unique<Engine>();
                set (*engine, { { Id::Mode, mode }, { Id::Drive, drive }, { Id::Wobble, 0.0 } });
                engine->prepare (kRate, 128);
                auto y = pad;
                play (*engine, y, 0, cut, k128);
                if (how == 0)
                {
                    const double feedback = engine->parameter (Id::Feedback);
                    Channels quiet;
                    for (auto& c : quiet)
                        c.assign (3 * 48000, 0.0f);
                    engine->setParameter (Id::Feedback, 0.0);
                    play (*engine, quiet, 0, quiet[0].size() - 9600, k128);
                    engine->setParameter (Id::Feedback, feedback);
                    play (*engine, quiet, quiet[0].size() - 9600, quiet[0].size(), k128);
                    CHECK (peak (quiet, quiet[0].size() - 9600, quiet[0].size()) < 1.0e-4);
                }
                if (how == 1)
                    engine->reset();
                if (how == 2)
                    engine->prepare (kRate, 128);
                if (how == 3)
                {
                    auto opened = std::make_unique<Engine>();
                    opened->prepare (kRate, 128); // some hosts prepare first and restore the state after
                    for (const auto& info : params::kAll)
                        opened->setParameter (*params::idOf (info.id), engine->parameter (*params::idOf (info.id)));
                    engine = std::move (opened);
                }
                play (*engine, y, cut, y[0].size(), k128);
                return lufs (y, kRate, kCut + 1.0, kEnd);
            };
            const double kept = resumed (0);
            CHECK (kept > -40.0);
            for (int how = 1; how <= 3; ++how)
            {
                const double apart = resumed (how) - kept;
                worst = std::max (worst, std::abs (apart));
                CAPTURE (mode, drive, how, kept, apart);
                CHECK (std::abs (apart) <= 0.5);
            }
        }
    std::printf ("CNVS-24 | R22 at Wobble 0, one second after the sound comes back | %.2f LU at most | 0.5\n", worst);
}

TEST_CASE ("All that reset takes away is the echo of before", "[R22]")
{
    // Clean without Drive, Wear or Wobble is linear: the sound that went on is the one that started again, plus the old echo alone.
    constexpr double kRate = 48000.0;
    const auto pad = source (tools::Source::Pad, kRate, 8.0);
    constexpr std::size_t kCut = 4 * 48000;
    const auto render = [&] (bool reset, bool silent)
    {
        Engine engine;
        set (engine, { { Id::Mode, 0.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } });
        engine.prepare (kRate, 128);
        auto y = pad;
        for (auto& c : y)
            for (float& x : c)
                x *= 0.1f; // under the knees
        if (silent)
            for (auto& c : y)
                std::fill (c.begin() + kCut, c.end(), 0.0f);
        play (engine, y, 0, kCut, k128);
        if (reset)
            engine.reset();
        play (engine, y, kCut, y[0].size(), k128);
        return y;
    };
    const auto kept = render (false, false), again = render (true, false), old = render (false, true);
    double error = 0.0;
    for (std::size_t n = kCut; n < kept[0].size(); ++n)
        error = std::max (error, std::abs (static_cast<double> (kept[0][n]) - static_cast<double> (again[0][n]) - static_cast<double> (old[0][n])));
    CHECK (peak (old, kCut, kCut + 48000) > 1.0e-3);
    CHECK (error < 1.0e-6);
}

TEST_CASE ("Samples that are not numbers count as silence, in every mode and effect", "[robust]")
{
    constexpr double kRate = 48000.0;
    auto broken = source (tools::Source::Phrase, kRate, 2.0), clean = broken;
    std::mt19937 rng (3);
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t n = 0; n < broken[c].size(); ++n)
            if (rng() % 50 == 0 || (n > 30000 && n < 31000))
            {
                broken[c][n] = std::array { kNan, kInf, -kInf }[rng() % 3];
                clean[c][n] = 0.0f;
            }
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
        {
            const auto render = [&] (Channels x)
            {
                Engine engine;
                set (engine, busy (mode, effect));
                engine.prepare (kRate, 128);
                play (engine, x, 0, x[0].size(), k128);
                return x;
            };
            const auto a = render (broken);
            CAPTURE (mode, effect);
            CHECK (peak (a, 0, a[0].size()) < 2.0);
            CHECK (sameBits (a, render (clean)));
        }
}

TEST_CASE ("A burst far above full scale leaves no trace once the echo is over", "[robust]")
{
    constexpr double kRate = 48000.0;
    const auto phrase = source (tools::Source::Phrase, kRate, 2.0);
    double worst = 0.0;
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
            for (const float loud : { 1.0e6f, std::numeric_limits<float>::max() })
            {
                std::array<double, 2> heard {};
                for (std::size_t burst = 0; burst < 2; ++burst)
                {
                    Engine engine;
                    auto values = busy (mode, effect);
                    values.insert (values.end(), { { Id::Feedback, 125.0 }, { Id::Mix, 100.0 } });
                    set (engine, values);
                    engine.prepare (kRate, 128);
                    Channels x;
                    for (auto& c : x)
                    {
                        c.assign (static_cast<std::size_t> (10.0 * kRate), 0.0f);
                        if (burst == 1)
                            for (std::size_t n = 0; n < 4800; ++n)
                                c[n] = n % 2 == 0 ? loud : -loud;
                    }
                    for (std::size_t c = 0; c < 2; ++c)
                        std::copy (phrase[c].begin(), phrase[c].end(), x[c].end() - static_cast<std::ptrdiff_t> (phrase[c].size()));
                    play (engine, x, 0, 48000, k128);
                    engine.setParameter (Id::Feedback, 0.0);
                    play (engine, x, 48000, x[0].size(), k128);
                    CAPTURE (mode, effect, loud, burst);
                    CHECK (peak (x, 4800, x[0].size()) <= 1.99527);
                    CHECK (peak (x, 6 * 48000, 7 * 48000) < 3.2e-5); // -90 dBFS
                    heard[burst] = lufs (x, kRate, 8.0, 10.0);
                }
                CAPTURE (mode, effect, loud, heard[0], heard[1]);
                CHECK (std::abs (heard[1] - heard[0]) < 0.5);
                worst = std::max (worst, std::abs (heard[1] - heard[0]));
            }
    std::printf ("CNVS-24 | phrase after a burst up to 3e38 | %.2f LU from the same without it | 0.5\n", worst);
}

TEST_CASE ("Denormals: none comes out of a dying echo, and the mode of the host is left as it was", "[robust]")
{
    constexpr double kRate = 48000.0;
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
        {
            Engine engine;
            auto values = busy (mode, effect);
            values.insert (values.end(), { { Id::Feedback, 60.0 }, { Id::Mix, 100.0 }, { Id::Duck, 0.0 } });
            set (engine, values);
            engine.prepare (kRate, 128);
            auto x = source (tools::Source::Snare, kRate, 0.2);
            for (auto& c : x)
                c.resize (static_cast<std::size_t> (30.0 * kRate), 1.0e-40f);
            play (engine, x, 0, x[0].size(), k128);
            long long small = 0;
            for (const auto& c : x)
                small += std::count_if (c.begin(), c.end(), [] (float y) { return std::fpclassify (y) == FP_SUBNORMAL; });
            CAPTURE (mode, effect);
            CHECK (small == 0);
        }
    volatile float tiny = std::numeric_limits<float>::min();
    CHECK (tiny * 0.5f > 0.0f); // still exact outside process()
}

TEST_CASE ("Rates beyond the ones promised still play, bounded", "[robust]")
{
    for (const double rate : { 22050.0, 32000.0, 384000.0 })
        for (int mode = 0; mode < 5; ++mode)
        {
            Engine engine;
            set (engine, busy (mode, 4));
            engine.setParameter (Id::Time, 20.0);
            engine.setParameter (Id::Feedback, 125.0);
            engine.prepare (rate, 128);
            auto x = source (tools::Source::Drums, rate, 2.0);
            play (engine, x, 0, x[0].size(), k128);
            CAPTURE (rate, mode);
            CHECK (peak (x, x[0].size() / 2, x[0].size()) > 0.01);
            CHECK (peak (x, 0, x[0].size()) < 2.0);
        }
}
