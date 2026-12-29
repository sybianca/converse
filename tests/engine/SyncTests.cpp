// SPDX-License-Identifier: AGPL-3.0-only
// The tempo of the host, as heard: synced Time and Motion at 40, 120 and 400 BPM, without a tempo, and when it is lost
// or moves while playing. The rules themselves are in TempoTests. Prints "CNVS-23 | case | measure | limit".
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <numbers>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Analysis.h"
#include "Engine.h"
#include "Tempo.h"

using namespace converse;
using namespace converse::analysis;
using params::Id;
using Values = std::vector<std::pair<Id, double>>;

namespace
{
constexpr std::array kModes { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
constexpr double kRate = 48000.0, kNoTempo = 0.0, kKept = -1.0; // kKept: setTempo() is not called
constexpr int kBlock = 128;
constexpr double kDottedEighth = 13.0; // time_sync

using Tempo = std::function<double (double seconds)>;
Tempo steady (double bpm) { return [bpm] (double) { return bpm; }; }

Values neutral (int mode, const Values& more)
{
    Values v { { Id::Mode, mode }, { Id::Mix, 100.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } };
    v.insert (v.end(), more.begin(), more.end());
    return v;
}

// Like a host: the settings, prepare(), then a tempo at the start of each block.
std::vector<float> play (std::vector<float> x, const Values& values, const Tempo& tempo)
{
    Engine engine;
    for (const auto& [id, value] : values)
        engine.setParameter (id, value);
    engine.prepare (kRate, kBlock);
    for (std::size_t n = 0; n < x.size(); n += kBlock)
    {
        if (const double bpm = tempo (static_cast<double> (n) / kRate); bpm != kKept)
            engine.setTempo (bpm);
        float* const block = x.data() + n;
        { const tools::AudioThread audio; engine.process (&block, 1, &block, 1, static_cast<int> (std::min<std::size_t> (kBlock, x.size() - n))); }
    }
    return x;
}

std::vector<float> pulse (double seconds)
{
    std::vector<float> x (static_cast<std::size_t> (seconds * kRate));
    x[0] = 0.4f;
    return x;
}

std::vector<float> sine (double hz, double seconds)
{
    std::vector<float> x (static_cast<std::size_t> (seconds * kRate));
    for (std::size_t n = 0; n < x.size(); ++n)
        x[n] = static_cast<float> (0.2511886 * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (n) / kRate));
    return x;
}

double peakAt (const std::vector<float>& y)
{
    return static_cast<double> (std::max_element (y.begin(), y.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); }) - y.begin());
}
} // namespace

TEST_CASE ("The first repeat falls on the note at 40, 120 and 400 BPM and without a tempo", "[sync]")
{
    for (const double bpm : { 40.0, 120.0, 400.0, kNoTempo })
    {
        double worst = 0.0;
        int halved = 0, doubled = 0;
        for (int note = 1; note <= static_cast<int> (tempo::kTimeSyncBeats.size()); ++note)
        {
            // The rule of SPEC, written again: halved above 2 s, doubled under 20 ms, 120 BPM without a tempo.
            double ms = tempo::kTimeSyncBeats[static_cast<std::size_t> (note - 1)] * 60000.0 / (bpm > 0.0 ? bpm : 120.0);
            for (; ms > 2000.0; ms /= 2.0) ++halved;
            for (; ms < 20.0; ms *= 2.0) ++doubled;
            const auto y = play (pulse (2.1), neutral (0, { { Id::TimeSync, note }, { Id::Feedback, 0.0 } }), steady (bpm));
            CAPTURE (bpm, note, ms, peakAt (y));
            worst = std::max (worst, std::abs (peakAt (y) - ms * kRate / 1000.0));
            CHECK (std::abs (peakAt (y) - ms * kRate / 1000.0) <= 1.0);
        }
        std::printf ("CNVS-23 | 21 notes at %.0f BPM (0: none) | %.2f samples off at most, %d halvings, %d doublings | 1\n", bpm, worst, halved, doubled);
        CHECK ((bpm == 400.0 ? doubled : halved) > 0);
    }
}

