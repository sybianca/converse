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
// Same corner as in the loop, the two tails would add up. Ping-pong is twice as loud on its side, and the right channel of
// Wide comes later: there the tail has to fall sooner to be gone in time (R04).
constexpr double kStereoDcCornerHz = 10.0;
// Sleep. The longest memory is Time at its most, then the grains of Pitch, the diffusers and the delay of Wide: 2.5 s in all.
constexpr float kSilence = 1.0e-7f; // -140 dBFS
constexpr double kQuietSeconds = 3.0;
constexpr float kLoopInputLimit = 64.0f; // +36 dBFS: keeps a wild input from overflowing the loop

// Just under the ceiling of the guard: Mix rounds after it, and a side alone in Ping-pong does reach it.
constexpr float kSideCeiling = 1.995262f;
float bounded (float x) noexcept { return std::clamp (x, -kSideCeiling, kSideCeiling); }

// Mid/side on the effect: the mono sum never changes. At exactly 1 the samples are not touched. What Width adds to the
// sides bends under the ceiling of the guard, on what the middle leaves free: a clip of each channel would move the sum.
void applyWidth (float& left, float& right, float width) noexcept
{
    if (width == 1.0f)
        return;
    const float middle = 0.5f * (left + right), side = 0.5f * (left - right), free = kGuardCeiling - std::abs (middle);
    const float untouched = std::max (kGuardKnee - std::abs (middle), std::abs (side));
    float wide = width * side;
    if (std::abs (wide) > untouched)
        wide = untouched < free ? softClip (wide, untouched, free) : side;
    left = bounded (middle + wide);
    right = bounded (middle - wide);
}

float finite (float x) noexcept { return std::isfinite (x) ? x : 0.0f; }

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
    asleep_ = false;
    sampleRate_ = sampleRate;
    changed_ = true; // ramps and delays count in samples
    rampLength_ = std::max (1, static_cast<int> (std::lround (kRampMs * sampleRate / 1000.0)));
    quietNeeded_ = static_cast<int> (std::lround (kQuietSeconds * sampleRate));
    loop_.prepare (sampleRate, timeInfo().max);
    lateMakeup_.prepare (static_cast<int> (std::ceil ((timeInfo().max + HeadPath::kLongestSwingMs) * sampleRate / 1000.0)));
    for (auto& dc : effectDc_)
        dc.prepare (sampleRate, kEffectDcCornerHz);
    effectDcHz_.fill (kEffectDcCornerHz);
    reset();
}

void Engine::reset() noexcept
{
    asleep_ = false;
    quiet_ = 0;
    updateTargets();
    loop_.reset();
    for (auto& dc : effectDc_)
        dc.reset();
    settle();
    fresh_ = true;
}

void Engine::wake() noexcept
{
    if (asleep_)
        loop_.skip (slept_);
    asleep_ = false;
    quiet_ = 0;
    slept_ = 0;
}

// Once per sample while awake. `loudest`: of the input, of what the lines took and of the effect.
void Engine::watch (float loudest) noexcept
{
    quiet_ = loudest <= silence_ ? quiet_ + 1 : 0;
    if (quiet_ >= quietNeeded_)
    {
        quiet_ = quietNeeded_;
        asleep_ = sleepEnabled_ && loop_.settled();
    }
}

// Every setting at its value, without a move.
void Engine::settle() noexcept
{
    const auto duck = duckTargets();
    ducker_.prepare (sampleRate_, duck.effect, duck.dry, duck.thresholdDb, duck.releaseMs);
    inputGate_.reset (inputGate_.target());
    drive_.reset (drive_.target());
    lateMakeup_.reset (makeup_);
    width_.reset (width_.target());
    wet_.reset (wet_.target());
    output_.reset (output_.target());
}

void Engine::setParameter (params::Id id, double value) noexcept
{
    if (! std::isfinite (value) || id >= params::Id::Count)
        return;
    double& now = values_[params::index (id)];
    const double wanted = params::sanitise (params::info (id), value);
    changed_ = changed_ || wanted != now;
    now = wanted;
}

void Engine::setTempo (double bpm) noexcept
{
    const double usable = tempo::sanitiseBpm (bpm);
    const bool lost = ! (std::isfinite (bpm) && bpm > 0.0); // back to 120 exactly, even from a hair away
    if (lost ? bpm_ != usable : tempo::tempoChanged (bpm_, usable))
    {
        bpm_ = usable;
        changed_ = true;
    }
}

double Engine::timeMs() const noexcept
{
    const int note = static_cast<int> (parameter (params::Id::TimeSync));
    return note > 0 ? tempo::noteDuration (note, bpm_, timeInfo().min, timeInfo().max).ms : parameter (params::Id::Time);
}

// Bypass hands the sound back as it came: nothing is ducked.
Engine::DuckTargets Engine::duckTargets() const noexcept
{
    using params::Id;
    const bool bypassed = parameter (Id::Bypass) >= 0.5;
    return { bypassed ? 0.0 : parameter (Id::Duck), bypassed ? 0.0 : parameter (Id::DuckDry), parameter (Id::DuckThreshold), parameter (Id::DuckRelease) };
}

