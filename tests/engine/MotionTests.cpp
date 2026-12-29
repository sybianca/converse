// SPDX-License-Identifier: AGPL-3.0-only
// Motion, in the loop and after it: R14, and R02, R04 to R07, R11, R20 and R21 with each effect.
// Each case prints "requirement | case | measure | limit".
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "AudioThread.h"
#include "Analysis.h"
#include "Clocked.h"
#include "Engine.h"
#include "Loudness.h"
#include "Motion.h"
#include "RenderCore.h"
#include "Sources.h"

using namespace converse;
using namespace converse::analysis;
using params::Id;
using tools::AudioBuffer;
using Values = std::vector<std::pair<Id, double>>;

namespace
{
constexpr std::array kNames { "Off", "Phaser", "Filter", "Shift", "Pitch" };
constexpr int kPhaser = 1, kFilter = 2, kShift = 3, kPitch = 4;
constexpr double kLoop = 0.0, kPost = 1.0;
constexpr double kRate = 48000.0;

const char* nameOf (int effect) { return kNames[static_cast<std::size_t> (effect)]; }
double dbfs (double x) { return x > 0.0 ? 20.0 * std::log10 (x) : -999.0; }

Values with (Values v, const Values& more)
{
    v.insert (v.end(), more.begin(), more.end());
    return v;
}

Values clean (int effect, double place)
{
    return { { Id::Mode, 0.0 }, { Id::Mix, 100.0 }, { Id::Drive, 0.0 }, { Id::Wear, 0.0 }, { Id::Wobble, 0.0 }, { Id::MotionType, effect }, { Id::MotionPlace, place } };
}

AudioBuffer tone (double hz, double seconds, double rate = kRate)
{
    AudioBuffer x { rate, { std::vector<float> (static_cast<std::size_t> (seconds * rate)) } };
    for (std::size_t n = 0; n < x.frames(); ++n)
        x.channels[0][n] = static_cast<float> (0.25 * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (n) / rate));
    return x;
}

double lineDb (const Spectrum& s, double hz) { return decibels (s.band (hz - 4.0, hz + 4.0)); }

template <typename Input, typename Output>
void play (Engine& engine, double seconds, Input&& input, Output&& output)
{
    std::array<std::vector<float>, 2> block { std::vector<float> (128), std::vector<float> (128) };
    const std::array<float*, 2> p { block[0].data(), block[1].data() };
    for (std::size_t start = 0; static_cast<double> (start) < seconds * kRate; start += 128)
    {
        for (std::size_t i = 0; i < 128; ++i)
            block[0][i] = block[1][i] = input (start + i);
        { const tools::AudioThread audio; engine.process (p.data(), 2, p.data(), 2, 128); }
        for (std::size_t i = 0; i < 128; ++i)
            output (start + i, block[0][i]);
    }
}

void setUp (Engine& engine, const Values& values)
{
    for (const auto& [id, value] : values)
        engine.setParameter (id, value);
    engine.prepare (kRate, 128);
}

// Noise at 0 dBFS, 125 %, everything that resonates at its maximum.
void bounded (int effect, double place, double seconds, int mode, double worn, double semitones = 12.0)
{
    Engine engine;
    setUp (engine, with (clean (effect, place), { { Id::Mode, mode }, { Id::Drive, worn }, { Id::Wear, worn }, { Id::Feedback, 125.0 }, { Id::PhaserRes, 100.0 }, { Id::PhaserDepth, 100.0 },
                                                  { Id::FilterRes, 100.0 }, { Id::ShiftDepth, 100.0 }, { Id::PitchSemi, semitones } }));
    float peak = 0.0f;
    bool finite = true;
    play (engine, seconds, [] (std::size_t n) { return static_cast<float> (draw (98, static_cast<std::int64_t> (n))); },
          [&] (std::size_t, float y) { peak = std::max (peak, std::abs (y)); finite = finite && std::isfinite (y); });
    std::printf ("R07 | %s in %s, mode %d, Drive and Wear %.0f, %.0f s | %.2f dBFS | +6\n", nameOf (effect), place == kLoop ? "Loop" : "Post", mode, worn, seconds, dbfs (static_cast<double> (peak)));
    CHECK (finite);
    CHECK (dbfs (static_cast<double> (peak)) <= 6.0);
}

