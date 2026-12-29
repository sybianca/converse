// SPDX-License-Identifier: AGPL-3.0-only
// Straight, Wide, Ping-pong and Width: R15, then R04, R07, R20, R21 and the stability of the loop with Wide and Ping-pong.
// Each case prints "requirement | case | measure | limit".
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Clocked.h"
#include "Engine.h"
#include "HeadPath.h"
#include "Loudness.h"
#include "RenderCore.h"
#include "Sources.h"

using namespace converse;
using params::Id;
using tools::AudioBuffer;
using Values = std::vector<std::pair<Id, double>>;

namespace
{
constexpr std::array kModes { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
constexpr std::array kStereo { "Straight", "Wide", "Ping-pong" };
constexpr std::array kEffects { "Off", "Phaser", "Filter", "Shift", "Pitch" };
constexpr int kStraight = 0, kWide = 1, kPingPong = 2;
constexpr double kRate = 48000.0;

const char* modeName (int mode) { return kModes[static_cast<std::size_t> (mode)]; }
const char* stereoName (int stereo) { return kStereo[static_cast<std::size_t> (stereo)]; }
double dbfs (double x) { return x > 0.0 ? 20.0 * std::log10 (x) : -999.0; }

Values with (Values v, const Values& more)
{
    v.insert (v.end(), more.begin(), more.end());
    return v;
}

Values still (int mode, int stereo)
{
    return { { Id::Mode, mode }, { Id::Stereo, stereo }, { Id::Mix, 100.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } };
}
Values asOpened (int mode, int stereo) { return { { Id::Mode, mode }, { Id::Stereo, stereo }, { Id::Mix, 100.0 } }; }

// The same sound on both sides.
AudioBuffer mono (tools::Source source, double seconds, double rate = kRate)
{
    auto x = tools::makeSource (source, rate, seconds);
    for (std::size_t n = 0; n < x.frames(); ++n)
        x.channels[0][n] = x.channels[1][n] = 0.5f * (x.channels[0][n] + x.channels[1][n]);
    return x;
}

AudioBuffer sum (const AudioBuffer& y)
{
    AudioBuffer m { y.sampleRate, { std::vector<float> (y.frames()) } };
    for (std::size_t n = 0; n < y.frames(); ++n)
        m.channels[0][n] = 0.5f * (y.channels[0][n] + y.channels[1][n]);
    return m;
}

AudioBuffer play (const AudioBuffer& x, const Values& values, double tail = 0.0)
{
    tools::RenderSettings settings { values };
    settings.tailSeconds = tail;
    return tools::render (x, settings);
}

double peakOf (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    double peak = 0.0;
    for (std::size_t n = from; n < std::min (to, x.size()); ++n)
        peak = std::max (peak, static_cast<double> (std::abs (x[n])));
    return peak;
}

double difference (const std::vector<float>& a, const std::vector<float>& b)
{
    double worst = a.size() == b.size() ? 0.0 : 1.0;
    for (std::size_t n = 0; n < std::min (a.size(), b.size()); ++n)
        worst = std::max (worst, std::abs (static_cast<double> (a[n]) - static_cast<double> (b[n])));
    return worst;
}

// Block by block, with a setting that can change on the way. `output` gets both channels.
struct Run
{
    Engine engine;
    std::array<std::vector<float>, 2> block { std::vector<float> (128), std::vector<float> (128) };
    std::size_t done = 0;
    double rate;

    explicit Run (const Values& values, double sampleRate = kRate) : rate (sampleRate)
    {
        for (const auto& [id, value] : values)
            engine.setParameter (id, value);
        engine.prepare (sampleRate, 128);
    }

    template <typename Input, typename Output>
    void play (double seconds, Input&& input, Output&& output)
    {
        for (std::size_t start = 0; static_cast<double> (start) < seconds * rate; start += 128, done += 128)
        {
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < 128; ++i)
                    block[c][i] = input (c, done + i);
            const std::array<float*, 2> p { block[0].data(), block[1].data() };
            { const tools::AudioThread audio; engine.process (p.data(), 2, p.data(), 2, 128); }
            for (std::size_t i = 0; i < 128; ++i)
                output (start + i, block[0][i], block[1][i]);
        }
    }
};
constexpr auto kSilence = [] (std::size_t, std::size_t) { return 0.0f; };

// Change of the mono sum from Straight to Wide or Ping-pong, in LU.
double fromStraight (int mode, int stereo, const AudioBuffer& x)
{
    const auto level = [&] (int s) { return tools::integratedLufs (sum (play (x, asOpened (mode, s), 3.0))); };
    const double straight = level (kStraight), other = level (stereo);
    REQUIRE (straight > -45.0); // not two silences
    REQUIRE (other > -45.0);
    return other - straight;
}

void goodInMono (int mode)
{
    for (const auto& [name, source] : { std::pair { "phrase", tools::Source::Phrase }, std::pair { "pad", tools::Source::Pad } })
    {
        const auto x = mono (source, 6.0);
        for (const int stereo : { kStraight, kWide, kPingPong })
        {
            const auto lufs = [&] (double width) { return tools::integratedLufs (sum (play (x, with (asOpened (mode, stereo), { { Id::Width, width } }), 3.0))); };
            const double at100 = lufs (100.0), at0 = lufs (0.0), at200 = lufs (200.0);
            const double moved = std::max (std::abs (at0 - at100), std::abs (at200 - at100));
            std::printf ("R15 | %s, %s, %s | %.2f LUFS in mono, Width moves it by %.3f LU | 0.1\n", modeName (mode), name, stereoName (stereo), at100, moved);
            CAPTURE (name, stereo, at100, moved);
            CHECK (at100 > -45.0); // not two silences
            CHECK (moved <= 0.1);
        }
        const double change = fromStraight (mode, kPingPong, x);
        std::printf ("R15 | %s, %s, Ping-pong | %+.2f LU from Straight in mono | 1\n", modeName (mode), name, change);
        CAPTURE (name, change);
        CHECK (std::abs (change) <= 1.0);
    }
}

// 10 s at 125 %, then 0.
void calmsDown (int mode, int stereo)
{
    const auto snare = mono (tools::Source::Snare, 1.0);
    for (int effect = 0; effect < 5; ++effect)
        for (const bool worn : { false, true })
        for (const double ms : { 20.0, 375.0, 2000.0 })
        {
            if (ms != 375.0 && effect != 0)
                continue;
            Run run (with (worn ? asOpened (mode, stereo) : still (mode, stereo), { { Id::MotionType, effect }, { Id::ShiftDepth, 50.0 }, { Id::Time, ms }, { Id::Feedback, 125.0 } }));
            double before = 0.0, after = 0.0;
            const auto once = [&] (std::size_t c, std::size_t n) { return n < snare.frames() ? snare.channels[c][n] : 0.0f; };
            run.play (10.0, once, [&] (std::size_t, float l, float r) { before = std::max ({ before, static_cast<double> (std::abs (l)), static_cast<double> (std::abs (r)) }); });
            run.engine.setParameter (Id::Feedback, 0.0);
            // In Wide the right channel is heard 11 ms later: the same wait, nothing added.
            const double wait = ms / 1000.0 + (mode == 4 ? 0.5 : 0.25);
            run.play (wait + 1.0, kSilence, [&] (std::size_t n, float l, float r)
                      { if (static_cast<double> (n) >= wait * kRate) after = std::max ({ after, static_cast<double> (std::abs (l)), static_cast<double> (std::abs (r)) }); });
            std::printf ("R04 | %s, %s, %s in Loop, %s, %.0f ms, was %.1f dBFS | %.1f dBFS | -90\n", stereoName (stereo), modeName (mode), kEffects[static_cast<std::size_t> (effect)],
                         worn ? "as opened" : "neutral", ms, dbfs (before), dbfs (after));
            CAPTURE (stereo, effect, worn, ms, dbfs (after));
            CHECK (dbfs (before) > -40.0);
            CHECK (dbfs (after) < -90.0);
        }
}

// Noise at 0 dBFS, not the same on both sides, 125 %, everything that resonates at its maximum, Width at its widest.
void bounded (int mode, int stereo, int effect, double worn, double seconds)
{
    Run run (with (still (mode, stereo), { { Id::MotionType, effect }, { Id::Drive, worn }, { Id::Wear, worn }, { Id::Wobble, worn }, { Id::Feedback, 125.0 }, { Id::Width, 200.0 },
                                           { Id::PhaserRes, 100.0 }, { Id::PhaserDepth, 100.0 }, { Id::FilterRes, 100.0 }, { Id::ShiftDepth, 100.0 } }));
    double peak = 0.0;
    bool finite = true;
    run.play (seconds, [] (std::size_t c, std::size_t n) { return static_cast<float> (draw (98 + static_cast<std::uint32_t> (c), static_cast<std::int64_t> (n))); },
              [&] (std::size_t, float l, float r)
              {
                  peak = std::max ({ peak, static_cast<double> (std::abs (l)), static_cast<double> (std::abs (r)) });
                  finite = finite && std::isfinite (l) && std::isfinite (r);
              });
    std::printf ("R07 | %s, %s, %s in Loop, Drive, Wear, Wobble %.0f, Width 200, %.0f s | %.2f dBFS | +6\n", stereoName (stereo), modeName (mode),
                 kEffects[static_cast<std::size_t> (effect)], worn, seconds, dbfs (peak));
    CAPTURE (stereo, effect, worn, dbfs (peak));
    CHECK (finite);
    CHECK (dbfs (peak) > -40.0); // not silence
    CHECK (dbfs (peak) <= 6.0);
}

// A quiet sound that goes round, on one side only, at 100 % and just under: its energy never grows.
void neverGrows (int mode, int stereo)
{
    for (const double feedback : { 99.0, 100.0 })
        for (const double wear : { 0.0, 50.0, 100.0 })
            for (const double wobble : { 0.0, 100.0 })
            {
                Run run (with (still (mode, stereo), { { Id::Wear, wear }, { Id::Wobble, wobble }, { Id::Time, 25.0 }, { Id::Feedback, feedback } }), 96000.0);
                std::array<double, 4> energy {};
                // From the fourth repeat on: every window then holds as many of them, on both sides and in Wide too.
                constexpr std::size_t kFrom = 4 * 2400;
                run.play (4 * 5.0 + 0.1, [] (std::size_t c, std::size_t n) { return n < 2400 && c == 0 ? static_cast<float> (0.05 * draw (99, static_cast<std::int64_t> (n))) : 0.0f; },
                          [&] (std::size_t n, float l, float r)
                          { if (n >= kFrom && n < kFrom + 4 * 480000) energy[(n - kFrom) / 480000] += static_cast<double> (l) * static_cast<double> (l) + static_cast<double> (r) * static_cast<double> (r); });
                CAPTURE (feedback, wear, wobble, energy[0], energy[1], energy[2], energy[3]);
                CHECK (energy[0] > 0.0);
                for (std::size_t i = 1; i < energy.size(); ++i)
                    CHECK (energy[i] <= energy[i - 1]);
            }
}

void sameTwice (int mode)
{
    // On a boundary of every block size.
    for (int effect = 0; effect < 5; ++effect)
    {
        const auto x = tools::makeSource (tools::Source::Pad, kRate, 3.0);
        tools::RenderSettings settings { with (still (mode, kWide), { { Id::MotionType, effect }, { Id::ShiftDepth, 50.0 }, { Id::Wear, 80.0 }, { Id::Drive, 60.0 }, { Id::Wobble, 80.0 },
                                                                      { Id::Feedback, 90.0 }, { Id::Time, 210.0 }, { Id::Width, 150.0 } }) };
        settings.changes = { { 1.024, Id::Stereo, 2.0 }, { 2.048, Id::Stereo, 0.0 }, { 2.048, Id::Width, 40.0 } };
        const auto reference = tools::render (x, settings);
        CHECK (difference (reference.channels[0], reference.channels[1]) > 0.01);
        for (const int block : { 128, 1, 32, 2048 })
        {
            settings.blockSize = block;
            CAPTURE (effect, block);
            CHECK (tools::render (x, settings).channels == reference.channels);
        }
    }
}
} // namespace

