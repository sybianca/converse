// SPDX-License-Identifier: AGPL-3.0-only
// The echo sleeps in silence, and wakes as if it never had (docs/adr/0011).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Engine.h"
#include "Sources.h"

using namespace converse;
using params::Id;
using Values = std::vector<std::pair<Id, double>>;
using Channels = std::array<std::vector<float>, 2>;

namespace
{
constexpr double kRate = 48000.0;

struct Rig
{
    explicit Rig (const Values& values, bool sleeps = true, double rate = kRate)
    {
        for (const auto& [id, value] : values)
            engine.setParameter (id, value);
        engine.setSleepEnabled (sleeps);
        engine.prepare (rate, 2048);
    }

    // `size` gives the length of the next block.
    template <typename Size>
    Channels play (Channels x, Size&& size)
    {
        for (std::size_t from = 0; from < x[0].size();)
        {
            const int n = static_cast<int> (std::min (x[0].size() - from, static_cast<std::size_t> (size())));
            const std::array<float*, 2> p { x[0].data() + from, x[1].data() + from };
            const tools::AudioThread audio;
            engine.process (p.data(), 2, p.data(), 2, n);
            from += static_cast<std::size_t> (n);
        }
        return x;
    }
    Channels play (const Channels& x)
    {
        return play (x, [] { return 128; });
    }

    // Silence until it sleeps, one sample at a time: how many it took, or -1.
    long long untilAsleep (double seconds)
    {
        const auto most = static_cast<long long> (seconds * kRate);
        for (long long n = 0; n < most; ++n)
        {
            if (engine.asleep())
                return n;
            play (silence (1));
        }
        return -1;
    }

    static Channels silence (std::size_t frames) { return { std::vector<float> (frames), std::vector<float> (frames) }; }

    Engine engine;
};

Channels phrase (double seconds)
{
    // From its first sound on: zeros before it would be more sleep.
    const auto s = tools::makeSource (tools::Source::Phrase, kRate, seconds);
    const auto& c = s.channels[0];
    const std::vector<float> x (std::find_if (c.begin(), c.end(), [] (float y) { return std::abs (y) > 1.0e-5f; }), c.end());
    return { x, x };
}

Values busy (int mode, int effect)
{
    return { { Id::Mode, mode }, { Id::MotionType, effect }, { Id::MotionPlace, (mode + effect) % 2 }, { Id::Stereo, (mode + effect) % 3 }, { Id::Mix, 100.0 },
             { Id::Time, 90.0 }, { Id::Feedback, 50.0 }, { Id::Drive, 40.0 }, { Id::Wear, 60.0 }, { Id::Wobble, 70.0 }, { Id::Width, 130.0 } };
}

} // namespace

TEST_CASE ("Waking sounds as if the effect had never slept, in every mode and effect", "[sleep]")
{
    const auto sound = phrase (1.0);
    double worst = 0.0, digital = 0.0;
    for (int mode = 0; mode < 5; ++mode)
        for (int effect = 0; effect < 5; ++effect)
            for (int stereo = 0; stereo < 3; ++stereo)
            {
                auto values = busy (mode, effect);
                values.emplace_back (Id::Stereo, stereo);
                Rig sleeping (values), awake (values, false);
                for (auto* const rig : { &sleeping, &awake })
                {
                    rig->play (sound);
                    rig->play (Rig::silence (static_cast<std::size_t> (20.37 * kRate)));
                }
                CAPTURE (mode, effect, stereo);
                REQUIRE (sleeping.engine.asleep());
                const auto a = sleeping.play (sound), b = awake.play (sound);
                CHECK_FALSE (sleeping.engine.asleep());
                double apart = 0.0, loud = 0.0, energyA = 0.0, energyB = 0.0;
                for (std::size_t c = 0; c < 2; ++c)
                    for (std::size_t n = 0; n < a[c].size(); ++n)
                    {
                        const double x = static_cast<double> (a[c][n]), y = static_cast<double> (b[c][n]);
                        apart = std::max (apart, std::abs (x - y));
                        loud = std::max (loud, std::abs (y));
                        energyA += x * x;
                        energyB += y * y;
                    }
                CHECK (loud > 0.05);
                if (mode == 3) // its sampling clock does not catch up
                {
                    const double level = std::abs (10.0 * std::log10 (energyA / energyB));
                    digital = std::max (digital, level);
                    CHECK (level < 0.5);
                }
                else
                {
                    worst = std::max (worst, apart);
                    CHECK (apart < 3.2e-5); // -90 dBFS, as in Confine
                }
            }
    std::printf ("CNVS-25 | after 20 s of silence, against an engine kept awake | %.1f dBFS apart; Digital, level %.2f dB apart | -90; 0.5\n",
                 20.0 * std::log10 (std::max (worst, 1e-30)), digital);
}