struct Bands
{
    std::vector<double> db;
};

constexpr double kRepeatSeconds = 2.0;

// Repeat k alone, at 0 LUFS, by third of octave.
Bands repeatBands (const AudioBuffer& y, int k)
{
    AudioBuffer one { y.sampleRate, {} };
    const auto length = static_cast<std::ptrdiff_t> (kRepeatSeconds * y.sampleRate);
    one.channels.emplace_back (y.channels[0].begin() + k * length, y.channels[0].begin() + (k + 1) * length);
    const double gainDb = -tools::integratedLufs (one);
    const auto s = spectrum (one.channels[0], 0, one.frames(), one.sampleRate, false);
    const double total = decibels (s.band (20.0, 20000.0));
    Bands b;
    for (const double hz : thirdOctaves (16000.0))
        b.db.push_back (std::max (decibels (thirdOctave (s, hz)), total - 80.0) + gainDb);
    return b;
}

double meanDifference (const Bands& a, const Bands& b)
{
    double sum = 0.0;
    for (std::size_t i = 0; i < a.db.size(); ++i)
        sum += std::abs (a.db[i] - b.db[i]);
    return sum / static_cast<double> (a.db.size());
}

AudioBuffer phraseRepeats (const Values& values, double rate = kRate)
{
    tools::RenderSettings settings { with (values, { { Id::Time, 1000.0 * kRepeatSeconds } }) };
    settings.tailSeconds = 6.0 * kRepeatSeconds;
    return tools::render (tools::makeSource (tools::Source::Phrase, rate, 1.5), settings);
}

void pilesUp (int effect, const Values& opened, const char* how, bool judged)
{
    const auto plain = phraseRepeats (opened);
    std::array<std::array<double, 2>, 2> change {};
    for (const double place : { kLoop, kPost })
    {
        const auto y = phraseRepeats (with (opened, { { Id::MotionType, effect }, { Id::MotionPlace, place } }));
        for (const int k : { 1, 5 })
            change[place == kLoop ? 0 : 1][k == 1 ? 0 : 1] = meanDifference (repeatBands (y, k), repeatBands (plain, k));
    }
    std::printf ("R14 | %s, %s | Loop %.2f then %.2f dB (x%.2f), Post %.2f then %.2f dB (x%.2f) | Loop x2, Post x0.8 to 1.2\n", nameOf (effect), how,
                 change[0][0], change[0][1], change[0][1] / change[0][0], change[1][0], change[1][1], change[1][1] / change[1][0]);
    if (! judged)
        return;
    CHECK (change[0][1] >= 2.0 * change[0][0]);
    CHECK (change[1][1] >= 0.8 * change[1][0]);
    CHECK (change[1][1] <= 1.2 * change[1][0]);
}

// A quiet sound that goes round at 100 % never gains energy.
void neverGrows (int effect, const Values& more)
{
    Engine engine;
    setUp (engine, with (with (clean (effect, kLoop), { { Id::Time, 25.0 }, { Id::Feedback, 100.0 } }), more));
    std::array<double, 5> energy {};
    play (engine, 10.0, [] (std::size_t n) { return n < 1200 ? static_cast<float> (0.05 * draw (99, static_cast<std::int64_t> (n))) : 0.0f; },
          [&] (std::size_t n, float y) { energy[std::min<std::size_t> (n / 96000, 4)] += static_cast<double> (y) * static_cast<double> (y); });
    CAPTURE (nameOf (effect), more[0].second, more[1].second, energy[0], energy[1], energy[2], energy[3], energy[4]);
    for (std::size_t i = 1; i < energy.size(); ++i)
        CHECK (energy[i] <= energy[i - 1]);
}