TEST_CASE ("The first repeat falls on the note in every mode, from the first block on", "[sync]")
{
    // The host gives its tempo with the first block, not before: nothing may slide from 120 BPM on the way.
    for (int mode = 0; mode < 5; ++mode)
        for (const double bpm : { 40.0, 90.0, 400.0 })
        {
            const double ms = tempo::noteDuration (static_cast<int> (kDottedEighth), bpm, 20.0, 2000.0).ms;
            const auto tone = sine (440.0, 0.4);
            auto x = tone;
            x.resize (static_cast<std::size_t> (2.5 * kRate));
            const auto synced = play (x, neutral (mode, { { Id::TimeSync, kDottedEighth } }), steady (bpm));
            const auto free = play (x, neutral (mode, { { Id::Time, ms } }), steady (kKept));
            CAPTURE (mode, bpm, ms);
            CHECK (*std::max_element (free.begin(), free.end()) > 0.1f);
            CHECK (synced == free);
        }
}

TEST_CASE ("Settings that arrive before any sound apply at once", "[sync]")
{
    const auto x = sine (220.25, 2.0);
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
        {
            const Values values { { Id::Mode, mode }, { Id::MotionType, effect }, { Id::Stereo, effect % 3 }, { Id::Mix, 80.0 }, { Id::Drive, 60.0 },
                                  { Id::Wear, 70.0 }, { Id::Wobble, 50.0 }, { Id::Time, 210.0 }, { Id::Feedback, 90.0 }, { Id::Output, -6.0 } };
            Engine late;
            late.prepare (kRate, kBlock);
            { const tools::AudioThread audio; late.process (nullptr, 0, nullptr, 0, 0); } // an empty block is not a sound
            for (const auto& [id, value] : values)
                late.setParameter (id, value);
            auto y = x;
            for (std::size_t n = 0; n < y.size(); n += kBlock)
            {
                float* const block = y.data() + n;
                { const tools::AudioThread audio; late.process (&block, 1, &block, 1, static_cast<int> (std::min<std::size_t> (kBlock, y.size() - n))); }
            }
            CAPTURE (mode, effect);
            CHECK (y == play (x, values, steady (kKept)));
        }
}

TEST_CASE ("Synced Motion runs at the rate of its note", "[sync]")
{
    const auto x = sine (440.0, 2.0);
    for (const double bpm : { 40.0, 120.0, 400.0, kNoTempo })
        for (int note = 1; note <= static_cast<int> (tempo::kMotionSyncBeats.size()); ++note)
        {
            double hz = (bpm > 0.0 ? bpm : 120.0) / 60.0 / tempo::kMotionSyncBeats[static_cast<std::size_t> (note - 1)];
            for (; hz > 12.0; hz /= 2.0) {}
            const auto synced = play (x, neutral (0, { { Id::MotionType, 2.0 }, { Id::MotionSync, note } }), steady (bpm));
            const auto free = play (x, neutral (0, { { Id::MotionType, 2.0 }, { Id::MotionRate, hz } }), steady (kKept));
            CAPTURE (bpm, note, hz);
            double worst = 0.0;
            for (std::size_t n = 0; n < x.size(); ++n)
                worst = std::max (worst, std::abs (static_cast<double> (synced[n]) - static_cast<double> (free[n])));
            CHECK (worst < 1e-6);
        }
}

TEST_CASE ("A tempo lost while playing means 120 BPM, and one that comes back is followed", "[sync]")
{
    const auto x = sine (220.25, 6.0);
    const auto then120 = [] (double t) { return t < 2.0 || t >= 4.0 ? 90.0 : 120.0; };
    for (int mode = 0; mode < 5; ++mode)
    {
        const auto values = neutral (mode, { { Id::TimeSync, kDottedEighth }, { Id::MotionType, 2.0 }, { Id::MotionSync, 8.0 } });
        const auto expected = play (x, values, then120), held = play (x, values, steady (90.0));
        CAPTURE (mode);
        CHECK (expected != held);
        for (const double lost : { 0.0, -1.5, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() })
            CHECK (play (x, values, [&] (double t) { return then120 (t) == 120.0 ? lost : 90.0; }) == expected);
    }
}