TEST_CASE ("Straight treats both channels alike, and keeps them apart", "[stereo]")
{
    const auto x = mono (tools::Source::Phrase, 2.0);
    auto left = x;
    std::fill (left.channels[1].begin(), left.channels[1].end(), 0.0f);
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
        {
            CAPTURE (mode, effect);
            const auto worn = with (asOpened (mode, kStraight), { { Id::MotionType, effect }, { Id::ShiftDepth, 50.0 }, { Id::Wear, 100.0 }, { Id::Wobble, 100.0 } });
            const auto both = play (x, worn, 1.0), one = play (left, worn, 1.0);
            CHECK (peakOf (both.channels[0], 0, both.frames()) > 0.05);
            CHECK (both.channels[0] == both.channels[1]);
            CHECK (one.channels[0] == both.channels[0]);
            CHECK (peakOf (one.channels[1], 0, one.frames()) == 0.0);
        }
}

// Two channels take shortcuts of their own through some filters; a single one does not.
TEST_CASE ("One channel sounds as it does with two", "[stereo]")
{
    const auto x = mono (tools::Source::Phrase, 2.0);
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
            for (int place = 0; place < (effect == 0 ? 1 : 2); ++place)
            {
                CAPTURE (mode, effect, place);
                const auto play = [&] (int channels)
                {
                    Engine engine;
                    for (const auto& [id, value] : with (asOpened (mode, kStraight), { { Id::MotionType, effect }, { Id::MotionPlace, place }, { Id::ShiftDepth, 50.0 }, { Id::Wear, 70.0 }, { Id::Feedback, 60.0 } }))
                        engine.setParameter (id, value);
                    engine.prepare (kRate, 128);
                    std::vector<float> left (x.frames()), right (x.frames());
                    for (std::size_t n = 0; n + 128 <= x.frames(); n += 128)
                    {
                        const std::array<const float*, 2> in { &x.channels[0][n], &x.channels[1][n] };
                        const std::array<float*, 2> out { &left[n], &right[n] };
                        { const tools::AudioThread audio; engine.process (in.data(), 2, out.data(), channels, 128); }
                    }
                    return left;
                };
                const auto one = play (1), two = play (2);
                CHECK (peakOf (two, 0, two.size()) > 0.05);
#if defined(__clang__)
                CHECK (difference (one, two) == 0.0);
#else
                CHECK (difference (one, two) < 1e-5); // GCC may fuse products and sums differently on each path
#endif
            }
}