// 10 s at 125 %, then 0: in every mode, as it opens and at Drive, Wear and Wobble 0.
void calmsDown (int effect, int mode, bool worn)
{
    const auto snare = tools::makeSource (tools::Source::Snare, kRate, 1.0);
    Engine engine;
    const Values values = worn ? Values { { Id::Mix, 100.0 }, { Id::MotionType, effect } } : clean (effect, kLoop);
    setUp (engine, with (values, { { Id::Mode, mode }, { Id::Time, 375.0 }, { Id::Feedback, 125.0 } }));
    play (engine, 10.0, [&] (std::size_t n) { return n < snare.frames() ? snare.channels[0][n] : 0.0f; }, [] (std::size_t, float) {});
    engine.setParameter (Id::Feedback, 0.0);
    const double wait = 0.375 + (mode == 4 ? 0.5 : 0.25); // Diffuse: SPEC.md, R04
    double after = 0.0;
    play (engine, wait + 1.0, [] (std::size_t) { return 0.0f; },
          [&] (std::size_t n, float y) { if (static_cast<double> (n) >= wait * kRate) after = std::max (after, static_cast<double> (std::abs (y))); });
    std::printf ("R04 | %s in Loop, mode %d, %s | %.1f dBFS | -90\n", nameOf (effect), mode, worn ? "as opened" : "neutral", dbfs (after));
    CAPTURE (mode, worn);
    CHECK (dbfs (after) < -90.0);
}

TEST_CASE ("Pitch leaves nothing piling up under what can be heard", "[motion]")
{
    const auto snare = tools::makeSource (tools::Source::Snare, kRate, 1.0);
    for (const double semitones : { -12.0, -7.0, -5.0, -1.0 })
        for (const double feedback : { 95.0, 110.0, 125.0 })
        {
            Engine engine;
            setUp (engine, with (clean (4, kLoop), { { Id::PitchSemi, semitones }, { Id::Time, 250.0 }, { Id::Feedback, feedback } }));
            AudioBuffer last { kRate, { std::vector<float>() } };
            play (engine, 12.0, [&] (std::size_t n) { return n < snare.frames() ? snare.channels[0][n] : 0.0f; },
                  [&] (std::size_t n, float y) { if (static_cast<double> (n) >= 8.0 * kRate) last.channels[0].push_back (y); });
            const auto s = spectrum (last.channels[0], 0, last.frames(), kRate, false);
            const double under = decibels (s.band (1.0, 30.0)), heard = decibels (s.band (40.0, 20000.0));
            std::printf ("Pitch %.0f, Feedback %.0f | under 30 Hz %.1f dB, above 40 Hz %.1f dB | 10 dB apart, or silence\n", semitones, feedback, under, heard);
            CAPTURE (semitones, feedback, under, heard);
            CHECK ((under < heard - 10.0 || under < -90.0));
            if (semitones == -12.0 && feedback > 100.0)
                CHECK (heard > -40.0); // the fall stops on its floor
        }
}

TEST_CASE ("R07 Pitch on its floor stays bounded", "[R07][motion]")
{
    for (int mode = 0; mode < 5; ++mode)
        bounded (4, kLoop, 60.0, mode, mode % 2 == 0 ? 0.0 : 100.0, -12.0);
}

void trueSilence (int effect)
{
    const auto phrase = tools::makeSource (tools::Source::Phrase, kRate, 5.0);
    Engine engine;
    setUp (engine, with (clean (effect, kLoop), { { Id::Wear, 100.0 }, { Id::Time, 100.0 }, { Id::Feedback, 95.0 } }));
    double peak = 0.0;
    play (engine, 65.0, [&] (std::size_t n) { return n < phrase.frames() ? phrase.channels[0][n] : 0.0f; },
          [&] (std::size_t n, float y) { if (n >= 64 * 48000) peak = std::max (peak, static_cast<double> (std::abs (y))); });
    std::printf ("R05 | %s in Loop | %.1f dBFS | -120\n", nameOf (effect), dbfs (peak));
    CHECK (dbfs (peak) < -120.0);
}

