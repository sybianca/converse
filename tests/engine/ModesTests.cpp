// SPDX-License-Identifier: AGPL-3.0-only
// The five modes: R03, R05, R06, R11 to R13, R23 and R28. Each case prints "requirement | case | measure | limit".
// R03, R11 and R28 look at one repeat alone, so the source is shorter than Time: 1.5 s of a phrase, Time 2 s.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Analysis.h"
#include "Engine.h"
#include "Loudness.h"
#include "RenderCore.h"
#include "Sources.h"

using namespace converse;
using namespace converse::analysis;
using params::Id;
using tools::AudioBuffer;
using Values = std::vector<std::pair<Id, double>>;

namespace
{
constexpr std::array kNames { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
constexpr int kClean = 0, kBucket = 1, kTape = 2, kDigital = 3, kDiffuse = 4;
constexpr double kRepeatSeconds = 2.0;
constexpr double kAudibleDb = -80.0; // under the whole repeat: a band below both sides does not count

Values with (Values v, const Values& more)
{
    v.insert (v.end(), more.begin(), more.end());
    return v;
}

Values still (int mode) { return { { Id::Mode, mode }, { Id::Mix, 100.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 } }; }
Values asOpened (int mode) { return { { Id::Mode, mode }, { Id::Mix, 100.0 } }; } // Feedback 68, Drive 30, Wear 55, Wobble 35

AudioBuffer gesture (tools::Source source, double rate)
{
    auto b = tools::makeSource (source, rate, 1.5);
    return b;
}

AudioBuffer repeats (const AudioBuffer& x, const Values& values)
{
    tools::RenderSettings settings { with (values, { { Id::Time, 1000.0 * kRepeatSeconds } }) };
    settings.tailSeconds = 6.0 * kRepeatSeconds;
    return tools::render (x, settings);
}

// Repeat k alone, brought to 0 LUFS.
AudioBuffer repeat (const AudioBuffer& y, int k)
{
    AudioBuffer one { y.sampleRate, {} };
    const auto length = static_cast<std::ptrdiff_t> (kRepeatSeconds * y.sampleRate);
    for (const auto& c : y.channels)
        one.channels.emplace_back (c.begin() + k * length, c.begin() + (k + 1) * length);
    // Raised to 0 LUFS, a silent repeat would look like any other silent repeat, and pass.
    const double level = tools::integratedLufs (one);
    CAPTURE (k, level);
    REQUIRE (level > -60.0);
    const auto gain = static_cast<float> (std::pow (10.0, -level / 20.0));
    for (auto& c : one.channels)
        for (auto& v : c)
            v *= gain;
    return one;
}

struct Bands
{
    std::vector<double> hz, db;
};

Bands bandsOf (const AudioBuffer& one, double highestHz, double floorDb = kAudibleDb)
{
    const auto s = spectrum (one.channels[0], 0, one.frames(), one.sampleRate, false);
    const double total = decibels (s.band (20.0, 20000.0));
    Bands b { thirdOctaves (highestHz), {} };
    for (const double hz : b.hz)
        b.db.push_back (std::max (decibels (thirdOctave (s, hz)), total + floorDb));
    return b;
}

double meanDifference (const Bands& a, const Bands& b)
{
    double sum = 0.0;
    for (std::size_t i = 0; i < a.db.size(); ++i)
        sum += std::abs (a.db[i] - b.db[i]);
    return sum / static_cast<double> (a.db.size());
}

void fifthIsNew (int mode)
{
    for (const auto& [name, source] : { std::pair { "phrase", tools::Source::Phrase }, std::pair { "pluck", tools::Source::Pluck } })
    {
        const auto x = gesture (source, 48000.0);
        const auto y = repeats (x, mode == kClean ? still (mode) : asOpened (mode));
        const double change = meanDifference (bandsOf (repeat (y, 1), 16000.0), bandsOf (repeat (y, 5), 16000.0));
        std::printf ("R03 | %s, %s | %.2f dB | %s\n", kNames[static_cast<std::size_t> (mode)], name, change, mode == kClean ? "< 0.5" : ">= 3");
        CAPTURE (name, change);
        if (mode == kClean)
            CHECK (change < 0.5);
        else
            CHECK (change >= 3.0);
    }
}

// Digital truncates to 6 bits at Wear 100: 0.05 dB less at the input moves a band of one take by 1 to 3 dB, at one and
// the same rate. Its takes are therefore averaged, over levels 0.05 dB apart. The other modes need one take only.
Bands averageBands (int mode, double rate, int k, const Values& worn)
{
    const int takes = mode == kDigital ? 8 : 1;
    Bands sum;
    for (int take = 0; take < takes; ++take)
    {
        auto x = gesture (tools::Source::Phrase, rate);
        const auto gain = static_cast<float> (std::pow (10.0, -0.05 * take / 20.0));
        for (auto& channel : x.channels)
            for (auto& v : channel)
                v *= gain;
        const auto one = bandsOf (repeat (repeats (x, worn), k), 10000.0);
        if (take == 0)
            sum = { one.hz, std::vector<double> (one.hz.size(), 0.0) };
        for (std::size_t i = 0; i < one.db.size(); ++i)
            sum.db[i] += std::pow (10.0, one.db[i] / 10.0) / takes;
    }
    for (auto& v : sum.db)
        v = decibels (v);
    return sum;
}

void sameAtEveryRate (int mode, double rate)
{
    const Values worn = with (asOpened (mode), { { Id::Wear, 100.0 } });
    for (const int k : { 1, 5 })
    {
        const auto a = averageBands (mode, 48000.0, k, worn), b = averageBands (mode, rate, k, worn);
        double worst = 0.0, at = 0.0;
        for (std::size_t i = 0; i < a.db.size(); ++i)
            if (std::abs (a.db[i] - b.db[i]) > worst)
            {
                worst = std::abs (a.db[i] - b.db[i]);
                at = a.hz[i];
            }
        std::printf ("R11 | %s, %.1f kHz against 48, repeat %d | %.2f dB at %.0f Hz | 1\n", kNames[static_cast<std::size_t> (mode)], rate / 1000.0, k, worst, at);
        CAPTURE (rate, k, at);
        CHECK (worst <= 1.0);
    }
}

// First repeat of a steady tone at -12 dBFS.
Spectrum tone (int mode, double hz, double rate, double wear)
{
    AudioBuffer x { rate, { std::vector<float> (static_cast<std::size_t> (2.6 * rate)) } };
    for (std::size_t n = 0; n < x.frames(); ++n)
        x.channels[0][n] = static_cast<float> (0.2511886 * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (n) / rate));
    const auto y = tools::render (x, { with (still (mode), { { Id::Drive, 50.0 }, { Id::Wear, wear }, { Id::Feedback, 0.0 } }) });
    return spectrum (y.channels[0], static_cast<std::size_t> (0.6 * rate), y.frames(), rate, true);
}

struct Line
{
    double hz = 0.0, db = -999.0; // against the fundamental
};

// The strongest line that is not a harmonic, between 20 Hz and `highestHz`.
Line strangest (const Spectrum& s, double hz, double highestHz)
{
    constexpr double kLineWidthHz = 8.0;
    const double fundamental = s.band (hz - kLineWidthHz, hz + kLineWidthHz);
    Line worst;
    for (double f = 20.0; f < highestHz - kLineWidthHz; f += kLineWidthHz / 2.0)
    {
        const double nearest = std::max (1.0, std::round (f / hz)) * hz;
        if (std::abs (f - nearest) < 2.0 * kLineWidthHz)
            continue;
        const double db = decibels (s.band (f - kLineWidthHz / 2.0, f + kLineWidthHz / 2.0) / fundamental);
        if (db > worst.db)
            worst = { f, db };
    }
    return worst;
}

void noUnwantedAliasing (int mode)
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const double hz : { 5000.0, 9000.0 })
        {
            const auto worst = strangest (tone (mode, hz, rate, 0.0), hz, std::min (0.5 * rate, 20000.0));
            std::printf ("%s | %s, %.0f Hz at %.1f kHz | %.1f dBc at %.0f Hz | -60\n", mode == kDigital ? "R13" : "R12",
                         kNames[static_cast<std::size_t> (mode)], hz, rate / 1000.0, worst.db, worst.hz);
            CAPTURE (rate, hz, worst.db, worst.hz);
            CHECK (worst.db < -60.0);
        }
}

