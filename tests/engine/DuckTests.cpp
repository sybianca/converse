// SPDX-License-Identifier: AGPL-3.0-only
// Ducking: R16 to R19, then what the documents add: Dry, Bypass, Release up to 3 000 ms, block size, clicks.
// Each case prints "requirement | case | measure | limit".
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Ducker.h"
#include "Engine.h"
#include "RenderCore.h"
#include "Sources.h"
#include "confine/Ducker.h" // the reference, to the byte: see THIRD_PARTY.md

using namespace converse;
using params::Id;
using tools::AudioBuffer;
using Values = std::vector<std::pair<Id, double>>;

namespace
{
constexpr double kRate = 48000.0;
constexpr std::array kModes { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
const char* modeName (int mode) { return kModes[static_cast<std::size_t> (mode)]; }

std::size_t at (double seconds, double rate = kRate) { return static_cast<std::size_t> (std::llround (seconds * rate)); }

AudioBuffer tone (double hz, double peakDb, double from, double to, double seconds, int channels = 2)
{
    AudioBuffer x { kRate, std::vector<std::vector<float>> (static_cast<std::size_t> (channels), std::vector<float> (at (seconds), 0.0f)) };
    const double peak = std::pow (10.0, peakDb / 20.0);
    for (auto& c : x.channels)
        for (std::size_t i = at (from); i < std::min (at (to), c.size()); ++i)
            c[i] = static_cast<float> (peak * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / kRate));
    return x;
}

AudioBuffer render (const AudioBuffer& in, const Values& values, const AudioBuffer& side = {}, int block = 128,
                    const std::vector<tools::RenderSettings::Change>& changes = {})
{
    tools::RenderSettings s;
    s.values = values;
    s.side = side;
    s.blockSize = block;
    s.changes = changes;
    return tools::render (in, s);
}

double power (const AudioBuffer& x, double from, double to)
{
    double sum = 0.0;
    for (const auto& c : x.channels)
        for (std::size_t i = at (from); i < at (to); ++i)
            sum += static_cast<double> (c[i]) * c[i];
    return sum / static_cast<double> (x.channels.size() * (at (to) - at (from)));
}

// What ducking does to the level, against the same render without it. Never compares silence.
double changeDb (const AudioBuffer& ducked, const AudioBuffer& plain, double from, double to)
{
    REQUIRE (power (plain, from, to) > 1e-8); // -80 dBFS
    return 10.0 * std::log10 (power (ducked, from, to) / power (plain, from, to) + 1e-30);
}

bool sameFrom (const AudioBuffer& a, const AudioBuffer& b, double from)
{
    for (std::size_t c = 0; c < a.channels.size(); ++c)
        if (! std::equal (a.channels[c].begin() + static_cast<std::ptrdiff_t> (at (from)), a.channels[c].end(),
                          b.channels[c].begin() + static_cast<std::ptrdiff_t> (at (from))))
            return false;
    return true;
}

Values with (Values v, const Values& more)
{
    v.insert (v.end(), more.begin(), more.end());
    return v;
}

// An echo that goes on by itself after a short hit, so that its level only moves with the ducking.
const Values kLongEcho { { Id::Mode, 0 }, { Id::Mix, 100 }, { Id::Time, 50 }, { Id::Feedback, 99 }, { Id::Drive, 0 }, { Id::Wear, 0 }, { Id::Wobble, 0 } };
const Values kSidechain { { Id::Duck, 100 }, { Id::DuckSource, 1 } };
constexpr double kThresholdDb = -18.0;
} // namespace