TEST_CASE ("Wide leaves the left channel alone, and the right one comes 11 ms later", "[stereo]")
{
    const auto x = mono (tools::Source::Phrase, 2.0);
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const auto source = mono (tools::Source::Phrase, 1.0, rate);
        const auto y = play (source, still (0, kWide), 1.0);
        const auto shift = static_cast<std::size_t> (std::lround (0.011 * rate));
        // Share of the right channel that the left one, so many samples before, does not explain.
        const auto left = [&] (std::size_t late)
        {
            double rest = 0.0, all = 0.0;
            for (std::size_t n = late; n < y.frames(); ++n)
            {
                const double l = static_cast<double> (y.channels[0][n - late]), r = static_cast<double> (y.channels[1][n]);
                rest += (r - l) * (r - l);
                all += l * l;
            }
            return 10.0 * std::log10 (rest / all);
        };
        std::printf ("Wide, Clean neutral at %.1f kHz | right against left 11 ms before: %.1f dB, 1 ms off: %.1f dB | -25\n", rate / 1000.0, left (shift), left (shift + static_cast<std::size_t> (rate / 1000.0)));
        CHECK (peakOf (y.channels[1], 0, y.frames()) > 0.1);
        CHECK (left (shift) < -25.0); // the corner of its DC blocker lies higher
        CHECK (left (shift) < left (shift + 2));
        CHECK (left (shift) < left (shift - 2));
    }
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
        {
            CAPTURE (mode, effect);
            const Values worn { { Id::MotionType, effect }, { Id::Wear, 100.0 }, { Id::Wobble, 100.0 } };
            CHECK (play (x, with (asOpened (mode, kWide), worn), 1.0).channels[0] == play (x, with (asOpened (mode, kStraight), worn), 1.0).channels[0]);
        }
}