struct Run
{
    Engine engine;
    std::array<std::vector<float>, 2> block { std::vector<float> (128), std::vector<float> (128) };
    double rate;

    Run (const Values& values, double sampleRate) : rate (sampleRate)
    {
        for (const auto& [id, value] : values)
            engine.setParameter (id, value);
        engine.prepare (sampleRate, 128);
    }

    template <typename Input, typename Output>
    void play (double seconds, Input&& input, Output&& output)
    {
        for (double start = 0.0; start < seconds * rate; start += 128.0)
        {
            for (std::size_t i = 0; i < 128; ++i)
                block[0][i] = block[1][i] = input (static_cast<std::size_t> (start) + i);
            const std::array<float*, 2> p { block[0].data(), block[1].data() };
            { const tools::AudioThread audio; engine.process (p.data(), 2, p.data(), 2, 128); }
            for (std::size_t i = 0; i < 128; ++i)
                output (static_cast<std::size_t> (start) + i, block[0][i]);
        }
    }
};

double dbfs (double x) { return x > 0.0 ? 20.0 * std::log10 (x) : -999.0; }

void trueSilence (int mode)
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, 48000.0, 5.0);
    for (const double other : { 0.0, 100.0 })
    {
        Run run (with (still (mode), { { Id::Wear, 100.0 }, { Id::Drive, other }, { Id::Wobble, other }, { Id::Time, 100.0 }, { Id::Feedback, 95.0 } }), 48000.0);
        double peak = 0.0;
        run.play (65.0, [&] (std::size_t n) { return n < phrase.frames() ? phrase.channels[0][n] : 0.0f; },
                  [&] (std::size_t n, float y) { if (n >= 64 * 48000) peak = std::max (peak, static_cast<double> (std::abs (y))); });
        std::printf ("R05 | %s, Wear 100, Drive and Wobble %.0f | %.1f dBFS | %s\n", kNames[static_cast<std::size_t> (mode)], other, dbfs (peak), mode == kDigital ? "exact zero" : "-120");
        CAPTURE (other, dbfs (peak));
        if (mode == kDigital)
            CHECK (peak == 0.0);
        else
            CHECK (dbfs (peak) < -120.0);
    }
}