TEST_CASE ("R16 Same gains as the Ducker of Confine", "[R16][duck]")
{
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        const auto phrase = tools::makeSource (tools::Source::Phrase, rate, 6.0), drums = tools::makeSource (tools::Source::Drums, rate, 6.0);
        Ducker ours;
        confine::Ducker reference;
        std::array<double, 4> now { 100.0, 40.0, -18.0, 150.0 };
        ours.prepare (rate, now[0], now[1], now[2], now[3]);
        reference.prepare (rate, now[0], now[1], now[2], now[3]);
        constexpr std::array kBlocks { 1, 32, 128, 517, 2048 };
        constexpr std::array kReleases { 10.0, 150.0, 1000.0, 2000.0, 3000.0 };
        std::size_t different = 0, moving = 0, n = 0, turn = 0;
        float deepest = 1.0f, previous = 1.0f;
        while (n < phrase.frames())
        {
            // Every block brings new settings, now and then none, zero included.
            if (turn % 3 != 2)
                now = { static_cast<double> ((turn * 37) % 101), static_cast<double> ((turn * 53) % 101), -60.0 + static_cast<double> ((turn * 17) % 61),
                        kReleases[(turn / 40) % kReleases.size()] };
            ours.setTargets (now[0], now[1], now[2], now[3]);
            reference.setTargets (now[0], now[1], now[2], now[3]);
            const auto& key = (turn / 100) % 2 == 0 ? phrase : drums;
            for (const auto end = std::min (phrase.frames(), n + static_cast<std::size_t> (kBlocks[turn % kBlocks.size()])); n < end; ++n)
            {
                const auto a = ours.next (key.channels[0][n], key.channels[1][n]);
                const auto b = reference.next (key.channels[0][n], key.channels[1][n]);
                different += std::memcmp (&a.effect, &b.effect, sizeof (float)) != 0 || std::memcmp (&a.dry, &b.dry, sizeof (float)) != 0;
                moving += a.effect != previous;
                previous = a.effect;
                deepest = std::min (deepest, a.effect);
            }
            ++turn;
        }
        std::printf ("R16 | %.1f kHz, moving settings | %zu gains differ out of %zu, %.0f %% of them moving | 0\n", rate / 1000.0, different, n,
                     100.0 * static_cast<double> (moving) / static_cast<double> (n));
        CAPTURE (rate);
        CHECK (different == 0);
        CHECK (ours.takeDeepestDb() == reference.takeDeepestDb());
        CHECK (moving > n / 4);
        CHECK (deepest < 0.2f);
    }
}

TEST_CASE ("R17 At 0 %, ducking leaves no trace", "[R17][duck]")
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, kRate, 4.0), drums = tools::makeSource (tools::Source::Drums, kRate, 4.0);
    for (int mode = 0; mode < 5; ++mode)
        for (const double stereo : { 0.0, 1.0, 2.0 })
        {
            const Values base { { Id::Mode, mode }, { Id::Stereo, stereo }, { Id::Width, 130 } };
            const auto plain = render (phrase, base);
            for (const double source : { 0.0, 1.0 })
                for (const double threshold : { -60.0, -18.0 })
                {
                    CAPTURE (mode, stereo, source, threshold);
                    const auto other = render (phrase, with (base, { { Id::DuckSource, source }, { Id::DuckThreshold, threshold }, { Id::DuckRelease, 3000 } }), drums);
                    CHECK ((other.channels == plain.channels));
                }
            CHECK (power (plain, 0.0, 4.0) > 1e-5);
            CHECK ((plain.channels != phrase.channels));
        }
    std::printf ("R17 | 5 modes, 3 stereo settings, both sources, two thresholds | same samples | bit for bit\n");
}

