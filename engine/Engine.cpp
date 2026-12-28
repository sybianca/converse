// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"

#include <algorithm>
#include <cmath>

#include "FlushDenormals.h"

namespace converse
{
namespace
{
constexpr double kRampMs = 20.0;

double decibelsToGain (double db) noexcept { return std::pow (10.0, db / 20.0); }
} // namespace

Engine::Engine() noexcept
{
    for (std::size_t i = 0; i < params::kCount; ++i)
        values_[i] = params::kAll[i].def;
}

void Engine::prepare (double sampleRate, int /*maxBlockSize*/)
{
    sampleRate_ = sampleRate;
    rampLength_ = std::max (1, static_cast<int> (std::lround (kRampMs * sampleRate / 1000.0)));
    reset();
}

void Engine::reset() noexcept
{
    updateTargets();
    wet_.reset (wet_.target());
    output_.reset (output_.target());
}

void Engine::setParameter (params::Id id, double value) noexcept
{
    if (std::isfinite (value) && id < params::Id::Count)
        values_[params::index (id)] = params::sanitise (params::info (id), value);
}

void Engine::setTempo (double bpm) noexcept
{
    const double usable = tempo::sanitiseBpm (bpm);
    if (tempo::tempoChanged (bpm_, usable))
        bpm_ = usable;
}

void Engine::updateTargets() noexcept
{
    using params::Id;
    const bool bypassed = parameter (Id::Bypass) >= 0.5;
    wet_.setTarget (bypassed ? 0.0f : static_cast<float> (parameter (Id::Mix) / 100.0), rampLength_);
    output_.setTarget (bypassed ? 1.0f : static_cast<float> (decibelsToGain (parameter (Id::Output))), rampLength_);
}

void Engine::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples) noexcept
{
    const FlushDenormals flush;
    updateTargets();

    for (int i = 0; i < numSamples; ++i)
    {
        const float wet = wet_.next();
        const float gain = output_.next();
        // Read every input before writing: the buffers may be the same.
        const std::array<float, 2> dry { in[0][i], in[numIn > 1 ? 1 : 0][i] };
        for (int ch = 0; ch < numOut; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            const float x = std::isfinite (dry[c]) ? dry[c] : 0.0f;
            const float effect = 0.0f; // the echo loop comes with CNVS-11
            // Skipping the sum keeps the dry sound bit-exact, the sign of zero included.
            const float mixed = wet == 0.0f ? x : x + wet * (effect - x);
            out[ch][i] = gain == 1.0f ? mixed : mixed * gain;
        }
    }
}

} // namespace converse