void noDc (int mode)
{
    for (const double hz : { 60.0, 220.0, 997.0 })
    {
        Run run (with (still (mode), { { Id::Drive, 100.0 }, { Id::Feedback, 125.0 } }), 48000.0);
        constexpr double kPeak = 1.7601725; // of sin a + 0.76 cos 2a, reached downwards
        double sum = 0.0, worst = 0.0;
        run.play (60.0, [&] (std::size_t n)
                  {
                      const double a = 2.0 * std::numbers::pi * hz * static_cast<double> (n) / 48000.0;
                      return static_cast<float> (0.5 * (std::sin (a) + 0.7601725 * std::cos (2.0 * a)) / kPeak);
                  },
                  [&] (std::size_t n, float y)
                  {
                      sum += static_cast<double> (y);
                      if (n % 48000 == 47999)
                      {
                          if (n > 2 * 48000)
                              worst = std::max (worst, std::abs (sum / 48000.0));
                          sum = 0.0;
                      }
                  });
        std::printf ("R06 | %s, Drive 100, %.0f Hz | %.1f dBFS | -60\n", kNames[static_cast<std::size_t> (mode)], hz, dbfs (worst));
        CAPTURE (hz, dbfs (worst));
        CHECK (dbfs (worst) < -60.0);
    }
}