TEST_CASE ("R18 Ducking stays out of the loop", "[R18][duck]")
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, kRate, 8.0);
    for (int mode = 0; mode < 5; ++mode)
        for (const double stereo : { 0.0, 1.0, 2.0 })
        {
            CAPTURE (mode, stereo);
            const Values base { { Id::Mode, mode }, { Id::Stereo, stereo }, { Id::Mix, 100 }, { Id::Feedback, 90 } };
            const auto plain = render (phrase, base);
            // Effect at 100 % for two seconds, held down by a side-chain that never stops.
            const auto ducked = render (phrase, with (base, { { Id::DuckSource, 1 } }), tone (100.0, -6.0, 0.0, 8.0, 8.0), 128, { { 1.0, Id::Duck, 100.0 }, { 3.0, Id::Duck, 0.0 } });
            const double during = changeDb (ducked, plain, 1.2, 3.0);
            CHECK (std::abs (during + 24.0) <= 0.5);
            CHECK (sameFrom (ducked, plain, 3.1));
            CHECK (power (plain, 3.1, 8.0) > 1e-6);
            if (stereo == 0.0)
                std::printf ("R18 | %s, %.1f dB while ducked | same samples 100 ms after | bit for bit\n", modeName (mode), during);
        }
    // The same with a side-chain that stops by itself, at the longest Release.
    const auto plain = render (phrase, { { Id::Mix, 100 }, { Id::Feedback, 90 } });
    const auto key = tone (100.0, -6.0, 1.0, 3.0, 8.0);
    const auto ducked = render (phrase, with ({ { Id::Mix, 100 }, { Id::Feedback, 90 } }, with (kSidechain, { { Id::DuckRelease, 3000 } })), key);
    CHECK (changeDb (ducked, plain, 2.0, 3.0) < -23.0);
    CHECK_FALSE (sameFrom (ducked, plain, 5.5));
    CHECK (sameFrom (ducked, plain, 6.1));
}

TEST_CASE ("R19 Side-chain without signal, mono and stereo", "[R19][duck]")
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, kRate, 3.0); // peak at -6 dBFS, 12 dB above the threshold
    const auto plain = render (phrase, kLongEcho);
    const auto silent = tone (100.0, -200.0, 9.0, 9.0, 3.0);
    CHECK ((render (phrase, with (kLongEcho, kSidechain)).channels == plain.channels));
    CHECK ((render (phrase, with (kLongEcho, kSidechain), silent).channels == plain.channels));
    std::printf ("R19 | bus absent, bus silent, loud phrase at the input | 0.00 dB | 0\n");

    const double loud = kThresholdDb + 6.0;
    auto rightOnly = tone (100.0, loud, 0.5, 3.0, 3.0);
    std::fill (rightOnly.channels[0].begin(), rightOnly.channels[0].end(), 0.0f);
    const std::array<std::pair<const char*, AudioBuffer>, 3> buses { { { "mono", tone (100.0, loud, 0.5, 3.0, 3.0, 1) },
                                                                       { "stereo", tone (100.0, loud, 0.5, 3.0, 3.0) }, { "stereo, right only", rightOnly } } };
    for (const auto& [name, bus] : buses)
    {
        const double change = changeDb (render (phrase, with (kLongEcho, kSidechain), bus), plain, 1.0, 3.0);
        std::printf ("R19 | bus %s, 6 dB above the threshold | %.2f dB | -24 +/- 0.5\n", name, change);
        CHECK (std::abs (change + 24.0) <= 0.5);
    }
    CHECK ((render (phrase, with (kLongEcho, kSidechain), tone (100.0, kThresholdDb - 0.5, 0.5, 3.0, 3.0)).channels == plain.channels)); // under the threshold
}

TEST_CASE ("With Input the phrase ducks its own echo, and the loop input is not lowered", "[duck]")
{
    const auto in = tone (500.0, -6.0, 0.0, 1.0, 3.0);
    const auto plain = render (in, kLongEcho), ducked = render (in, with (kLongEcho, { { Id::Duck, 100 } }), tone (100.0, 0.0, 0.0, 3.0, 3.0));
    CHECK (std::abs (changeDb (ducked, plain, 0.5, 1.0) + 24.0) <= 0.5);
    CHECK (sameFrom (ducked, plain, 1.3)); // the bus plays on, and is not heard
}

