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
constexpr double kEffectDcCornerHz = 5.0;
constexpr float kLoopInputLimit = 64.0f; // +36 dBFS: keeps a wild input from overflowing the loop

double decibelsToGain (double db) noexcept { return std::pow (10.0, db / 20.0); }

const params::Info& timeInfo() noexcept { return params::info (params::Id::Time); }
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
    loop_.prepare (sampleRate, timeInfo().max);
    for (auto& dc : effectDc_)
        dc.prepare (sampleRate, kEffectDcCornerHz);
    reset();
}

void Engine::reset() noexcept
{
    updateTargets();
    loop_.reset();
    for (auto& dc : effectDc_)
        dc.reset();
    inputGate_.reset (inputGate_.target());
    makeup_.reset (makeup_.target());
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

double Engine::timeMs() const noexcept
{
    const int note = static_cast<int> (parameter (params::Id::TimeSync));
    return note > 0 ? tempo::noteDuration (note, bpm_, timeInfo().min, timeInfo().max).ms : parameter (params::Id::Time);
}

void Engine::updateTargets() noexcept
{
    using params::Id;
    const auto share = [this] (Id id) { return parameter (id) / 100.0; };

    EchoLoop::Settings loop;
    loop.mode = static_cast<Mode> (static_cast<int> (parameter (Id::Mode)));
    loop.timeMs = timeMs();
    loop.feedback = share (Id::Feedback);
    loop.drive = share (Id::Drive);
    loop.wear = share (Id::Wear);
    loop.wobble = share (Id::Wobble);
    loop.lowCutHz = parameter (Id::LowCut) < params::kLowCutOffBelowHz ? 0.0 : parameter (Id::LowCut);
    loop.highCutHz = parameter (Id::HighCut) > params::kHighCutOffAboveHz ? 0.0 : parameter (Id::HighCut);

    auto& motion = loop.motion;
    motion.effect = static_cast<MotionEffect> (static_cast<int> (parameter (Id::MotionType)));
    motion.place = static_cast<MotionPlace> (static_cast<int> (parameter (Id::MotionPlace)));
    const auto& rate = params::info (Id::MotionRate);
    const int note = static_cast<int> (parameter (Id::MotionSync));
    motion.rateHz = note > 0 ? tempo::noteRateHz (note, bpm_, rate.min, rate.max) : parameter (Id::MotionRate);
    motion.phaserDepth = share (Id::PhaserDepth);
    motion.phaserResonance = share (Id::PhaserRes);
    motion.filterType = static_cast<FilterType> (static_cast<int> (parameter (Id::FilterType)));
    motion.filterHz = parameter (Id::FilterFreq);
    motion.filterResonance = share (Id::FilterRes);
    motion.shiftHz = parameter (Id::ShiftHz);
    motion.shiftDepth = share (Id::ShiftDepth);
    motion.semitones = parameter (Id::PitchSemi) + parameter (Id::PitchFine) / 100.0;
    motion.grainMs = parameter (Id::PitchGrain);
    motion.timeMs = loop.timeMs;
    loop_.set (loop);
    makeup_.setTarget (static_cast<float> (driveMakeup (loop.mode, loop.drive)), rampLength_);

    const bool bypassed = parameter (Id::Bypass) >= 0.5;
    inputGate_.setTarget (bypassed ? 0.0f : 1.0f, rampLength_);
    wet_.setTarget (bypassed ? 0.0f : static_cast<float> (parameter (Id::Mix) / 100.0), rampLength_);
    output_.setTarget (bypassed ? 1.0f : static_cast<float> (decibelsToGain (parameter (Id::Output))), rampLength_);
}

void Engine::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples) noexcept
{
    const FlushDenormals flush;
    updateTargets();

    for (int i = 0; i < numSamples; ++i)
    {
        const float gate = inputGate_.next();
        const float makeup = makeup_.next();
        const float wet = wet_.next();
        const float gain = output_.next();
        // Read every input before writing: the buffers may be the same.
        std::array<float, 2> dry { in[0][i], in[numIn > 1 ? 1 : 0][i] };
        std::array<float, 2> fed {}, effect {};
        for (std::size_t c = 0; c < dry.size(); ++c)
        {
            dry[c] = std::isfinite (dry[c]) ? dry[c] : 0.0f;
            fed[c] = gate * std::clamp (dry[c], -kLoopInputLimit, kLoopInputLimit);
        }
        loop_.process (fed.data(), effect.data(), numOut);
        for (int ch = 0; ch < numOut; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            const float x = dry[c];
            const float e = softClip (effectDc_[c].process (effect[c] * makeup), kGuardKnee, kGuardCeiling);
            // Skipping the sum keeps the dry sound bit-exact, the sign of zero included.
            const float mixed = wet == 0.0f ? x : x + wet * (e - x);
            out[ch][i] = gain == 1.0f ? mixed : mixed * gain;
        }
    }
}

} // namespace converse