// The rule behind "100 % is the exact limit": a quiet sound that goes round at 100 % never gains energy.
void neverGrows (int mode)
{
    for (const double wear : { 0.0, 10.0, 50.0, 100.0 })
        for (const double wobble : { 0.0, 100.0 })
        {
            // 25 ms is a whole number of ticks of the 32 kHz clock: the worst case for Digital.
            Run run (with (still (mode), { { Id::Wear, wear }, { Id::Wobble, wobble }, { Id::Time, 25.0 }, { Id::Feedback, 100.0 } }), 96000.0);
            std::array<double, 4> energy {};
            const auto noise = [] (std::size_t n) { return n < 2400 ? static_cast<float> (0.05 * draw (99, static_cast<std::int64_t> (n))) : 0.0f; };
            run.play (4 * 5.0, noise, [&] (std::size_t n, float y) { energy[std::min<std::size_t> (n / 480000, 3)] += static_cast<double> (y) * static_cast<double> (y); });
            CAPTURE (wear, wobble, energy[0], energy[1], energy[2], energy[3]);
            for (std::size_t i = 1; i < energy.size(); ++i)
                CHECK (energy[i] <= energy[i - 1]);
        }
}

void bounded (int mode)
{
    for (const auto& [drive, wear] : { std::pair { 0.0, 0.0 }, std::pair { 100.0, 0.0 }, std::pair { 100.0, 100.0 } })
    {
        Run run (with (still (mode), { { Id::Drive, drive }, { Id::Wear, wear }, { Id::Wobble, wear }, { Id::Feedback, 125.0 } }), 48000.0);
        float peak = 0.0f;
        bool finite = true;
        run.play (60.0, [] (std::size_t n) { return static_cast<float> (draw (98, static_cast<std::int64_t> (n))); },
                  [&] (std::size_t, float y) { peak = std::max (peak, std::abs (y)); finite = finite && std::isfinite (y); });
        std::printf ("R07 | %s, Drive %.0f, Wear and Wobble %.0f, 60 s | %.2f dBFS | +6\n", kNames[static_cast<std::size_t> (mode)], drive, wear, dbfs (static_cast<double> (peak)));
        CHECK (finite);
        CHECK (dbfs (static_cast<double> (peak)) <= 6.0);
    }
}

// 10 s at 125 %, then 0.
void calmsDown (int mode)
{
    const auto snare = tools::makeSource (tools::Source::Snare, 48000.0, 1.0);
    for (const double worn : { 0.0, 60.0 })
    {
        Run run (with (still (mode), { { Id::Wear, worn }, { Id::Drive, worn }, { Id::Wobble, worn }, { Id::Time, 375.0 }, { Id::Feedback, 125.0 } }), 48000.0);
        const auto once = [&] (std::size_t n) { return n < snare.frames() ? snare.channels[0][n] : 0.0f; };
        run.play (10.0, once, [] (std::size_t, float) {});
        run.engine.setParameter (Id::Feedback, 0.0);
        const double wait = 0.375 + (mode == kDiffuse ? 0.5 : 0.25);
        double after = 0.0;
        run.play (wait + 1.0, [] (std::size_t) { return 0.0f; },
                  [&] (std::size_t n, float y) { if (static_cast<double> (n) >= wait * 48000.0) after = std::max (after, static_cast<double> (std::abs (y))); });
        std::printf ("R04 | %s, Drive, Wear, Wobble %.0f | %.1f dBFS | -90\n", kNames[static_cast<std::size_t> (mode)], worn, dbfs (after));
        CHECK (dbfs (after) < -90.0);
    }
}

// 10 s at 125 %, then back to F %: docs/ARCHITECTURE.md, Fin de l'echo.
void diesInTime (int mode)
{
    const auto snare = tools::makeSource (tools::Source::Snare, 48000.0, 1.0);
    for (const bool worn : { false, true })
        for (const double feedback : { 50.0, 80.0, 90.0 })
        {
            constexpr double kTime = 0.25;
            Run run (with (worn ? asOpened (mode) : still (mode), { { Id::Time, 1000.0 * kTime }, { Id::Feedback, 125.0 } }), 48000.0);
            run.play (10.0, [&] (std::size_t n) { return n < snare.frames() ? snare.channels[0][n] : 0.0f; }, [] (std::size_t, float) {});
            run.engine.setParameter (Id::Feedback, feedback);
            const double limit = 1.1 * (std::ceil (90.0 / -dbfs (feedback / 100.0)) + 1.0) * kTime;
            double last = 0.0;
            run.play (1.5 * limit, [] (std::size_t) { return 0.0f; },
                      [&] (std::size_t n, float y) { if (dbfs (static_cast<double> (std::abs (y))) >= -90.0) last = static_cast<double> (n) / 48000.0; });
            std::printf ("R04 | %s, %s, back to %.0f %% | %.2f s | %.2f s\n", kNames[static_cast<std::size_t> (mode)], worn ? "as opened" : "neutral", feedback, last, limit);
            CAPTURE (worn, feedback, last, limit);
            CHECK (last <= limit);
        }
}

