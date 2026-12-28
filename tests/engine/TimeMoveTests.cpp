// SPDX-License-Identifier: AGPL-3.0-only
// What is heard while Time moves: R09, and R08 for Time. Each case prints "requirement | case | measure | limit".
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Analysis.h"
#include "HeadPath.h"
#include "RenderCore.h"

using namespace converse;
using namespace converse::analysis;
using params::Id;
using tools::AudioBuffer;

namespace
{
constexpr std::array kNames { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
constexpr double kRate = 48000.0;
constexpr double kMoveAt = 1.0;       // seconds
constexpr double kSteadyCents = 5.0;

AudioBuffer sine (double hz, double level, double seconds)
{
    AudioBuffer x { kRate, { std::vector<float> (static_cast<std::size_t> (seconds * kRate)) } };
    for (std::size_t n = 0; n < x.frames(); ++n)
        x.channels[0][n] = static_cast<float> (level * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (n) / kRate));
    return x;
}

// Pitch against `hz` in cents, one value per millisecond from the move on, each over 12 ms.
std::vector<double> pitchAfterMove (int mode, double hz, double from, double to, double wear)
{
    tools::RenderSettings settings { { { Id::Mode, mode }, { Id::Mix, 100.0 }, { Id::Feedback, 0.0 }, { Id::Drive, 0.0 }, { Id::Wear, wear },
                                       { Id::Wobble, 0.0 }, { Id::Time, from } } };
    settings.changes = { { kMoveAt, Id::Time, to } };
    const auto y = tools::render (sine (hz, 0.25, kMoveAt + 5.0), settings).channels[0];

    constexpr std::size_t kWindow = 576, kHop = 48;
    std::vector<std::complex<double>> shifted;
    for (std::size_t n = static_cast<std::size_t> (kMoveAt * kRate) - kWindow; n < y.size(); ++n)
        shifted.push_back (static_cast<double> (y[n]) * std::polar (1.0, -2.0 * std::numbers::pi * hz * static_cast<double> (n) / kRate));
    std::vector<std::complex<double>> level;
    for (std::size_t start = 0; start + kWindow <= shifted.size(); start += kHop)
    {
        std::complex<double> sum = 0.0;
        for (std::size_t n = 0; n < kWindow; ++n)
            sum += shifted[start + n] * (1.0 - std::cos (2.0 * std::numbers::pi * static_cast<double> (n) / kWindow));
        level.push_back (sum);
    }
    std::vector<double> cents;
    for (std::size_t i = 1; i < level.size(); ++i)
    {
        // A strong bend leaves the window: far from the pitch, whatever it is.
        if (std::abs (level[i]) < 0.02 * std::abs (level.back()))
        {
            cents.push_back (cents.empty() ? 0.0 : cents.back());
            continue;
        }
        const double turn = std::arg (level[i] * std::conj (level[i - 1])) / (2.0 * std::numbers::pi);
        cents.push_back (1200.0 * std::log2 (std::max (0.01, 1.0 + turn * kRate / kHop / hz)));
    }
    return cents;
}

// Milliseconds until the pitch is back for good.
int settledAfter (const std::vector<double>& cents)
{
    int last = 0;
    for (std::size_t i = 0; i < cents.size(); ++i)
        if (std::abs (cents[i]) > kSteadyCents)
            last = static_cast<int> (i) + 1;
    return last;
}

double most (const std::vector<double>& v)
{
    double m = 0.0;
    for (const double x : v)
        m = std::max (m, std::abs (x));
    return m;
}

HeadPath headAt (Mode mode, double ms, double rate)
{
    HeadPath path;
    path.prepare (rate, 96);
    path.setMode (mode);
    path.setTimeMs (ms);
    path.reset();
    return path;
}

// Level above 5 kHz of a 220.25 Hz sine, while Time does `changes`.
double highsDb (int mode, double worn, double timeMs, const std::vector<tools::RenderSettings::Change>& changes)
{
    tools::RenderSettings settings { { { Id::Mode, mode }, { Id::Mix, 100.0 }, { Id::Drive, worn > 0.0 ? 30.0 : 0.0 }, { Id::Wear, worn }, { Id::Wobble, 0.0 }, { Id::Time, timeMs } } };
    settings.changes = changes;
    const auto y = tools::render (sine (220.25, 0.2511886, 6.0), settings).channels[0];
    const auto s = spectrum (y, 96000, y.size(), kRate, true);
    constexpr double kWindowPower = 0.2580; // of the Blackman-Harris window
    return decibels (s.band (5000.0, 24000.0) / kWindowPower / 4.0);
}
} // namespace