TEST_CASE ("Wide moves the heads in opposite ways, and draws apart", "[stereo]")
{
    for (int mode = 0; mode < 4; ++mode) // Diffuse moves inside its cloud
    {
        HeadPath path;
        path.prepare (96000.0, 96);
        path.setMode (static_cast<Mode> (mode));
        path.setTimeMs (375.0);
        path.setWobble (1.0);
        path.setWide (true);
        path.reset();
        double furthest = 0.0, unbalanced = 0.0;
        for (int n = 0; n < 5 * 96000; ++n)
        {
            path.advance();
            furthest = std::max (furthest, std::abs (path.now().to - 36000.0));
            unbalanced = std::max (unbalanced, std::abs (path.now().to + path.now().toRight - 72000.0));
        }
        CAPTURE (mode, furthest, unbalanced);
        CHECK (furthest > 50.0);
        CHECK (unbalanced < 1e-6);
    }
    // Hiss of Bucket and Tape at Wobble 0: what is left once the common sound is taken away has nothing in common.
    const auto x = mono (tools::Source::Pad, 3.0);
    for (const int mode : { 1, 2 })
    {
        const Values worn { { Id::Wear, 100.0 }, { Id::Feedback, 0.0 }, { Id::Time, 250.0 } };
        const auto same = play (x, with (still (mode, kStraight), worn), 0.5), wide = play (x, with (still (mode, kWide), worn), 0.5);
        double apart = 0.0, all = 0.0;
        for (std::size_t n = 528; n < same.frames(); ++n)
        {
            const double l = static_cast<double> (same.channels[0][n - 528]), r = static_cast<double> (wide.channels[1][n]);
            apart += (r - l) * (r - l);
            all += l * l;
        }
        std::printf ("Wide, %s, Wear 100, Wobble 0 | right without the left: %.1f dB under it\n", modeName (mode), 10.0 * std::log10 (all / apart));
        CHECK (apart > 1e-6 * all);
    }
}