void sameTwice (int mode)
{
    const auto x = tools::makeSource (tools::Source::Phrase, 48000.0, 3.0);
    tools::RenderSettings settings { with (still (mode), { { Id::Wear, 80.0 }, { Id::Drive, 60.0 }, { Id::Wobble, 80.0 }, { Id::Feedback, 90.0 }, { Id::Time, 210.0 } }) };
    settings.changes = { { 1.024, Id::Wear, 20.0 }, { 2.048, Id::Wear, 100.0 } }; // on a boundary of every block size
    const auto reference = tools::render (x, settings);
    for (const int block : { 128, 1, 2048 })
    {
        settings.blockSize = block;
        CAPTURE (block);
        CHECK (tools::render (x, settings).channels == reference.channels);
    }
}
} // namespace

#define FOR_EACH_WORN_MODE(name, tag, function) \
    TEST_CASE (name ", Bucket", tag "[modes]") { function (kBucket); } \
    TEST_CASE (name ", Tape", tag "[modes]") { function (kTape); } \
    TEST_CASE (name ", Digital", tag "[modes]") { function (kDigital); } \
    TEST_CASE (name ", Diffuse", tag "[modes]") { function (kDiffuse); }

TEST_CASE ("R03 The fifth repeat equals the first, Clean", "[R03][modes]") { fifthIsNew (kClean); }
FOR_EACH_WORN_MODE ("R03 The fifth repeat is a new sound", "[R03]", fifthIsNew)
FOR_EACH_WORN_MODE ("R04 Feedback from 125 % to 0 brings silence in one pass", "[R04]", calmsDown)
TEST_CASE ("Tape and Digital get lighter above 104 %, and never gain", "[stability][modes]")
{
    constexpr double kFs = 96000.0;
    for (const Mode mode : { Mode::Tape, Mode::Digital })
        for (const double wear : { 0.0, 0.3, 0.55, 1.0 })
        {
            // Gain of one tone through the stage alone.
            const auto gainAt = [&] (double hz, double feedback)
            {
                WornShape shape;
                WornChannel channel;
                shape.prepare (kFs, 0.0);
                shape.set (mode, wear, 0.0, 375.0);
                shape.reset();
                channel.prepare (kFs);
                channel.reset();
                // Digital truncates: loud enough for its steps to be small.
                const double level = mode == Mode::Digital ? 0.3 : 1.0e-5;
                constexpr int kWindow = 19200;
                double sine = 0.0, cosine = 0.0;
                for (int n = 0; n < 2 * kWindow; ++n)
                {
                    shape.advance (0.0, feedback, n % 16 == 0);
                    const double a = 2.0 * std::numbers::pi * hz * n / kFs, y = channel.process (level * std::sin (a), shape);
                    if (n >= kWindow)
                    {
                        sine += y * std::sin (a);
                        cosine += y * std::cos (a);
                    }
                }
                return 2.0 * std::hypot (sine, cosine) / (kWindow * level);
            };
            for (const double feedback : { 1.06, 1.12, 1.25 })
            {
                double best = 0.0;
                for (double hz = 60.0; hz <= 6000.0; hz += hz < 600.0 ? 30.0 : 300.0)
                    best = std::max (best, gainAt (hz, feedback));
                std::printf ("Lighter | %s, Wear %.0f, Feedback %.0f | highest gain %.4f | 1\n", mode == Mode::Tape ? "Tape" : "Digital", 100.0 * wear, 100.0 * feedback, best);
                CAPTURE (wear, feedback, best);
                CHECK (best <= 1.0);
            }
            CHECK (gainAt (1500.0, 1.25) / gainAt (150.0, 1.25) > gainAt (1500.0, 1.04) / gainAt (150.0, 1.04));
            CHECK (gainAt (1500.0, 1.04) == gainAt (1500.0, 0.5));
        }
}

