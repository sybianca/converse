// SPDX-License-Identifier: AGPL-3.0-only
// What is heard when a setting moves: R08 on every setting but Time (TimeMoveTests), then R10.
// Each case prints "requirement | case | measure | limit".
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Analysis.h"
#include "Engine.h"
#include "LateGain.h"
#include "Loudness.h"
#include "RenderCore.h"
#include "Sources.h"

using namespace converse;
using namespace converse::analysis;
using params::Id;
using tools::AudioBuffer;
using Values = std::vector<std::pair<Id, double>>;
using Changes = std::vector<tools::RenderSettings::Change>;

namespace
{
constexpr std::array kModes { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
constexpr double kRate = 48000.0;
constexpr double kMovesFrom = 1.0, kHeardFrom = 2.0, kSeconds = 6.0;

const char* modeName (int mode) { return kModes[static_cast<std::size_t> (mode)]; }

AudioBuffer play (const AudioBuffer& x, const Values& values, const Changes& changes)
{
    tools::RenderSettings settings { values };
    settings.changes = changes;
    return tools::render (x, settings);
}

// Energy above 5 kHz of the sine of R08, in dBFS: the louder channel.
double highsDb (const Values& values, const Changes& changes)
{
    AudioBuffer x { kRate, { 2, std::vector<float> (static_cast<std::size_t> (kSeconds * kRate)) } };
    for (std::size_t n = 0; n < x.frames(); ++n)
        for (std::size_t c = 0; c < 2; ++c) // a radian apart, so that Stereo and Width have something to do
            x.channels[c][n] = static_cast<float> (0.2511886 * std::sin (2.0 * std::numbers::pi * 220.25 * static_cast<double> (n) / kRate + static_cast<double> (c)));
    double most = -999.0;
    for (const auto& y : play (x, values, changes).channels)
    {
        constexpr double kWindowPower = 0.2580; // of the Blackman-Harris window
        const auto s = spectrum (y, static_cast<std::size_t> (kHeardFrom * kRate), y.size(), kRate, true);
        most = std::max (most, decibels (s.band (5000.0, 24000.0) / kWindowPower / 4.0));
    }
    return most;
}

// Eight jumps a second between both ends, then a sweep there and back every 2 s, one value per block. Against the
// louder of the two held settings, or of all of them for a choice, since the sweep goes through each.
void checkMoves (Id id, double from, double to, const Values& around = {}, double margin = 3.0)
{
    const auto& info = params::info (id);
    const std::string name { info.id };
    for (int mode = 0; mode < (id == Id::Mode ? 1 : 5); ++mode)
        for (const double worn : { 0.0, 55.0 })
        {
            Values values { { Id::Mode, mode }, { Id::Mix, 100.0 }, { Id::Drive, worn > 0.0 ? 30.0 : 0.0 }, { Id::Wear, worn }, { Id::Wobble, 0.0 } };
            values.insert (values.end(), around.begin(), around.end());
            const auto at = [&] (double value)
            {
                auto held = values;
                held.emplace_back (id, value);
                return held;
            };
            double held = std::max (highsDb (at (from), {}), highsDb (at (to), {}));
            if (info.kind == params::Kind::Choice)
                for (double choice = from + 1.0; choice < to; ++choice)
                    held = std::max (held, highsDb (at (choice), {}));
            if (id == Id::MotionPlace) // from Post to Loop, the echo already in the line is heard without the effect for one Time
            {
                auto off = values;
                off.emplace_back (Id::MotionType, 0.0);
                held = std::max (held, highsDb (off, {}));
            }
            Changes jumps, sweep;
            for (int i = 0; i < 40; ++i)
                jumps.push_back ({ kMovesFrom + 0.125 * i, id, i % 2 == 0 ? from : to });
            const double low = params::toNormalized (info, from), high = params::toNormalized (info, to);
            for (int i = 0; i < 1800; ++i)
            {
                const double t = 128.0 * i / kRate;
                sweep.push_back ({ kMovesFrom + t, id, params::fromNormalized (info, 0.5 * (low + high) + 0.5 * (high - low) * std::cos (std::numbers::pi * t)) });
            }
            const double jumping = highsDb (at (to), jumps), sweeping = highsDb (at (to), sweep);
            // Under -70 dBFS nothing is heard of it, whatever the mode. A setting that holds more than that by itself,
            // like Shift which climbs at each pass, is judged against what it holds.
            const double limit = std::max (-70.0, held + margin);
            std::printf ("R08 | %s %g to %g, %s, Wear %.0f | held %.1f, 8 jumps a second %.1f, sweep %.1f dBFS | %.1f\n", name.c_str(), from, to,
                         id == Id::Mode ? "all modes" : modeName (mode), worn, held, jumping, sweeping, limit);
            CAPTURE (name, mode, worn, held, jumping, sweeping);
            CHECK (std::max (jumping, sweeping) < limit);
        }
}

void checkWhole (Id id, const Values& around = {}) { checkMoves (id, params::info (id).min, params::info (id).max, around); }

Values motion (int effect, int place) { return { { Id::MotionType, effect }, { Id::MotionPlace, place } }; }
Values ducked() { return { { Id::Duck, 100.0 }, { Id::DuckDry, 50.0 }, { Id::DuckThreshold, -30.0 }, { Id::Mix, 50.0 } }; }
} // namespace

TEST_CASE ("R08 Mode", "[R08][transitions]") { checkWhole (Id::Mode); }
TEST_CASE ("R08 Synced Time", "[R08][transitions]") { checkMoves (Id::TimeSync, 11.0, 13.0); } // 250 and 375 ms, like Time
TEST_CASE ("R08 Feedback", "[R08][transitions]") { checkMoves (Id::Feedback, 0.0, 100.0); }
TEST_CASE ("R08 Drive, lower half", "[R08][transitions]") { checkMoves (Id::Drive, 0.0, 50.0); }
TEST_CASE ("R08 Drive, upper half", "[R08][transitions]") { checkMoves (Id::Drive, 50.0, 100.0); }
// Accepted by the user: 3.3 dB in Tape, on the way through Drive 50 %, which alone holds more highs than both ends.
TEST_CASE ("R08 Drive, end to end", "[R08][transitions]") { checkMoves (Id::Drive, 0.0, 100.0, {}, 3.5); }
TEST_CASE ("R08 Wear", "[R08][transitions]") { checkWhole (Id::Wear); }
TEST_CASE ("R08 Wobble", "[R08][transitions]") { checkWhole (Id::Wobble); }
TEST_CASE ("R08 Low cut", "[R08][transitions]") { checkWhole (Id::LowCut); }
TEST_CASE ("R08 High cut", "[R08][transitions]") { checkWhole (Id::HighCut); }
TEST_CASE ("R08 Stereo", "[R08][transitions]") { checkWhole (Id::Stereo); }
TEST_CASE ("R08 Width", "[R08][transitions]") { checkWhole (Id::Width); }
TEST_CASE ("R08 Mix", "[R08][transitions]") { checkWhole (Id::Mix); }
TEST_CASE ("R08 Output", "[R08][transitions]") { checkWhole (Id::Output); }
TEST_CASE ("R08 Bypass", "[R08][transitions]") { checkWhole (Id::Bypass); }
TEST_CASE ("R08 Motion effect", "[R08][transitions]")
{
    for (int place = 0; place < 2; ++place)
        checkWhole (Id::MotionType, { { Id::MotionPlace, place } });
}
TEST_CASE ("R08 Motion place", "[R08][transitions]")
{
    for (int effect = 1; effect < 5; ++effect)
        checkWhole (Id::MotionPlace, { { Id::MotionType, effect } });
}
TEST_CASE ("R08 Motion rate", "[R08][transitions]")
{
    for (int place = 0; place < 2; ++place)
        for (const Id id : { Id::MotionRate, Id::MotionSync })
            checkWhole (id, motion (2, place));
}
TEST_CASE ("R08 Phaser", "[R08][transitions]")
{
    for (int place = 0; place < 2; ++place)
        for (const Id id : { Id::PhaserDepth, Id::PhaserRes })
            checkWhole (id, motion (1, place));
}
TEST_CASE ("R08 Filter", "[R08][transitions]")
{
    for (int place = 0; place < 2; ++place)
        for (const Id id : { Id::FilterType, Id::FilterFreq, Id::FilterRes })
            checkWhole (id, motion (2, place));
}
TEST_CASE ("R08 Shift", "[R08][transitions]")
{
    for (int place = 0; place < 2; ++place)
        for (const Id id : { Id::ShiftHz, Id::ShiftDepth })
            checkWhole (id, motion (3, place));
}
TEST_CASE ("R08 Pitch", "[R08][transitions]")
{
    for (int place = 0; place < 2; ++place)
        for (const Id id : { Id::PitchSemi, Id::PitchFine, Id::PitchGrain })
            checkWhole (id, motion (4, place));
}
TEST_CASE ("R08 Ducking", "[R08][transitions]")
{
    for (const Id id : { Id::Duck, Id::DuckDry, Id::DuckSource, Id::DuckThreshold, Id::DuckRelease })
        checkWhole (id, ducked());
}

// ------------------------------------------------------------------------------------------------- R10

namespace
{
double largestStep (const AudioBuffer& y, double from, double to)
{
    double most = 0.0;
    for (const auto& x : y.channels)
        for (auto n = static_cast<std::size_t> (from * kRate) + 1; n < static_cast<std::size_t> (to * kRate); ++n)
            most = std::max (most, std::abs (static_cast<double> (x[n]) - static_cast<double> (x[n - 1])));
    return most;
}

double loudness (const AudioBuffer& y, double from, double to)
{
    AudioBuffer part { y.sampleRate, {} };
    for (const auto& x : y.channels)
        part.channels.emplace_back (x.begin() + static_cast<std::ptrdiff_t> (from * kRate), x.begin() + static_cast<std::ptrdiff_t> (to * kRate));
    return tools::integratedLufs (part);
}

// A choice that changes every 20 ms for 10 s, from 2 s on, each one in turn, and ends where it began.
void checkBurst (Id id, const char* label, double wear, const Values& around)
{
    const int count = static_cast<int> (params::info (id).max) + 1;
    const auto pad = tools::makeSource (tools::Source::Pad, kRate, 16.0);
    Values values { { Id::Mix, 100.0 }, { Id::Wear, wear } };
    values.insert (values.end(), around.begin(), around.end());
    double held = 0.0, softest = 0.0, loudest = -999.0;
    for (int choice = 0; choice < count; ++choice)
    {
        auto one = values;
        one.emplace_back (id, choice);
        const auto y = play (pad, one, {});
        held = std::max (held, largestStep (y, 1.0, 16.0));
        softest = std::min (softest, loudness (y, 13.0, 16.0));
        loudest = std::max (loudest, loudness (y, 13.0, 16.0));
    }
    Changes burst;
    for (int i = 0; i <= 500; ++i)
        burst.push_back ({ 2.0 + 0.02 * i, id, i == 500 ? 0.0 : static_cast<double> ((i + 1) % count) });
    auto start = values;
    start.emplace_back (id, 0.0);
    const auto y = play (pad, start, burst);
    const double step = largestStep (y, 1.0, 16.0), after = loudness (y, 13.0, 16.0);
    std::printf ("R10 | %s, Wear %.0f | step %.4f, held %.4f at most; after %.1f LUFS, held %.1f to %.1f | %.4f\n", label, wear, step, held, after, softest, loudest, 1.5 * held + 0.002);
    CAPTURE (label, wear);
    CHECK (held > 0.005); // there is something to hear
    CHECK (step <= 1.5 * held + 0.002);
    CHECK (after > softest - 1.0);
    CHECK (after < loudest + 1.0);
}
} // namespace

TEST_CASE ("R10 Modes in a burst", "[R10][transitions]")
{
    for (int stereo = 0; stereo < 3; ++stereo)
        for (const double wear : { 0.0, 55.0, 100.0 })
            checkBurst (Id::Mode, stereo == 0 ? "modes, Straight" : stereo == 1 ? "modes, Wide" : "modes, Ping-pong", wear, { { Id::Stereo, stereo } });
}

TEST_CASE ("R10 Motion and Stereo in a burst", "[R10][transitions]")
{
    for (int mode = 0; mode < 5; ++mode)
    {
        const std::string name = modeName (mode);
        checkBurst (Id::MotionType, (name + ", effects in the loop").c_str(), 55.0, { { Id::Mode, mode } });
        checkBurst (Id::MotionType, (name + ", effects after it").c_str(), 55.0, { { Id::Mode, mode }, { Id::MotionPlace, 1.0 } });
        checkBurst (Id::MotionPlace, (name + ", Pitch, places").c_str(), 55.0, { { Id::Mode, mode }, { Id::MotionType, 4.0 } });
        checkBurst (Id::Stereo, (name + ", stereo").c_str(), 55.0, { { Id::Mode, mode } });
    }
}

TEST_CASE ("A burst of modes keeps what is in the line", "[R10][transitions]")
{
    // The sound stops, then the modes change every 20 ms: the echo goes on, as loud as in the modes themselves. Wear and
    // Wobble at 0: worn and shaken sounds do not add up in a crossfade, and a hundred of them in a row cost 3 LU more.
    auto pad = tools::makeSource (tools::Source::Pad, kRate, 8.0);
    for (auto& x : pad.channels)
        std::fill (x.begin() + 96000, x.end(), 0.0f);
    const Values values { { Id::Mix, 100.0 }, { Id::Feedback, 90.0 }, { Id::Time, 500.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } };
    double softest = 0.0;
    for (int mode = 0; mode < 5; ++mode)
    {
        auto one = values;
        one.emplace_back (Id::Mode, mode);
        softest = std::min (softest, loudness (play (pad, one, {}), 4.5, 7.5));
    }
    Changes burst;
    for (int i = 0; i < 100; ++i)
        burst.push_back ({ 2.5 + 0.02 * i, Id::Mode, static_cast<double> (i % 5) });
    const double kept = loudness (play (pad, values, burst), 4.5, 7.5);
    std::printf ("R10 | content of the line | %.1f LUFS after the burst, softest mode %.1f | -1 LU\n", kept, softest);
    CHECK (softest > -60.0);
    CHECK (kept > softest - 1.0);
}

TEST_CASE ("Only the last mode asked for stays", "[transitions]")
{
    // Three changes within one crossfade, then the sound of the last one, whatever came before.
    const auto phrase = tools::makeSource (tools::Source::Phrase, kRate, 6.0);
    const Values values { { Id::Mode, 0.0 }, { Id::Mix, 100.0 }, { Id::Feedback, 0.0 }, { Id::Wobble, 0.0 }, { Id::Wear, 0.0 }, { Id::Drive, 0.0 }, { Id::Time, 100.0 } };
    auto digital = values;
    digital[0].second = 3.0;
    const auto held = play (phrase, digital, {}).channels[0];
    const auto y = play (phrase, values, { { 1.0, Id::Mode, 2.0 }, { 1.01, Id::Mode, 4.0 }, { 1.02, Id::Mode, 3.0 } }).channels[0];
    double sound = 0.0, error = 0.0;
    for (std::size_t n = 144000; n < y.size(); ++n)
    {
        sound += static_cast<double> (held[n]) * static_cast<double> (held[n]);
        error += (static_cast<double> (y[n]) - static_cast<double> (held[n])) * (static_cast<double> (y[n]) - static_cast<double> (held[n]));
    }
    CHECK (sound > 1.0);
    CHECK (decibels (error / sound) < -40.0); // the clock of Digital need not fall on the same instants
}

TEST_CASE ("Pitch comes back from Wide without a jump, even if Grain moved", "[transitions]")
{
    const auto pad = tools::makeSource (tools::Source::Pad, kRate, 8.0);
    for (int place = 0; place < 2; ++place)
    {
        const Values values { { Id::Mode, 0.0 }, { Id::Mix, 100.0 }, { Id::MotionType, 4.0 }, { Id::MotionPlace, place }, { Id::PitchGrain, 45.0 }, { Id::Stereo, 1.0 } };
        const auto held = play (pad, values, {});
        const auto y = play (pad, values, { { 2.0, Id::PitchGrain, 71.0 }, { 3.0, Id::Stereo, 0.0 } });
        const double limit = 1.5 * largestStep (held, 1.0, 8.0) + 0.002, step = largestStep (y, 1.0, 8.0);
        std::printf ("R10 | Pitch back from Wide, place %d | step %.4f | %.4f\n", place, step, limit);
        CHECK (step <= limit);
    }
}

TEST_CASE ("A late gain is the gain of a while ago", "[transitions]")
{
    LateGain gain;
    gain.prepare (4000);
    std::vector<float> past;
    double worst = 0.0;
    for (int n = 0; n < 20000; ++n)
    {
        const float now = n < 5000 ? 1.0f : n < 6000 ? 1.0f + 0.004f * static_cast<float> (n - 5000) : 5.0f;
        past.push_back (now);
        gain.write (now);
        if (n >= 3000)
            worst = std::max (worst, std::abs (static_cast<double> (gain.read (2500.0)) - static_cast<double> (past[static_cast<std::size_t> (n) - 2500])));
        if (n == 5500)
            CHECK (gain.read (2500.0) == 1.0f);
    }
    CHECK (worst < 0.02); // under one step of 16 samples, at the corners
    CHECK (gain.read (2500.0) == 5.0f);
}
