// SPDX-License-Identifier: AGPL-3.0-only
// Small standalone smoke test for the engine and the ten factory settings.
#include "../../plugin/Factory.h"
#include "Engine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr int kBlockSize = 128;
constexpr int kSampleRate = 48000;
constexpr int kSamples = kSampleRate * 2;

bool finiteAndHasEcho (const converse::FactoryPreset& preset)
{
    converse::Engine engine;
    engine.prepare (kSampleRate, kBlockSize);
    for (std::size_t i = 0; i < converse::params::kCount; ++i)
        engine.setParameter (static_cast<converse::params::Id> (i), preset.values[i]);
    engine.setTempo (120.0);

    std::vector<float> left (kSamples), right (kSamples);
    std::vector<float> outLeft (kSamples), outRight (kSamples);
    left[0] = 0.8f;
    right[0] = 0.6f;
    for (int offset = 0; offset < kSamples; offset += kBlockSize)
    {
        const float* blockInput[] { left.data() + offset, right.data() + offset };
        float* blockOutput[] { outLeft.data() + offset, outRight.data() + offset };
        engine.process (blockInput, 2, blockOutput, 2, std::min (kBlockSize, kSamples - offset));
    }

    bool echo = false;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        if (! std::isfinite (outLeft[i]) || ! std::isfinite (outRight[i]))
            return false;
        // Ignore the direct impulse and look for a delayed response.
        if (i >= kBlockSize && (std::abs (outLeft[i]) > 1.0e-8f || std::abs (outRight[i]) > 1.0e-8f))
            echo = true;
    }
    return echo;
}

bool bypassPassesDirect ()
{
    converse::Engine engine;
    engine.prepare (kSampleRate, kBlockSize);
    engine.setParameter (converse::params::Id::Bypass, 1.0);
    std::array<float, kBlockSize> inLeft {}, inRight {}, outLeft {}, outRight {};
    inLeft[0] = 0.25f;
    inRight[0] = -0.5f;
    const float* input[] { inLeft.data(), inRight.data() };
    float* output[] { outLeft.data(), outRight.data() };
    engine.process (input, 2, output, 2, kBlockSize);
    return outLeft == inLeft && outRight == inRight;
}
} // namespace

int main ()
{
    bool passed = true;
    for (const auto& preset : converse::factoryPresets)
    {
        const bool ok = finiteAndHasEcho (preset);
        std::printf ("%s: %s\n", preset.name.data(), ok ? "OK" : "FAIL");
        passed = passed && ok;
    }
    const bool bypass = bypassPassesDirect ();
    std::printf ("Bypass direct path: %s\n", bypass ? "OK" : "FAIL");
    return passed && bypass ? 0 : 1;
}