TEST_CASE ("Dry lowers the dry sound alone, Effect the echo alone", "[duck]")
{
    const auto in = tone (500.0, -12.0, 0.0, 3.0, 3.0), key = tone (100.0, -6.0, 0.5, 3.0, 3.0);
    const auto plain = render (in, { { Id::Mix, 0 } });
    CHECK (std::abs (changeDb (render (in, with (kSidechain, { { Id::Mix, 0 }, { Id::Duck, 0 }, { Id::DuckDry, 50 } }), key), plain, 1.0, 3.0) + 12.0) <= 0.5);
    CHECK ((render (in, with (kSidechain, { { Id::Mix, 0 } }), key).channels == plain.channels));
    const auto both = render (in, { { Id::Mix, 50 } });
    CHECK (std::abs (changeDb (render (in, with (kSidechain, { { Id::Mix, 50 }, { Id::DuckDry, 100 } }), key), both, 1.0, 3.0) + 24.0) <= 0.5);
}

TEST_CASE ("Bypass hands the sound back untouched while ducking", "[duck]")
{
    const auto in = tone (500.0, -12.0, 0.0, 2.0, 2.0), key = tone (100.0, -6.0, 0.0, 2.0, 2.0);
    CHECK ((render (in, with (kSidechain, { { Id::Bypass, 1 }, { Id::DuckDry, 100 } }), key).channels == in.channels));
    const auto switched = render (in, with (kSidechain, { { Id::DuckDry, 100 } }), key, 128, { { 1.0, Id::Bypass, 1.0 } });
    CHECK (sameFrom (switched, in, 1.1));
    CHECK_FALSE (sameFrom (switched, in, 0.9));
}

TEST_CASE ("Release lasts what it says, up to 3 000 ms", "[duck]")
{
    const auto hit = tone (500.0, -6.0, 0.0, 0.05, 5.0), key = tone (1000.0, -6.0, 0.5, 1.0, 5.0);
    const auto plain = render (hit, kLongEcho);
    for (const double release : { 150.0, 1000.0, 3000.0 })
    {
        const auto ducked = render (hit, with (kLongEcho, with (kSidechain, { { Id::DuckRelease, release } })), key);
        // The detector holds its last peak 7 to 14 ms; a window of whole echoes, short against Release, reads the gain halfway.
        const double half = 1.0105 + release / 2000.0;
        const double middle = changeDb (ducked, plain, half - 0.005, half + 0.005);
        std::printf ("Release | %.0f ms, halfway | %.2f dB | -12 +/- 1\n", release, middle);
        CAPTURE (release);
        CHECK (std::abs (middle + 12.0) <= 1.0);
        CHECK (sameFrom (ducked, plain, 1.03 + release / 1000.0));
    }
}

TEST_CASE ("Ducked renders do not depend on the block size, and come back the same", "[R20][R21][duck]")
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, kRate, 3.0), drums = tools::makeSource (tools::Source::Drums, kRate, 3.0);
    for (const double source : { 0.0, 1.0 })
    {
        const Values v { { Id::Duck, 80 }, { Id::DuckDry, 30 }, { Id::DuckSource, source }, { Id::Stereo, 1 } };
        const auto expected = render (phrase, v, drums);
        CHECK ((expected.channels != render (phrase, { { Id::Stereo, 1 } }).channels));
        for (const int block : { 1, 32, 128, 2048 })
        {
            CAPTURE (source, block);
            CHECK ((render (phrase, v, drums, block).channels == expected.channels));
        }
    }

    // After reset(), the detector has forgotten what it heard.
    Engine engine;
    engine.setParameter (Id::Duck, 100);
    engine.prepare (kRate, 2048);
    std::array<std::array<std::vector<float>, 2>, 2> takes;
    for (auto& take : takes)
    {
        engine.reset();
        take = { phrase.channels[0], phrase.channels[1] };
        const std::array<float*, 2> p { take[0].data(), take[1].data() };
        { const tools::AudioThread audio; engine.process (p.data(), 2, p.data(), 2, static_cast<int> (phrase.frames())); }
    }
    CHECK ((takes[0] == takes[1]));
    CHECK (engine.takeDuckReductionDb() > 20.0f);
    engine.reset();
    CHECK (engine.takeDuckReductionDb() == 0.0f);
}

