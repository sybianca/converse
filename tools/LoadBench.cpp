// SPDX-License-Identifier: AGPL-3.0-only
// converse-load: what the engine costs, as a share of one core (R24). Blocks of 128 samples, settings as opened.
//     converse-load [seconds of sound per take]
// Each case keeps the best of a few takes: anything else that runs on the machine only makes a take longer.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#include "Engine.h"
#include "Sources.h"

namespace
{
using namespace converse;
using params::Id;

constexpr int kBlock = 128, kTakes = 3;

double share (double rate, int mode, int effect, int stereo, double seconds)
{
    static const auto phrase = tools::makeSource (tools::Source::Phrase, 48000.0, 4.0); // its rate does not matter here
    Engine engine;
    engine.setParameter (Id::Mode, mode);
    engine.setParameter (Id::MotionType, effect);
    engine.setParameter (Id::Stereo, stereo);
    engine.setParameter (Id::Width, 120.0);
    engine.setParameter (Id::ShiftDepth, 50.0);
    engine.setParameter (Id::Duck, 100.0); // both gains on the move
    engine.setParameter (Id::DuckDry, 50.0);
    engine.prepare (rate, kBlock);
    std::array<std::vector<float>, 2> block { std::vector<float> (kBlock), std::vector<float> (kBlock) };
    const std::array<float*, 2> p { block[0].data(), block[1].data() };
    const auto blocks = static_cast<std::size_t> (seconds * rate / kBlock);
    double best = 1e9;
    for (int take = 0; take < kTakes; ++take)
    {
        const std::clock_t start = std::clock();
        for (std::size_t b = 0; b < blocks; ++b)
        {
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < kBlock; ++i)
                    block[c][i] = phrase.channels[c][(b * kBlock + i) % phrase.frames()];
            engine.process (p.data(), 2, p.data(), 2, kBlock);
        }
        best = std::min (best, static_cast<double> (std::clock() - start) / CLOCKS_PER_SEC);
    }
    return 100.0 * best * rate / static_cast<double> (blocks * kBlock);
}
} // namespace

int main (int argc, char** argv)
{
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
    return 0;
}