TEST_CASE ("The two ways through Digital never cancel out", "[modes]")
{
    // A steep and a gentle filter, bare and smoothed steps: added out of step, they once took 7.5 dB per pass at 2 kHz.
    for (const double rate : { 88200.0, 96000.0, 192000.0 })
        for (const double wear : { 0.0, 0.1, 0.2, 0.3, 0.45, 0.55 })
            for (const double hz : { 500.0, 1000.0, 2000.0 })
            {
                WornShape shape;
                WornChannel channel;
                shape.prepare (rate, 0.0);
                shape.set (Mode::Digital, wear, 0.0, 375.0);
                shape.reset();
                channel.prepare (rate);
                channel.reset();
                const int window = static_cast<int> (0.5 * rate);
                double sine = 0.0, cosine = 0.0;
                for (int n = 0; n < 2 * window; ++n)
                {
                    shape.advance (0.0, 1.0, n % 16 == 0);
                    const double a = 2.0 * std::numbers::pi * hz * n / rate, y = channel.process (0.3 * std::sin (a), shape);
                    if (n >= window)
                    {
                        sine += y * std::sin (a);
                        cosine += y * std::cos (a);
                    }
                }
                const double loss = -dbfs (2.0 * std::hypot (sine, cosine) / (0.3 * window));
                std::printf ("Digital, Wear %.0f at %.1f kHz | %.0f Hz loses %.2f dB per pass | 3\n", 100.0 * wear, rate / 1000.0, hz, loss);
                CAPTURE (rate, wear, hz, loss);
                CHECK (loss < 3.0);
            }
}

TEST_CASE ("Tape gives back what its filters take, and never more", "[stability][modes]")
{
    // Whole tenths of a kilohertz over 0.1 s: each window holds whole periods.
    for (const double rate : { 88200.0, 96000.0, 192000.0 })
        for (const double wear : { 0.0, 0.11, 0.33, 0.55, 0.78, 1.0 })
        {
            double best = 0.0;
            for (double hz = 60.0; hz <= 3000.0; hz += hz < 600.0 ? 10.0 : 100.0)
            {
                WornShape shape;
                WornChannel channel;
                shape.prepare (rate, 0.0);
                shape.set (Mode::Tape, wear, 0.0, 375.0);
                shape.reset();
                channel.prepare (rate);
                channel.reset();
                const int window = static_cast<int> (0.1 * rate);
                double sine = 0.0, cosine = 0.0;
                for (int n = 0; n < 8 * window; ++n)
                {
                    shape.advance (0.0, 1.0, n % 16 == 0);
                    const double a = 2.0 * std::numbers::pi * hz * n / rate;
                    const double y = channel.process (1.0e-5 * std::sin (a), shape); // under the hiss
                    sine += y * std::sin (a);
                    cosine += y * std::cos (a);
                    if (n % window == window - 1)
                    {
                        if (n > 2 * window)
                            best = std::max (best, 2.0e5 * std::hypot (sine, cosine) / window);
                        sine = cosine = 0.0;
                    }
                }
            }
            std::printf ("Tape alone | Wear %.0f at %.1f kHz | highest gain %.5f | 0.99 to 1\n", 100.0 * wear, rate / 1000.0, best);
            CAPTURE (rate, wear, best);
            CHECK (best <= 1.0);
            CHECK (best > 0.99);
        }
}

FOR_EACH_WORN_MODE ("R04 Feedback from 125 % to a lower value dies out in the computed time", "[R04]", diesInTime)
FOR_EACH_WORN_MODE ("R07 Bounded energy", "[R07]", bounded)
FOR_EACH_WORN_MODE ("R05 True silence", "[R05]", trueSilence)
FOR_EACH_WORN_MODE ("R06 No DC builds up", "[R06]", noDc)
FOR_EACH_WORN_MODE ("At 100 % nothing grows", "[stability]", neverGrows)
FOR_EACH_WORN_MODE ("R20 R21 Same samples for every block size and render", "[R20][R21]", sameTwice)