void Engine::updateTargets() noexcept
{
    if (! changed_)
        return;
    changed_ = false;
    wake();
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

    loop.stereo = static_cast<Stereo> (static_cast<int> (parameter (Id::Stereo)));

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
    // Above 100 % the faintest rest comes back by itself: only an exact silence may sleep.
    silence_ = loop.feedback > 1.0 ? 0.0f : kSilence;
    drive_.setTarget (loop.drive, rampLength_);
    makeup_ = static_cast<float> (driveMakeup (loop.drive));

    width_.setTarget (static_cast<float> (share (Id::Width)), rampLength_);
    const auto duck = duckTargets();
    ducker_.setTargets (duck.effect, duck.dry, duck.thresholdDb, duck.releaseMs);

    const bool bypassed = parameter (Id::Bypass) >= 0.5;
    inputGate_.setTarget (bypassed ? 0.0f : 1.0f, rampLength_);
    wet_.setTarget (bypassed ? 0.0f : static_cast<float> (parameter (Id::Mix) / 100.0), rampLength_);
    output_.setTarget (bypassed ? 1.0f : static_cast<float> (decibelsToGain (parameter (Id::Output))), rampLength_);
}

// With a single output there is nothing to spread.
Stereo Engine::stereo (int numOut) const noexcept
{
    return numOut == 2 ? static_cast<Stereo> (static_cast<int> (parameter (params::Id::Stereo))) : Stereo::Straight;
}

void Engine::aimEffectDc (Stereo stereo) noexcept
{
    for (std::size_t c = 0; c < effectDc_.size(); ++c)
    {
        const bool sooner = stereo == Stereo::PingPong || (stereo == Stereo::Wide && c == 1);
        const double hz = sooner ? kStereoDcCornerHz : kEffectDcCornerHz;
        if (hz != effectDcHz_[c])
            effectDc_[c].setCorner (sampleRate_, hz);
        effectDcHz_[c] = hz;
    }
}

void Engine::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                      const float* const* side, int numSide) noexcept
{
    const FlushDenormals flush;
    // The host gives its tempo with the first block, not before. Nothing has sounded yet: a slide from 120 BPM would only
    // put the first repeats out of tune.
    if (fresh_ && changed_)
    {
        updateTargets();
        loop_.settle();
        settle();
    }
    fresh_ = fresh_ && numSamples <= 0;
    updateTargets();
    const auto stereoNow = stereo (numOut);
    aimEffectDc (stereoNow);
    const bool sidechained = parameter (params::Id::DuckSource) >= 0.5;
    const float* const sideLeft = side != nullptr && numSide > 0 ? side[0] : nullptr;
    const float* const sideRight = side != nullptr && numSide > 1 ? side[1] : sideLeft;

    for (int i = 0; i < numSamples; ++i)
    {
        const float gate = inputGate_.next();
        drive_.next();
        lateMakeup_.write (drive_.moving() ? static_cast<float> (driveMakeup (drive_.value())) : makeup_);
        const float width = width_.next();
        const float wet = wet_.next();
        const float gain = output_.next();
        // Read every input before writing: the buffers may be the same.
        std::array<float, 2> dry { in[0][i], in[numIn > 1 ? 1 : 0][i] };
        std::array<float, 2> fed {}, effect {};
        for (std::size_t c = 0; c < dry.size(); ++c)
        {
            dry[c] = finite (dry[c]);
            fed[c] = gate * std::clamp (dry[c], -kLoopInputLimit, kLoopInputLimit);
        }
        std::array<float, 2> key = dry;
        if (sidechained)
            key = { sideLeft != nullptr ? finite (sideLeft[i]) : 0.0f, sideRight != nullptr ? finite (sideRight[i]) : 0.0f };
        const auto duck = ducker_.next (key[0], key[1]);
        const float loudestIn = std::max (std::abs (fed[0]), std::abs (fed[1]));
        // Decided on each sample, not on each block, so that the block size changes nothing.
        if (asleep_ && loudestIn > silence_)
            wake();
        if (asleep_)
            ++slept_;
        else
        {
            loop_.process (fed.data(), effect.data(), numOut);
            const auto [from, to, fade] = loop_.heard();
            float makeup = lateMakeup_.read (to);
            if (fade < 1.0)
                makeup += static_cast<float> (1.0 - fade) * (lateMakeup_.read (from) - makeup);
            for (int ch = 0; ch < numOut; ++ch)
            {
                const auto c = static_cast<std::size_t> (ch);
                effect[c] = softClip (effectDc_[c].process (effect[c] * makeup), kGuardKnee, kGuardCeiling);
            }
            watch (std::max ({ loudestIn, loop_.loudest(), std::abs (effect[0]), std::abs (effect[1]) }));
            if (numOut == 2)
                applyWidth (effect[0], effect[1], width);
            if (stereoNow == Stereo::PingPong)
                effect = { bounded (effect[0]), bounded (effect[1]) };
        }
        for (int ch = 0; ch < numOut; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            // After every guard: ducking only lowers. A gain of 1 skips the product, which would flush the denormals of
            // a dry sound that must come out bit-exact.
            const float x = duck.dry == 1.0f ? dry[c] : dry[c] * duck.dry, e = effect[c] * duck.effect;
            // Skipping the sum keeps the dry sound bit-exact, the sign of zero included.
            const float mixed = wet == 0.0f ? x : x + wet * (e - x);
            out[ch][i] = gain == 1.0f ? mixed : mixed * gain;
        }
    }
}

} // namespace converse