TEST_CASE ("After hours of sleep the synced sweep is still on its beat", "[sleep]")
{
    // Post Filter on a steady tone: how the level moves tells where the sweep is. 4/1 at 120 BPM lasts 8 s, and the
    // engine sleeps for a whole number of them.
    const Values values { { Id::Mode, 0.0 }, { Id::Mix, 100.0 }, { Id::Time, 20.0 }, { Id::Feedback, 0.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 },
                          { Id::MotionType, 2.0 }, { Id::MotionPlace, 1.0 }, { Id::MotionSync, 1.0 } };
    auto tone = Rig::silence (8 * 48000);
    for (std::size_t n = 0; n < tone[0].size(); ++n)
        tone[0][n] = tone[1][n] = static_cast<float> (0.2 * std::sin (2.0 * std::numbers::pi * 1000.0 * static_cast<double> (n) / kRate));
    Rig rig (values);
    const auto first = rig.play (tone);
    auto quiet = Rig::silence (48000);
    for (int second = 0; second < 2 * 3600; ++second)
        rig.play (quiet, [] { return 2048; });
    CHECK (rig.engine.asleep());
    const auto again = rig.play (tone);
    double apart = 0.0;
    for (std::size_t n = 4800; n < first[0].size(); ++n)
        apart = std::max (apart, std::abs (static_cast<double> (first[0][n] - again[0][n])));
    CHECK (apart < 1.0e-3);
}

TEST_CASE ("What sleep takes away is under -140 dBFS", "[sleep]")
{
    const auto sound = phrase (1.0);
    double worst = 0.0;
    for (int mode = 0; mode < 5; ++mode)
    {
        Rig awake (busy (mode, 0), false), sleeping (busy (mode, 0));
        awake.play (sound);
        sleeping.play (sound);
        const auto took = sleeping.untilAsleep (12.0);
        REQUIRE (took > 0);
        awake.play (Rig::silence (static_cast<std::size_t> (took)));
        for (const auto& c : awake.play (Rig::silence (10 * 48000)))
            for (const float y : c)
                worst = std::max (worst, std::abs (static_cast<double> (y)));
        CAPTURE (mode);
        CHECK (worst <= 1.0e-7);
    }
    std::printf ("CNVS-25 | loudest sound lost to sleep | %.1f dBFS | -140\n", worst > 0.0 ? 20.0 * std::log10 (worst) : -999.0);
}

TEST_CASE ("R20 The block size changes nothing across sleep and waking", "[R20][sleep]")
{
    auto x = phrase (1.0);
    for (auto& c : x)
    {
        const auto sound = c;
        c.resize (9 * 48000 + 77, 0.0f); // asleep about 5 s after the phrase
        c.insert (c.end(), sound.begin(), sound.end());
    }
    std::mt19937 rng (5);
    std::uniform_int_distribution<int> any (1, 2048);
    for (int mode = 0; mode < 5; ++mode)
    {
        const auto values = busy (mode, mode);
        const auto reference = Rig (values).play (x);
        CAPTURE (mode);
        Rig probe (values);
        auto start = x;
        for (auto& c : start)
            c.resize (8 * 48000);
        probe.play (start);
        REQUIRE (probe.engine.asleep());
        CHECK (Rig (values).play (x, [] { return 1; }) == reference);
        CHECK (Rig (values).play (x, [] { return 2048; }) == reference);
        CHECK (Rig (values).play (x, [&] { return any (rng); }) == reference);
    }
}

TEST_CASE ("The longest echo is heard to its end", "[sleep]")
{
    // One sound every 2 s at the longest Time: the silences between the repeats must not send it to sleep.
    for (const double feedback : { 60.0, 99.0, 100.0 })
    {
        Rig rig ({ { Id::Mode, 0.0 }, { Id::Mix, 100.0 }, { Id::Time, 2000.0 }, { Id::Feedback, feedback }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } });
        auto x = Rig::silence (20 * 48000);
        x[0][0] = x[1][0] = 0.5f;
        const auto y = rig.play (x);
        CAPTURE (feedback);
        CHECK_FALSE (rig.engine.asleep());
        for (std::size_t repeat = 1; repeat < 10; ++repeat)
            CHECK (std::abs (y[0][repeat * 96000]) > 0.3 * std::pow (feedback / 100.0, static_cast<double> (repeat)));
    }
}