#define SAME_AT(rate) \
    TEST_CASE ("R11 Same sound at " #rate " Hz, Clean", "[R11][modes]") { sameAtEveryRate (kClean, rate); } \
    TEST_CASE ("R11 Same sound at " #rate " Hz, Bucket", "[R11][modes]") { sameAtEveryRate (kBucket, rate); } \
    TEST_CASE ("R11 Same sound at " #rate " Hz, Tape", "[R11][modes]") { sameAtEveryRate (kTape, rate); } \
    TEST_CASE ("R11 Same sound at " #rate " Hz, Digital", "[R11][modes]") { sameAtEveryRate (kDigital, rate); } \
    TEST_CASE ("R11 Same sound at " #rate " Hz, Diffuse", "[R11][modes]") { sameAtEveryRate (kDiffuse, rate); }
SAME_AT (44100)
SAME_AT (88200)
SAME_AT (96000)
SAME_AT (176400)
SAME_AT (192000)

TEST_CASE ("R12 No aliasing, Clean", "[R12][modes]") { noUnwantedAliasing (kClean); }
TEST_CASE ("R12 No aliasing, Bucket", "[R12][modes]") { noUnwantedAliasing (kBucket); }
TEST_CASE ("R12 No aliasing, Tape", "[R12][modes]") { noUnwantedAliasing (kTape); }
TEST_CASE ("R12 No aliasing, Diffuse", "[R12][modes]") { noUnwantedAliasing (kDiffuse); }
TEST_CASE ("R13 Digital at Wear 0 does not fold", "[R13][modes]") { noUnwantedAliasing (kDigital); }

TEST_CASE ("R13 Digital at Wear 60 folds to the same frequencies at every rate", "[R13][modes]")
{
    for (const double hz : { 5000.0, 9000.0 })
    {
        const auto a = tone (kDigital, hz, 44100.0, 60.0), b = tone (kDigital, hz, 192000.0, 60.0);
        for (double highest = 20000.0; const double part : { 1.0, 0.5, 0.25 })
        {
            const auto one = strangest (a, hz, highest * part), other = strangest (b, hz, highest * part);
            // The centre of each line, by its neighbourhood.
            const auto centre = [] (const Spectrum& s, double around)
            {
                double sum = 0.0, weighted = 0.0;
                for (auto k = static_cast<std::size_t> ((around - 12.0) / s.binHz); static_cast<double> (k) * s.binHz < around + 12.0; ++k)
                {
                    sum += s.power[k];
                    weighted += s.power[k] * static_cast<double> (k) * s.binHz;
                }
                return weighted / sum;
            };
            const double f1 = centre (a, one.hz), f2 = centre (b, other.hz);
            std::printf ("R13 | %.0f Hz, Wear 60, up to %.0f Hz | %.2f Hz (%.1f dBc) and %.2f Hz (%.1f dBc) | 1 Hz apart\n", hz, highest * part, f1, one.db, f2, other.db);
            CAPTURE (hz, part);
            CHECK (std::abs (f1 - f2) <= 1.0);
            if (part == 1.0)
                CHECK (one.db > -40.0); // it does fold
        }
    }
}

TEST_CASE ("R23 Diffuse keeps the beat", "[R23][modes]")
{
    for (const int mode : { kClean, kDiffuse })
        for (const double ms : { 250.0, 375.0, 750.0 })
    {
        auto x = tools::makeSource (tools::Source::Snare, 48000.0, 0.5);
        tools::RenderSettings settings { with (still (mode), { { Id::Wear, 100.0 }, { Id::Feedback, 60.0 }, { Id::Time, ms } }) };
        settings.tailSeconds = 7.0 * ms / 1000.0;
        const auto y = tools::render (x, settings).channels[0];
        // Envelope over 5 ms, dry hit included (Mix 100 takes it away, so it is put back).
        std::vector<double> e;
        for (std::size_t start = 0; start + 240 <= y.size(); start += 48)
        {
            double sum = 0.0;
            for (std::size_t n = start; n < start + 240; ++n)
            {
                const double v = static_cast<double> (y[n]) + (n < x.frames() ? static_cast<double> (x.channels[0][n]) : 0.0);
                sum += v * v;
            }
            e.push_back (std::sqrt (sum / 240.0));
        }
        const auto at = [&] (int lag)
        {
            double sum = 0.0;
            for (std::size_t i = 0; i + static_cast<std::size_t> (lag) < e.size(); ++i)
                sum += e[i] * e[i + static_cast<std::size_t> (lag)];
            return sum;
        };
        for (int k = 1; k <= 5; ++k)
        {
            const int period = static_cast<int> (ms), centre = k * period;
            double peak = 0.0, trough = 1e9;
            int where = 0;
            for (int lag = centre - period / 4; lag <= centre + period / 4; ++lag)
                if (at (lag) > peak)
                {
                    peak = at (lag);
                    where = lag;
                }
            for (int lag = centre - period; lag <= centre; ++lag)
                if (lag > centre - 3 * period / 4)
                    trough = std::min (trough, at (lag));
            const double depth = 20.0 * std::log10 (at (centre) / trough);
            std::printf ("R23 | %s, %.0f ms, repeat %d | %.1f dB over the trough, peak %+d ms off | 6\n", kNames[static_cast<std::size_t> (mode)], ms, k, depth, where - centre);
            CAPTURE (ms, k);
            // At 250 ms the snare itself, 350 ms long, fills the gaps: Clean only reaches 7 to 9 dB.
            if (ms > 300.0)
                CHECK (depth >= 6.0);
        }
    }
}

TEST_CASE ("R28 Voices at zero", "[R28][modes]")
{
    for (const auto& [name, source] : { std::pair { "phrase", tools::Source::Phrase }, std::pair { "pluck", tools::Source::Pluck } })
    {
        const auto x = gesture (source, 48000.0);
        const auto clean = bandsOf (repeat (repeats (x, still (kClean)), 5), 16000.0, -160.0);
        for (const int mode : { kBucket, kTape, kDigital, kDiffuse })
        {
            const auto voice = bandsOf (repeat (repeats (x, still (mode)), 5), 16000.0, -160.0);
            double high = 0.0, count = 0.0;
            for (std::size_t i = 0; i < voice.hz.size(); ++i)
                if (voice.hz[i] > 5000.0)
                {
                    high += clean.db[i] - voice.db[i];
                    count += 1.0;
                }
            std::printf ("R28 | %s, %s | %.2f dB darker above 5 kHz, %.2f dB apart overall | %s\n", kNames[static_cast<std::size_t> (mode)], name,
                         high / count, meanDifference (clean, voice), mode == kBucket ? ">= 3" : "for information");
            CAPTURE (name, mode);
            if (mode == kBucket)
                CHECK (high / count >= 3.0);
        }
    }
}

TEST_CASE ("R28 The grain of Digital is there with a sound, and gone without", "[R28][modes]")
{
    const auto grain = [] (int mode)
    {
        AudioBuffer x { 48000.0, { std::vector<float> (2 * 48000) } };
        for (std::size_t n = 0; n < x.frames(); ++n)
            x.channels[0][n] = static_cast<float> (0.25 * std::sin (2.0 * std::numbers::pi * 997.0 * static_cast<double> (n) / 48000.0));
        const auto y = tools::render (x, { with (still (mode), { { Id::Feedback, 0.0 } }) });
        const auto s = spectrum (y.channels[0], 38400, y.frames(), 48000.0, true);
        const double all = s.band (20.0, 20000.0), sine = s.band (985.0, 1009.0);
        return decibels ((all - sine) / sine);
    };
    const double clean = grain (kClean), digital = grain (kDigital);
    std::printf ("R28 | grain on a 997 Hz sine | Digital %.1f dB, Clean %.1f dB | 20 dB apart\n", digital, clean);
    CHECK (digital > clean + 20.0);

    Run run (still (kDigital), 48000.0);
    bool silent = true;
    run.play (2.0, [] (std::size_t) { return 0.0f; }, [&] (std::size_t, float y) { silent = silent && y == 0.0f; });
    CHECK (silent);
}
