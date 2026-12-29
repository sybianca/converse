// SPDX-License-Identifier: AGPL-3.0-only
// converse-load: what the engine costs, as a share of one core (R24). Blocks of 128 samples, settings as opened.
//     converse-load [seconds of sound per take]    the average load, playing, with changes of mode, and at rest
//     converse-load blocks                         the longest single block while the mode changes without a rest
// Each case keeps the best of a few takes: anything else that runs on the machine only makes a take longer. For the blocks,
// the same session is played again and again, and each block keeps its own best time.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

#include "Engine.h"
#include "Sources.h"

namespace
{
using namespace converse;
using params::Id;

constexpr int kBlock = 128, kTakes = 3;

void setUp (Engine& engine, int mode, int effect, int stereo)
{
    engine.setParameter (Id::Mode, mode);
    engine.setParameter (Id::MotionType, effect);
    engine.setParameter (Id::Stereo, stereo);
    engine.setParameter (Id::Width, 120.0);
    engine.setParameter (Id::ShiftDepth, 50.0);
    engine.setParameter (Id::Duck, 100.0); // both gains on the move
    engine.setParameter (Id::DuckDry, 50.0);
}

double threadSeconds() noexcept
{
#if defined(CLOCK_THREAD_CPUTIME_ID)
    std::timespec t {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double> (t.tv_sec) + 1.0e-9 * static_cast<double> (t.tv_nsec);
#else
    return static_cast<double> (std::clock()) / CLOCKS_PER_SEC; // too coarse for one block
#endif
}

struct Blocks
{
    double middle, longest; // share of the time a block lasts, in percent
};

// A second of sound. `everyMs`: from one mode to the next, all five in turn; 0: no change.
Blocks eachBlock (double rate, int size, int effect, int stereo, double everyMs)
{
    constexpr int kSessions = 25;
    static const auto phrase = tools::makeSource (tools::Source::Phrase, 48000.0, 4.0);
    const auto count = static_cast<std::size_t> (rate / size);
    std::vector<double> best (count, 1.0e9);
    std::array<std::vector<float>, 2> block { std::vector<float> (static_cast<std::size_t> (size)), std::vector<float> (static_cast<std::size_t> (size)) };
    const std::array<float*, 2> p { block[0].data(), block[1].data() };
    Engine engine;
    setUp (engine, 2, effect, stereo);
    engine.prepare (rate, size);
    for (int session = 0; session < kSessions; ++session)
    {
        engine.setParameter (Id::Mode, 2.0);
        engine.reset();
        int last = 0;
        for (std::size_t b = 0; b < count; ++b)
        {
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < static_cast<std::size_t> (size); ++i)
                    block[c][i] = phrase.channels[c][(b * static_cast<std::size_t> (size) + i) % phrase.frames()];
            const double start = threadSeconds();
            if (everyMs > 0.0)
                if (const int turn = static_cast<int> (1000.0 * static_cast<double> (b) * size / rate / everyMs); turn != last)
                {
                    last = turn;
                    engine.setParameter (Id::Mode, (2 + turn) % 5);
                }
            engine.process (p.data(), 2, p.data(), 2, size);
            best[b] = std::min (best[b], threadSeconds() - start);
        }
    }
    std::sort (best.begin(), best.end());
    const double percent = 100.0 * rate / size;
    return { percent * best[count / 2], percent * best.back() };
}

int blocks()
{
    std::printf ("Shift, Wide, all five modes in turn. Share of the time a block lasts: middle block, then the longest.\n");
    for (const double rate : { 48000.0, 192000.0 })
        for (const int size : { 32, 128, 1024 })
        {
            std::printf ("%3.0f kHz, blocks of %4d |", rate / 1000.0, size);
            for (const double every : { 0.0, 250.0, 61.0, 20.0 })
            {
                const auto r = eachBlock (rate, size, 3, 1, every);
                if (every > 0.0)
                    std::printf (" every %.0f ms", every);
                else
                    std::printf (" no change");
                std::printf (" %.2f %.2f %% |", r.middle, r.longest);
            }
            std::printf ("\n");
        }
    return 0;
}

// `other`: a mode to change to and back from every `changeMs`; -1: none.
double share (double rate, int mode, int effect, int stereo, double seconds, int other = -1, double changeMs = 0.0, bool rest = false)
{
    static const auto phrase = tools::makeSource (tools::Source::Phrase, 48000.0, 4.0); // its rate does not matter here
    Engine engine;
    setUp (engine, mode, effect, stereo);
    engine.prepare (rate, kBlock);
    std::array<std::vector<float>, 2> block { std::vector<float> (kBlock), std::vector<float> (kBlock) };
    const std::array<float*, 2> p { block[0].data(), block[1].data() };
    const auto count = static_cast<std::size_t> (seconds * rate / kBlock);
    if (rest) // long enough to fall asleep
        for (std::size_t b = 0; b < static_cast<std::size_t> (4.0 * rate / kBlock); ++b)
            engine.process (p.data(), 2, p.data(), 2, kBlock);
    double best = 1e9;
    for (int take = 0; take < kTakes; ++take)
    {
        const std::clock_t start = std::clock();
        for (std::size_t b = 0; b < count; ++b)
        {
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < kBlock; ++i)
                    block[c][i] = rest ? 0.0f : phrase.channels[c][(b * kBlock + i) % phrase.frames()];
            if (other >= 0)
            {
                const auto every = std::max<std::size_t> (1, static_cast<std::size_t> (changeMs * rate / 1000.0 / kBlock));
                if (b % every == 0)
                    engine.setParameter (Id::Mode, (b / every) % 2 == 0 ? other : mode);
            }
            engine.process (p.data(), 2, p.data(), 2, kBlock);
        }
        best = std::min (best, static_cast<double> (std::clock() - start) / CLOCKS_PER_SEC);
    }
    return 100.0 * best * rate / static_cast<double> (count * kBlock);
}
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1 && std::strcmp (argv[1], "blocks") == 0)
        return blocks();
    const double seconds = argc > 1 ? std::atof (argv[1]) : 1.0;
    constexpr std::array kModes { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
    constexpr std::array kEffects { "Off", "Phaser", "Filter", "Shift", "Pitch" };
    double worst = 0.0;
    for (const double rate : { 48000.0, 192000.0 })
        for (int mode = 0; mode < 5; ++mode)
            for (int effect = 0; effect < 5; ++effect)
            {
                std::printf ("%3.0f kHz %-8s %-7s |", rate / 1000.0, kModes[static_cast<std::size_t> (mode)], kEffects[static_cast<std::size_t> (effect)]);
                for (int stereo = 0; stereo < 3; ++stereo)
                {
                    const double cost = share (rate, mode, effect, stereo, seconds);
                    worst = std::max (worst, cost);
                    std::printf (" %s %.2f %%", stereo == 0 ? "Straight" : stereo == 1 ? "Wide" : "Ping-pong", cost);
                }
                std::printf ("\n");
            }
    std::printf ("worst %.2f %% of one core, 5 allowed (R24)\n", worst);

    // Two chains run during a change of mode. Four changes a second, then without a rest.
    double worstFour = 0.0, worstAlways = 0.0;
    for (int mode = 0; mode < 5; ++mode)
        for (int other = mode + 1; other < 5; ++other)
        {
            const double four = share (192000.0, mode, 3, 1, seconds, other, 250.0), always = share (192000.0, mode, 3, 1, seconds, other, 61.0);
            worstFour = std::max (worstFour, four);
            worstAlways = std::max (worstAlways, always);
            std::printf ("192 kHz Shift Wide, %s and %s | a change every 250 ms %.2f %%, always changing %.2f %%\n", kModes[static_cast<std::size_t> (mode)],
                         kModes[static_cast<std::size_t> (other)], four, always);
        }
    std::printf ("worst with changes of mode %.2f %%, always changing %.2f %%\n", worstFour, worstAlways);

    double worstRest = 0.0;
    for (int mode = 0; mode < 5; ++mode)
        worstRest = std::max (worstRest, share (192000.0, mode, 3, 1, seconds, -1, 0.0, true));
    std::printf ("worst at rest %.2f %%\n", worstRest);
    return 0;
}