void noDc (int effect)
{
    Engine engine;
    setUp (engine, with (clean (effect, kLoop), { { Id::Drive, 100.0 }, { Id::Feedback, 125.0 } }));
    double sum = 0.0, worst = 0.0;
    play (engine, 60.0, [] (std::size_t n)
          {
              const double a = 2.0 * std::numbers::pi * 220.0 * static_cast<double> (n) / kRate;
              return static_cast<float> (0.5 * (std::sin (a) + 0.7601725 * std::cos (2.0 * a)) / 1.7601725);
          },
          [&] (std::size_t n, float y)
          {
              sum += static_cast<double> (y);
              if (n % 48000 == 47999)
              {
                  if (n > 2 * 48000)
                      worst = std::max (worst, std::abs (sum / kRate));
                  sum = 0.0;
              }
          });
    std::printf ("R06 | %s in Loop | %.1f dBFS | -60\n", nameOf (effect), dbfs (worst));
    CHECK (dbfs (worst) < -60.0);
}
} // namespace

#define FOR_EACH_EFFECT(name, tag, call) \
    TEST_CASE (name ", Phaser", tag "[motion]") { constexpr int effect = kPhaser; call; } \
    TEST_CASE (name ", Filter", tag "[motion]") { constexpr int effect = kFilter; call; } \
    TEST_CASE (name ", Shift", tag "[motion]") { constexpr int effect = kShift; call; } \
    TEST_CASE (name ", Pitch", tag "[motion]") { constexpr int effect = kPitch; call; }

FOR_EACH_EFFECT ("R04 Motion lets the echo go silent", "[R04]", for (int mode = 0; mode < 5; ++mode) for (const bool worn : { false, true }) calmsDown (effect, mode, worn))
FOR_EACH_EFFECT ("R05 True silence with Motion", "[R05]", trueSilence (effect))
FOR_EACH_EFFECT ("R06 No DC builds up with Motion", "[R06]", noDc (effect))
FOR_EACH_EFFECT ("R07 Bounded energy for 10 min in Loop", "[R07]", bounded (effect, kLoop, 600.0, 0, 0.0))
FOR_EACH_EFFECT ("R14 Loop piles up, Post does not", "[R14]", pilesUp (effect, { { Id::Mix, 100.0 } }, "as opened", false);
                 pilesUp (effect, { { Id::Mix, 100.0 }, { Id::MotionRate, 0.5 } }, "as opened, a cycle per repeat", false);
                 pilesUp (effect, with (clean (0, kLoop), { { Id::MotionRate, 0.5 } }), "Clean, a cycle per repeat", true))
FOR_EACH_EFFECT ("R07 Bounded energy in the other modes, and in Post", "[R07]",
                 bounded (effect, kPost, 20.0, 0, 0.0); for (int mode = 1; mode < 5; ++mode) bounded (effect, kLoop, 20.0, mode, 100.0))

TEST_CASE ("No effect amplifies, at any frequency and setting", "[motion][stability]")
{
    for (const double rate : { 88200.0, 192000.0 })
        for (int effect = 1; effect <= 4; ++effect)
            for (const double resonance : { 0.0, 0.5, 1.0 })
                for (int type = 0; type < (effect == kFilter ? 3 : 1); ++type)
                {
                    double loudest = 0.0;
                    for (double hz = 25.0; hz < 21000.0; hz *= 1.19)
                    {
                        MotionSettings s;
                        s.effect = static_cast<MotionEffect> (effect);
                        s.phaserResonance = s.filterResonance = resonance;
                        s.filterType = static_cast<FilterType> (type);
                        s.rateHz = 0.02;
                        s.filterHz = 300.0 + 6000.0 * resonance;
                        MotionShape shape;
                        MotionChannel channel;
                        shape.prepare (rate, 0.0);
                        shape.set (s);
                        shape.reset();
                        channel.prepare (rate);
                        channel.reset();
                        double peak = 0.0;
                        const int count = static_cast<int> (0.35 * rate);
                        for (int n = 0; n < count; ++n)
                        {
                            shape.advance (1.0, n % 16 == 0, 16);
                            const double y = channel.process (std::sin (2.0 * std::numbers::pi * hz * n / rate), shape, MotionPlace::Loop);
                            if (n > count / 2)
                                peak = std::max (peak, std::abs (y));
                        }
                        loudest = std::max (loudest, peak);
                    }
                    CAPTURE (nameOf (effect), rate, resonance, type, loudest);
                    CHECK (loudest <= 1.0015); // 0.013 dB: the sampling of a peak, and the ripple of Shift
                }
}