TEST_CASE ("R09 Time moves in the way of each mode", "[R09]")
{
    // 440 Hz is the stimulus of R09. 443 Hz as well: 440 Hz falls in phase with itself 125 ms away, which hides a crossfade.
    for (const auto& [from, to] : { std::pair { 375.0, 250.0 }, std::pair { 250.0, 375.0 } })
        for (int mode = 0; mode < 5; ++mode)
        {
            const auto cents = pitchAfterMove (mode, 440.0, from, to, 0.0);
            const int ms = settledAfter (cents);
            std::printf ("R09 | %s, %.0f to %.0f ms | %.0f cents at most, steady after %d ms\n", kNames[static_cast<std::size_t> (mode)], from, to, most (cents), ms);
            CAPTURE (mode, from, to);
            switch (static_cast<Mode> (mode))
            {
                case Mode::Clean: case Mode::Diffuse: CHECK (most (cents) <= kSteadyCents); break;
                case Mode::Bucket: CHECK (most (cents) > 100.0); CHECK (ms < 300); break;
                case Mode::Tape: CHECK (most (cents) > 100.0); CHECK (ms >= 400); CHECK (ms <= 1500); break;
                case Mode::Digital: CHECK (most (cents) > 100.0); break;
            }
        }
    const auto worn = pitchAfterMove (4, 440.0, 375.0, 250.0, 55.0);
    std::printf ("R09 | Diffuse, Wear 55, 375 to 250 ms | %.1f cents at most | 5\n", most (worn));
    CHECK (most (worn) <= kSteadyCents);
}

TEST_CASE ("R09 Digital moves by at least three steps of steady speed", "[R09]")
{
    auto path = headAt (Mode::Digital, 375.0, 96000.0);
    path.setTimeMs (250.0);
    double previous = path.now().to, speed = 0.0;
    int steps = 0, length = 0;
    for (int n = 0; n < 96000; ++n)
    {
        path.advance();
        const double now = path.now().to - previous;
        previous = path.now().to;
        length = std::abs (now - speed) < 1e-9 ? length + 1 : 0;
        speed = now;
        if (length == 3000 && std::abs (speed) > 0.003) // 31 ms of one speed, 5 cents off at least
            ++steps;
    }
    std::printf ("R09 | Digital | %d steps | 3\n", steps);
    CHECK (steps >= 3);
    CHECK (path.now().to == 24000.0);
}

TEST_CASE ("A sliding head never jumps, keeps its speed within bounds and lands on its target", "[R09][heads]")
{
    for (const auto mode : { Mode::Bucket, Mode::Tape, Mode::Digital })
        for (const double rate : { 88200.0, 192000.0 })
            for (const auto& [from, to] : { std::pair { 2000.0, 20.0 }, std::pair { 20.0, 2000.0 }, std::pair { 375.0, 376.0 } })
            {
                auto path = headAt (mode, from, rate);
                path.setTimeMs (to);
                double previous = path.now().to, fastest = 0.0, slowest = 0.0, beyond = 0.0;
                const double target = std::round (to * rate / 1000.0);
                int arrived = 0;
                for (int n = 1; n < static_cast<int> (6.0 * rate); ++n)
                {
                    path.advance();
                    const double now = path.now().to;
                    fastest = std::max (fastest, previous - now);
                    slowest = std::max (slowest, now - previous);
                    beyond = std::max (beyond, from > to ? target - now : now - target);
                    if (now != target)
                        arrived = n;
                    previous = now;
                }
                CAPTURE (static_cast<int> (mode), rate, from, to, fastest, slowest, beyond, arrived / rate);
                CHECK (fastest <= (mode == Mode::Tape ? HeadPath::kFastestTape : HeadPath::kFastest) + 1e-6);
                CHECK (slowest <= HeadPath::kSlowest + 1e-6);
                CHECK (beyond < 0.001 * rate); // under a millisecond past the target
                CHECK (previous == target);
                CHECK (arrived / rate < 5.0);
            }
}