TEST_CASE ("A lost tempo goes back to exactly 120 BPM", "[sync]")
{
    Engine engine;
    engine.setParameter (Id::TimeSync, 20.0); // 1/1
    engine.prepare (kRate, kBlock);
    engine.setTempo (120.2);
    CHECK (engine.timeMs() < 1999.0);
    engine.setTempo (120.1); // under 0.1 % away: ignored
    CHECK (engine.timeMs() < 1999.0);
    engine.setTempo (kNoTempo);
    CHECK (engine.timeMs() == 2000.0);
    engine.setTempo (120.1);
    engine.setTempo (120.13);
    engine.setTempo (kNoTempo);
    CHECK (engine.timeMs() == 2000.0);
}

TEST_CASE ("A tempo that trembles by less than 0.1 percent moves nothing", "[sync]")
{
    const auto x = sine (220.25, 3.0);
    for (int mode = 0; mode < 5; ++mode)
    {
        const auto values = neutral (mode, { { Id::TimeSync, kDottedEighth }, { Id::Feedback, 100.0 } });
        CAPTURE (mode);
        CHECK (play (x, values, [] (double t) { return 90.0 * (1.0 + 0.0009 * std::sin (40.0 * t)); }) == play (x, values, steady (90.0)));
    }
}

TEST_CASE ("The tempo has no effect while nothing is synced", "[sync]")
{
    const auto x = sine (220.25, 2.0);
    for (int mode = 0; mode < 5; ++mode)
    {
        CAPTURE (mode);
        CHECK (play (x, neutral (mode, {}), [] (double t) { return t < 1.0 ? 90.0 : 173.0; }) == play (x, neutral (mode, {}), steady (kKept)));
    }
}

TEST_CASE ("R08 A tempo that moves never clicks", "[R08][sync]")
{
    const auto highs = [] (const std::vector<float>& y)
    {
        constexpr double kWindowPower = 0.2580; // of the Blackman-Harris window
        return decibels (spectrum (y, 96000, y.size(), kRate, true).band (5000.0, 24000.0) / kWindowPower / 4.0);
    };
    const auto x = sine (220.25, 6.0);
    for (int mode = 0; mode < 5; ++mode)
        for (const double worn : { 0.0, 55.0 })
        {
            const Values values { { Id::Mode, mode }, { Id::Mix, 100.0 }, { Id::Drive, worn > 0.0 ? 30.0 : 0.0 }, { Id::Wear, worn }, { Id::Wobble, 0.0 }, { Id::TimeSync, kDottedEighth } };
            const double held = std::max (highs (play (x, values, steady (120.0))), highs (play (x, values, steady (180.0)))); // 375 and 250 ms
            const double jumps = highs (play (x, values, [] (double t) { return static_cast<int> (8.0 * t) % 2 == 0 ? 120.0 : 180.0; }));
            const double ramp = highs (play (x, values, [] (double t) { return 150.0 - 30.0 * std::cos (std::numbers::pi * t); }));
            const double lost = highs (play (x, values, [] (double t) { return static_cast<int> (2.0 * t) % 2 == 0 ? 180.0 : kNoTempo; }));
            const double limit = std::max (-70.0, held + 3.0); // docs/adr/0008
            std::printf ("CNVS-23 | %s, Wear %.0f | held %.1f, 8 jumps a second %.1f, ramp %.1f, lost and found %.1f dBFS | %.1f\n",
                         kModes[static_cast<std::size_t> (mode)], worn, held, jumps, ramp, lost, limit);
            CAPTURE (mode, worn);
            CHECK (std::max ({ jumps, ramp, lost }) < limit);
        }
}