TEST_CASE ("Ping-pong starts left and crosses at each repeat", "[stereo]")
{
    // Sound on the right side only: it starts on the left all the same.
    AudioBuffer x { 96000.0, { std::vector<float> (96000, 0.0f), std::vector<float> (96000, 0.0f) } };
    x.channels[1][0] = 0.4f;
    const auto y = play (x, with (still (0, kPingPong), { { Id::Time, 100.0 }, { Id::Feedback, 100.0 } }));
    for (std::size_t k = 1; k <= 8; ++k)
    {
        const auto& on = y.channels[k % 2 == 1 ? 0 : 1];
        const auto& off = y.channels[k % 2 == 1 ? 1 : 0];
        const double heard = peakOf (on, k * 9600 - 100, k * 9600 + 100), other = peakOf (off, k * 9600 - 100, k * 9600 + 100);
        CAPTURE (k, heard, other);
        CHECK (std::abs (heard - 0.4) < 2e-3); // the mean of both sides, twice as loud
        CHECK (other < 1e-3);                  // what the DC blocker leaves of the last repeat
    }
}

TEST_CASE ("Ping-pong says in mono what Straight says", "[stereo]")
{
    const auto x = tools::makeSource (tools::Source::Pad, 96000.0, 3.0); // two different sides
    auto quiet = x;
    for (auto& c : quiet.channels)
        for (float& v : c)
            v *= 0.2f; // nothing bends
    const Values values { { Id::Time, 300.0 }, { Id::Feedback, 80.0 } };
    const auto a = sum (play (quiet, with (still (0, kStraight), values), 1.0)), b = sum (play (quiet, with (still (0, kPingPong), values), 1.0));
    const double level = tools::integratedLufs (a), change = tools::integratedLufs (b) - level;
    std::printf ("Ping-pong, Clean neutral, two different sides | %.1f LUFS in mono, %+.3f LU from Straight | 0.05\n", level, change);
    CHECK (level > -45.0);
    CHECK (std::abs (change) < 0.05);
}