TEST_CASE ("A slow gesture starts gently in Bucket and Tape", "[R09][heads]")
{
    // The loop plays the start of the gesture again at each pass: a sharp one is heard as a step every Time.
    // 375 to 250 ms in 4 s, one value every 5 ms: 60 cents once the head follows.
    for (const auto mode : { Mode::Bucket, Mode::Tape })
    {
        auto path = headAt (mode, 375.0, 96000.0);
        std::vector<double> cents;
        double previous = path.now().to;
        for (int n = 0; n < 96000; ++n)
        {
            if (n % 480 == 0)
                path.setTimeMs (375.0 * std::pow (250.0 / 375.0, n / 384000.0));
            path.advance();
            cents.push_back (1200.0 * std::log2 (1.0 + previous - path.now().to));
            previous = path.now().to;
        }
        double steepest = 0.0;
        for (std::size_t n = 1920; n < cents.size(); ++n) // over 20 ms
            steepest = std::max (steepest, std::abs (cents[n] - cents[n - 1920]));
        std::printf ("Slow gesture | %s | %.0f cents at most in 20 ms, %.0f after 1 s | 20\n", kNames[static_cast<std::size_t> (mode)], steepest, cents.back());
        CHECK (steepest < 20.0);
        CHECK (cents.back() > 50.0);
    }
}

TEST_CASE ("Diffuse keeps its echo when Time falls from 2 s to 20 ms", "[R09]")
{
    // Its cloud, sized for 2 s, is then longer than Time: the loop head must not run past the present.
    tools::RenderSettings settings { { { Id::Mode, 4.0 }, { Id::Mix, 100.0 }, { Id::Wear, 100.0 }, { Id::Feedback, 100.0 }, { Id::Time, 2000.0 } } };
    settings.changes = { { 2.5, Id::Time, 20.0 } };
    auto x = sine (330.0, 0.1, 8.0);
    std::fill (x.channels[0].begin() + 96000, x.channels[0].end(), 0.0f);
    const auto y = tools::render (x, settings).channels[0];
    const auto level = [&] (double from)
    {
        double sum = 0.0;
        for (std::size_t n = static_cast<std::size_t> (from * kRate); n < static_cast<std::size_t> ((from + 0.5) * kRate); ++n)
            sum += static_cast<double> (y[n]) * static_cast<double> (y[n]);
        return sum;
    };
    const double before = level (2.0); // the first repeat, just before the move
    CHECK (decibels (level (3.0) / before) > -6.0);
    for (double t = 2.5; t <= 7.5; t += 0.5)
        CHECK (level (t) <= 1.2 * before); // 0.8 dB: the input ends in the first slice
}

TEST_CASE ("Changing the mode while Time slides stays continuous", "[heads]")
{
    auto path = headAt (Mode::Tape, 375.0, 96000.0);
    path.setTimeMs (250.0);
    double from = path.now().to, to = from, fade = 1.0;
    for (int n = 0; n < 192000; ++n)
    {
        if (n == 20000) path.setMode (Mode::Clean);
        if (n == 60000) path.setMode (Mode::Digital);
        if (n == 60010) path.setTimeMs (500.0);
        if (n == 90000) path.setMode (Mode::Bucket);
        path.advance();
        const auto& now = path.now();
        // A head may only jump while it is not heard.
        const bool restarted = now.fade < 1e-3 && fade == 1.0;
        if (restarted)
            REQUIRE (std::abs (now.from - to) <= HeadPath::kFastestTape);
        else
            REQUIRE (std::abs (now.to - to) <= HeadPath::kFastestTape + 1e-6);
        from = now.from;
        to = now.to;
        fade = now.fade;
    }
    CHECK (from >= 0.0);
    CHECK (to == 48000.0);
}

TEST_CASE ("R08 Moving Time never clicks", "[R08]")
{
    std::vector<tools::RenderSettings::Change> jumps, sweep;
    for (int i = 0; i < 40; ++i) // 8 a second
        jumps.push_back ({ 1.0 + 0.125 * i, Id::Time, i % 2 == 0 ? 250.0 : 375.0 });
    for (int i = 0; i < 1800; ++i) // there and back every 2 s, one value per block
    {
        const double t = 128.0 * i / kRate;
        sweep.push_back ({ 1.0 + t, Id::Time, 312.5 + 62.5 * std::cos (std::numbers::pi * t) });
    }
    for (int mode = 0; mode < 5; ++mode)
        for (const double worn : { 0.0, 55.0 })
        {
            const double held = std::max (highsDb (mode, worn, 375.0, {}), highsDb (mode, worn, 250.0, {}));
            const double jumping = highsDb (mode, worn, 375.0, jumps), sweeping = highsDb (mode, worn, 375.0, sweep);
            std::printf ("R08 | %s, Wear %.0f | held %.1f, 8 jumps a second %.1f, sweep %.1f dBFS | %s\n", kNames[static_cast<std::size_t> (mode)], worn, held, jumping, sweeping,
                         mode == 0 && worn == 0.0 ? "-70" : "held + 3");
            CAPTURE (mode, worn, held, jumping, sweeping);
            CHECK (std::max (jumping, sweeping) < (mode == 0 && worn == 0.0 ? -70.0 : held + 3.0));
        }
}