TEST_CASE ("At 100 % nothing grows, whatever Motion does", "[motion][stability]")
{
    for (const double amount : { 0.0, 100.0 })
        for (const double rate : { 0.3, 12.0 })
        {
            neverGrows (kPhaser, { { Id::PhaserDepth, amount }, { Id::PhaserRes, amount }, { Id::MotionRate, rate } });
            for (const double type : { 0.0, 1.0, 2.0 })
                neverGrows (kFilter, { { Id::FilterType, type }, { Id::FilterRes, amount }, { Id::MotionRate, rate } });
            for (const double hz : { -400.0, -35.0, 35.0, 1000.0 })
                neverGrows (kShift, { { Id::ShiftHz, hz }, { Id::ShiftDepth, amount }, { Id::MotionRate, rate } });
        }
    for (const double semitones : { -12.0, -5.0, 0.0, 7.0, 12.0 })
        for (const double grain : { 10.0, 120.0 })
            neverGrows (kPitch, { { Id::PitchSemi, semitones }, { Id::PitchFine, 13.0 }, { Id::PitchGrain, grain } });
}

TEST_CASE ("Shift moves every frequency by the same amount, once a pass", "[motion]")
{
    for (const double rate : { 44100.0, 48000.0, 192000.0 })
        for (const double shift : { 35.0, -200.0, 1000.0 })
            for (const double hz : { 440.0, 5000.0 })
            {
                const auto x = tone (hz, 1.9, rate);
                tools::RenderSettings settings { with (clean (kShift, kLoop), { { Id::ShiftHz, shift }, { Id::Time, 2000.0 }, { Id::Feedback, 100.0 } }) };
                settings.tailSeconds = 5.0;
                const auto y = tools::render (x, settings).channels[0];
                const auto second = [&] (double s) { return static_cast<std::size_t> (s * rate); };
                const auto once = spectrum (y, second (2.4), second (3.8), rate, true), twice = spectrum (y, second (4.4), second (5.8), rate, true);
                const double level = lineDb (spectrum (x.channels[0], second (0.2), second (1.6), rate, true), hz);
                const double first = lineDb (once, hz + shift) - level, again = lineDb (twice, hz + 2.0 * shift) - level;
                const double image = lineDb (once, std::abs (hz - shift)) - level, left = lineDb (once, hz) - level;
                CAPTURE (rate, shift, hz, first, again, image, left);
                CHECK (std::abs (first) < 0.1);
                CHECK (std::abs (again) < 0.2);
                CHECK (image < -60.0); // the other side band
                CHECK (left < -60.0);
            }
}