TEST_CASE ("Width never changes the mono sum, even under the guard", "[stereo][R15]")
{
    for (const double feedback : { 60.0, 125.0 }) // at 125 %, a loud input takes the effect past +3 dBFS
        for (const int stereo : { kStraight, kWide, kPingPong })
        {
            auto x = tools::makeSource (tools::Source::Pad, kRate, 3.0);
            if (feedback > 100.0)
                for (std::size_t n = 0; n < x.frames(); ++n)
                    for (std::uint32_t c = 0; c < 2; ++c)
                        x.channels[c][n] = 2.0f * x.channels[c][n] + static_cast<float> (0.5 * draw (98 + c, static_cast<std::int64_t> (n)));
            const auto at = [&] (double width) { return play (x, with (still (0, stereo), { { Id::Width, width }, { Id::Feedback, feedback }, { Id::Time, 150.0 } }), 1.0); };
            const auto one = at (100.0);
            for (const double width : { 0.0, 60.0, 200.0 })
            {
                const auto y = at (width);
                const double moved = difference (sum (y).channels[0], sum (one).channels[0]);
                const double peak = std::max (peakOf (y.channels[0], 0, y.frames()), peakOf (y.channels[1], 0, y.frames()));
                std::printf ("Width %.0f, %s, Feedback %.0f | the sum moves by %.1f dBFS, peak %.2f dBFS | -120 ; +6\n", width, stereoName (stereo), feedback, dbfs (moved), dbfs (peak));
                CAPTURE (stereo, feedback, width, moved, peak);
                CHECK (dbfs (moved) < -120.0);
                CHECK (dbfs (peak) <= 6.0);
                if (feedback > 100.0)
                    CHECK (dbfs (std::max (peakOf (one.channels[0], 0, one.frames()), peakOf (one.channels[1], 0, one.frames()))) > 3.0);
                // The dry sound, taken out by Mix, leaves its rounding.
                if (width == 0.0)
                    CHECK (difference (y.channels[0], y.channels[1]) < 1e-6);
                else
                    CHECK (difference (y.channels[0], y.channels[1]) > 0.01);
            }
        }
}

TEST_CASE ("A change of Stereo makes no jump", "[stereo]")
{
    // Same measure and same limit as R10: 1.5 times the worst setting held, plus 0.002.
    for (int mode = 0; mode < 5; ++mode)
    {
        const auto x = tools::makeSource (tools::Source::Pad, kRate, 8.0);
        const auto jump = [&] (int stereo, bool moves)
        {
            tools::RenderSettings settings { asOpened (mode, stereo) };
            if (moves)
                for (int i = 1; i < 30; ++i)
                    settings.changes.push_back ({ 0.25 * i, Id::Stereo, static_cast<double> ((i * i + i) / 2 % 3) });
            const auto y = tools::render (x, settings);
            double worst = 0.0;
            for (const auto& c : y.channels)
                for (std::size_t n = 1; n < c.size(); ++n)
                    worst = std::max (worst, std::abs (static_cast<double> (c[n]) - static_cast<double> (c[n - 1])));
            return worst;
        };
        const double held = std::max ({ jump (kStraight, false), jump (kWide, false), jump (kPingPong, false) }), moving = jump (kStraight, true);
        std::printf ("Stereo moving, %s | largest step %.4f, held %.4f | %.4f\n", modeName (mode), moving, held, 1.5 * held + 0.002);
        CAPTURE (mode, held, moving);
        CHECK (held > 0.001);
        CHECK (moving <= 1.5 * held + 0.002);
    }
}

TEST_CASE ("Back from Wide, both channels are the same again", "[stereo]")
{
    const auto x = mono (tools::Source::Phrase, 8.0);
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
        {
            tools::RenderSettings settings { with (asOpened (mode, kStraight), { { Id::MotionType, effect }, { Id::ShiftDepth, 50.0 }, { Id::Feedback, 0.0 } }) };
            settings.changes = { { 1.0, Id::Stereo, 1.0 }, { 3.0, Id::Stereo, 0.0 } };
            const auto y = tools::render (x, settings);
            const auto part = [&] (const std::vector<float>& c, double from, double to) { return std::vector<float> (c.begin() + static_cast<long> (from * kRate), c.begin() + static_cast<long> (to * kRate)); };
            CAPTURE (mode, effect);
            CHECK (difference (part (y.channels[0], 2.0, 3.0), part (y.channels[1], 2.0, 3.0)) > 0.01);
            const double left = difference (part (y.channels[0], 6.0, 8.0), part (y.channels[1], 6.0, 8.0));
            CAPTURE (left);
            CHECK (peakOf (y.channels[0], static_cast<std::size_t> (6.0 * kRate), y.frames()) > 0.05);
            CHECK (left < 2e-3); // filters forget, the steps of Digital keep a trace
        }
}