TEST_CASE ("Above 100 percent of Feedback only an exact silence sleeps", "[sleep]")
{
    Values values { { Id::Mode, 0.0 }, { Id::Mix, 100.0 }, { Id::Time, 20.0 }, { Id::Feedback, 110.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } };
    Rig never (values);
    never.play (Rig::silence (4 * 48000));
    CHECK (never.engine.asleep());

    // A whisper at -160 dBFS comes back up, as it does without sleep.
    Rig faint (values), awake (values, false);
    auto x = Rig::silence (10 * 48000);
    for (std::size_t n = 0; n < 480; ++n)
        x[0][n] = x[1][n] = 1.0e-8f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 440.0 * static_cast<double> (n) / kRate));
    const auto y = faint.play (x);
    CHECK (y == awake.play (x));
    CHECK (*std::max_element (y[0].end() - 48000, y[0].end()) > 0.1f);
}

TEST_CASE ("A setting or a tempo that changes wakes it, and a sound under Bypass does not", "[sleep]")
{
    Rig rig ({ { Id::Feedback, 30.0 }, { Id::TimeSync, 11.0 } });
    const auto asleep = [&] { rig.play (Rig::silence (4 * 48000)); return rig.engine.asleep(); };
    CHECK (asleep());
    rig.engine.setParameter (Id::Wear, 80.0);
    rig.play (Rig::silence (1));
    CHECK_FALSE (rig.engine.asleep());
    CHECK (asleep());
    rig.engine.setParameter (Id::Wear, 80.0); // the same value again
    rig.engine.setTempo (120.0);
    rig.play (Rig::silence (1));
    CHECK (rig.engine.asleep());
    rig.engine.setTempo (90.0);
    rig.play (Rig::silence (1));
    CHECK_FALSE (rig.engine.asleep());

    rig.engine.setParameter (Id::Bypass, 1.0);
    const auto x = phrase (8.0);
    CHECK (rig.play (x)[0].back() == x[0].back());
    CHECK (rig.engine.asleep()); // the loop hears nothing
    rig.engine.setParameter (Id::Bypass, 0.0);
    CHECK (rig.play (x) != x);
}

TEST_CASE ("A move of Time ends before sleep", "[sleep]")
{
    // From 2000 to 20 ms, Bucket slides for 3.9 s.
    Rig rig ({ { Id::Mode, 1.0 }, { Id::Time, 2000.0 }, { Id::Feedback, 0.0 } });
    rig.play (Rig::silence (4 * 48000));
    CHECK (rig.engine.asleep());
    rig.engine.setParameter (Id::Time, 20.0);
    rig.play (Rig::silence (static_cast<std::size_t> (3.2 * kRate)));
    CHECK_FALSE (rig.engine.asleep());
    rig.play (Rig::silence (3 * 48000)); // the lengths of Diffuse follow Time for 6 s, in every mode
    CHECK (rig.engine.asleep());
}

TEST_CASE ("Ducking goes on while the echo sleeps", "[sleep][duck]")
{
    const auto x = phrase (8.0);
    Rig sleeping ({ { Id::Bypass, 0.0 }, { Id::Mix, 0.0 }, { Id::DuckDry, 80.0 }, { Id::DuckSource, 1.0 }, { Id::DuckThreshold, -40.0 } });
    Rig awake ({ { Id::Bypass, 0.0 }, { Id::Mix, 0.0 }, { Id::DuckDry, 80.0 }, { Id::DuckSource, 1.0 }, { Id::DuckThreshold, -40.0 } }, false);
    for (auto* const rig : { &sleeping, &awake })
    {
        auto y = Rig::silence (x[0].size());
        const std::array<const float*, 2> side { x[0].data(), x[1].data() };
        const std::array<float*, 2> p { y[0].data(), y[1].data() };
        rig->engine.process (p.data(), 2, p.data(), 2, static_cast<int> (y[0].size()), side.data(), 2);
    }
    CHECK (sleeping.engine.asleep());
    CHECK_FALSE (awake.engine.asleep());
    CHECK (sleeping.engine.takeDuckReductionDb() > 10.0f);
    CHECK (sleeping.play (x) == awake.play (x)); // the same gain on waking
}