TEST_CASE ("Pitch transposes, and its repeats stay on Time", "[motion][R02]")
{
    for (const auto& [semitones, grain] : { std::pair { 12.0, 45.0 }, std::pair { -12.0, 45.0 }, std::pair { 7.0, 120.0 }, std::pair { -5.0, 22.0 }, std::pair { 0.0, 45.0 } })
    {
        const double ratio = std::exp2 (semitones / 12.0);
        const auto y = tools::render (tone (440.0, 3.0), { with (clean (kPitch, kPost), { { Id::PitchSemi, semitones }, { Id::PitchGrain, grain }, { Id::Feedback, 0.0 } }) }).channels[0];
        const auto s = spectrum (y, 48000, y.size(), kRate, true);
        // A grain spreads each line into several, 2 / grain apart.
        const double near = s.band (440.0 * ratio - 60.0, 440.0 * ratio + 60.0), all = s.band (20.0, 20000.0);
        CAPTURE (semitones, grain, near / all);
        CHECK (near / all > 0.95);

        // Centre of a short burst after 1 and 3 passes, averaged over several places in the grains.
        for (const double place : { kLoop, kPost })
            for (const double time : { 20.0, 375.0 })
            {
                double error = 0.0;
                constexpr int kStarts = 16;
                for (int i = 0; i < kStarts; ++i)
                {
                    const double start = 0.4 + 0.0037 * i;
                    AudioBuffer x { kRate, { std::vector<float> (static_cast<std::size_t> (2.0 * kRate), 0.0f) } };
                    const double width = std::min (0.25 * time, 20.0) / 1000.0;
                    for (std::size_t n = 0; n < x.frames(); ++n)
                    {
                        const double t = static_cast<double> (n) / kRate - start;
                        if (std::abs (t) < width)
                            x.channels[0][n] = static_cast<float> (0.25 * std::pow (std::cos (0.5 * std::numbers::pi * t / width), 2) * std::sin (2.0 * std::numbers::pi * 2000.0 * t));
                    }
                    const auto e = tools::render (x, { with (clean (kPitch, place), { { Id::PitchSemi, semitones }, { Id::PitchGrain, grain }, { Id::Time, time }, { Id::Feedback, 0.0 } }) }).channels[0];
                    double sum = 0.0, moment = 0.0;
                    for (std::size_t n = 0; n < e.size(); ++n)
                    {
                        const double p = static_cast<double> (e[n]) * static_cast<double> (e[n]);
                        sum += p;
                        moment += p * (static_cast<double> (n) / kRate - start);
                    }
                    error += (1000.0 * moment / sum - time) / kStarts;
                }
                std::printf ("R02 | Pitch %+.0f, grain %.0f ms, %s, Time %.0f ms | %+.2f ms | 1\n", semitones, grain, place == kLoop ? "Loop" : "Post", time, error);
                CHECK (std::abs (error) <= 1.0);
            }
    }
}

TEST_CASE ("Motion sounds the same at every rate", "[motion][R11]")
{
    for (int effect = 1; effect <= 4; ++effect)
    {
        // At +12 the fifth repeat is five octaves up: nothing is left to compare.
        const Values values = with (clean (effect, kLoop), { { Id::PitchSemi, -3.0 } });
        const auto reference = phraseRepeats (values);
        for (const double rate : { 44100.0, 96000.0, 192000.0 })
        {
            const auto other = phraseRepeats (values, rate);
            for (const int k : { 1, 5 })
            {
                const auto a = repeatBands (reference, k), b = repeatBands (other, k);
                double worst = 0.0;
                for (std::size_t i = 0; i < a.db.size() && thirdOctaves (16000.0)[i] < 10500.0; ++i)
                    worst = std::max (worst, std::abs (a.db[i] - b.db[i]));
                std::printf ("R11 | %s, %.1f kHz against 48, repeat %d | %.2f dB | 1\n", nameOf (effect), rate / 1000.0, k, worst);
                CAPTURE (effect, rate, k);
                CHECK (worst <= 1.0);
            }
        }
    }
}

TEST_CASE ("R20 R21 Motion: same samples for every block size and render", "[motion][R20][R21]")
{
    const auto x = tools::makeSource (tools::Source::Phrase, kRate, 3.0);
    for (int effect = 1; effect <= 4; ++effect)
    {
        tools::RenderSettings settings { with (clean (effect, kLoop), { { Id::Time, 210.0 }, { Id::Feedback, 90.0 }, { Id::ShiftDepth, 50.0 } }) };
        settings.changes = { { 1.024, Id::MotionPlace, 1.0 }, { 2.048, Id::MotionType, static_cast<double> (effect % 4 + 1) } }; // on a boundary of every block size
        const auto reference = tools::render (x, settings);
        for (const int block : { 128, 1, 2048 })
        {
            settings.blockSize = block;
            CAPTURE (effect, block);
            CHECK (tools::render (x, settings).channels == reference.channels);
        }
    }
}