TEST_CASE ("With one output, Stereo and Width change nothing", "[stereo]")
{
    const auto phrase = mono (tools::Source::Phrase, 2.0).channels[0];
    std::array<std::vector<float>, 3> y;
    for (std::size_t stereo = 0; stereo < 3; ++stereo)
    {
        Engine engine;
        engine.setParameter (Id::Stereo, static_cast<double> (stereo));
        engine.setParameter (Id::Width, 200.0);
        engine.prepare (kRate, 512);
        y[stereo] = phrase;
        float* const channel = y[stereo].data();
        { const tools::AudioThread audio; engine.process (&channel, 1, &channel, 1, static_cast<int> (phrase.size())); }
    }
    CHECK (y[0] != phrase);
    CHECK (y[1] == y[0]);
    CHECK (y[2] == y[0]);
}

// Two sides that no longer move together lose 3 dB on average once added, some sounds more and some less, whatever the
// delay: hence a limit on the mean and another on each case (docs/adr/0007).
TEST_CASE ("R15 Wide in mono", "[R15][stereo]")
{
    constexpr double kMeanLossLu = 3.5, kWorstLossLu = 6.0;
    double sum = 0.0;
    int cases = 0;
    for (const auto& [name, source] : { std::pair { "phrase", tools::Source::Phrase }, std::pair { "pad", tools::Source::Pad } })
        for (int mode = 0; mode < 5; ++mode)
        {
            const double change = fromStraight (mode, kWide, mono (source, 6.0));
            std::printf ("R15 | %s, %s, Wide | %+.2f LU from Straight in mono | %.1f\n", modeName (mode), name, change, -kWorstLossLu);
            CAPTURE (name, mode, change);
            CHECK (change >= -kWorstLossLu);
            sum += change;
            ++cases;
        }
    const double mean = sum / cases;
    std::printf ("R15 | Mean of %d cases, Wide | %+.2f LU from Straight in mono | %.1f\n", cases, mean, -kMeanLossLu);
    CHECK (cases == 10);
    CHECK (mean >= -kMeanLossLu);
}

#define FOR_EACH_MODE(name, tag, call) \
    TEST_CASE (name ", Clean", tag "[stereo]") { constexpr int mode = 0; call; } \
    TEST_CASE (name ", Bucket", tag "[stereo]") { constexpr int mode = 1; call; } \
    TEST_CASE (name ", Tape", tag "[stereo]") { constexpr int mode = 2; call; } \
    TEST_CASE (name ", Digital", tag "[stereo]") { constexpr int mode = 3; call; } \
    TEST_CASE (name ", Diffuse", tag "[stereo]") { constexpr int mode = 4; call; }

FOR_EACH_MODE ("R15 In mono", "[R15]", goodInMono (mode))
FOR_EACH_MODE ("R04 Wide goes silent", "[R04]", calmsDown (mode, kWide))
FOR_EACH_MODE ("R04 Ping-pong goes silent", "[R04]", calmsDown (mode, kPingPong))
FOR_EACH_MODE ("At 100 % and under, nothing grows in Wide", "[stability]", neverGrows (mode, kWide))
FOR_EACH_MODE ("At 100 % and under, nothing grows in Ping-pong", "[stability]", neverGrows (mode, kPingPong))
FOR_EACH_MODE ("R07 Bounded in Wide and Ping-pong", "[R07]",
               for (const int stereo : { kWide, kPingPong }) for (const double worn : { 0.0, 100.0 }) for (int effect = 0; effect < 5; ++effect) bounded (mode, stereo, effect, worn, 20.0))
FOR_EACH_MODE ("R20 R21 Same samples for every block size and render, Stereo moving", "[R20][R21]", sameTwice (mode))

// The ten minutes of R07.
#define TEN_MINUTES(effect, name) \
    TEST_CASE ("R07 Bounded for 10 min in Wide, " name, "[R07][stereo]") { bounded (0, kWide, effect, 0.0, 600.0); } \
    TEST_CASE ("R07 Bounded for 10 min in Ping-pong, " name, "[R07][stereo]") { bounded (0, kPingPong, effect, 0.0, 600.0); }
TEN_MINUTES (1, "Phaser")
TEN_MINUTES (2, "Filter")
TEN_MINUTES (3, "Shift")
TEN_MINUTES (4, "Pitch")