TEST_CASE ("An invalid side-chain sample does no harm", "[duck]")
{
    const auto in = tone (500.0, -12.0, 0.0, 1.0, 1.0);
    auto key = tone (100.0, -200.0, 0.0, 0.0, 1.0);
    std::fill_n (key.channels[0].begin() + 100, 5000, std::numeric_limits<float>::quiet_NaN());
    std::fill_n (key.channels[1].begin() + 100, 5000, -std::numeric_limits<float>::infinity());
    CHECK ((render (in, kSidechain, key).channels == render (in, Values {}).channels)); // counts as silence
}

// The way Confine judges it: the second difference of a low tone shows a step in the gain, not the tone itself. The tone
// fades in, or the echoes of its start would hide everything else.
TEST_CASE ("Moving the ducking settings while it works does not click", "[duck]")
{
    const auto worst = [] (const AudioBuffer& x)
    {
        double w = 0.0;
        for (const auto& c : x.channels)
            for (std::size_t i = at (1.0); i < c.size(); ++i)
                w = std::max (w, std::abs (static_cast<double> (c[i]) - 2.0 * c[i - 1] + c[i - 2]));
        return w;
    };
    auto in = tone (220.25, -12.0, 0.0, 3.0, 3.0);
    for (auto& c : in.channels)
        for (std::size_t i = 0; i < at (0.3); ++i)
            c[i] *= static_cast<float> (0.5 - 0.5 * std::cos (std::numbers::pi * static_cast<double> (i) / static_cast<double> (at (0.3))));
    const auto steadyKey = tone (100.0, -6.0, 0.0, 3.0, 3.0), silentKey = tone (100.0, -6.0, 9.0, 9.0, 3.0);
    auto pulses = steadyKey; // 100 ms out of 200, off the beat of the jumps: Release has something to do
    for (auto& c : pulses.channels)
        for (std::size_t i = 0; i < c.size(); ++i)
            if (i % at (0.2) > at (0.1))
                c[i] = 0.0f;

    const Values plain { { Id::Mode, 0 }, { Id::Mix, 50 }, { Id::Drive, 0 }, { Id::Wear, 0 }, { Id::Wobble, 0 }, { Id::Feedback, 40 } };
    const Values on = with (plain, kSidechain);
    struct Move
    {
        Id id;
        double low, high;
        const AudioBuffer& key;
    };
    for (const auto& [id, low, high, key] : { Move { Id::DuckSource, 0.0, 1.0, silentKey }, Move { Id::DuckThreshold, -60.0, 0.0, steadyKey },
                                              Move { Id::Duck, 0.0, 100.0, steadyKey }, Move { Id::DuckDry, 0.0, 100.0, steadyKey },
                                              Move { Id::DuckRelease, 10.0, 1000.0, pulses } })
    {
        std::vector<tools::RenderSettings::Change> jumps;
        for (int k = 0; k < 24; ++k)
            jumps.push_back ({ k / 8.0, id, k % 2 == 0 ? low : high });
        const auto atLow = render (in, with (on, { { id, low } }), key), atHigh = render (in, with (on, { { id, high } }), key);
        const double held = std::max (worst (atLow), worst (atHigh));
        const auto moving = render (in, on, key, 128, jumps);
        const std::string name (params::info (id).id);
        std::printf ("No click | %s, 8 jumps a second | %.2f times the held settings | 1.5\n", name.c_str(), worst (moving) / held);
        CAPTURE (name);
        CHECK (worst (moving) < 1.5 * held + 1e-4);
        // The settings do change the sound: this does not watch a gain that stands still.
        CHECK (std::abs (changeDb (atLow, atHigh, 1.0, 3.0)) > 1.0);
        CHECK ((moving.channels != atLow.channels));
        CHECK ((moving.channels != atHigh.channels));
    }
    // What the measure sees when a gain does step, by 1 dB.
    auto stepped = render (in, plain);
    const double held = worst (stepped);
    for (auto& c : stepped.channels)
        for (std::size_t i = at (2.0) + 54; i < c.size(); ++i)
            c[i] *= 0.891f;
    CHECK (worst (stepped) > 3.0 * held);
}
