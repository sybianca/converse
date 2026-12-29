// SPDX-License-Identifier: AGPL-3.0-only
// The audio engine. No JUCE here. Everything the audio thread needs is reserved in prepare().
#pragma once

#include <array>
#include <cstdint>

#include "Ducker.h"
#include "EchoLoop.h"
#include "LateGain.h"
#include "ParamTable.h"
#include "Ramp.h"
#include "Tempo.h"

namespace converse
{

class Engine
{
public:
    Engine() noexcept;

    // Reserves the memory, then calls reset(). Never on the audio thread.
    void prepare (double sampleRate, int maxBlockSize);

    // Silences the echo and takes the current settings at once, without ramps.
    void reset() noexcept;

    // Physical value (ms, %, Hz...), clamped to the range. A non-finite value is ignored. Read at the start of
    // the next block, then smoothed.
    void setParameter (params::Id, double value) noexcept;
    double parameter (params::Id id) const noexcept { return values_[params::index (id)]; }

    // Host tempo for the synced Time. An unusable value means 120 BPM,
    // also when the tempo is lost while playing.
    void setTempo (double bpm) noexcept;

    // How late the right channel is in Wide, for the listening tests of CNVS-20. Call it after prepare().
    void setWideDelayMs (double ms) noexcept { loop_.setWideDelayMs (ms); }

    // What Time really lasts: the knob, or the synced note.
    double timeMs() const noexcept;

    // Channel pointers may alias (in-place). numIn and numOut are 1 or 2; a mono input feeds both outputs.
    // With a single output, Stereo and Width have no effect.
    // `side` is what drives the ducking when its source is Sidechain: 0, 1 or 2 channels, and nothing counts as silence.
    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                  const float* const* side = nullptr, int numSide = 0) noexcept;

    // How far ducking lowered the sound at its deepest since the last call, in dB. Audio thread only.
    float takeDuckReductionDb() noexcept { return ducker_.takeDeepestDb(); }

    // The echo is skipped once it has died away for longer than anything it remembers, with nothing on the move, and wakes
    // on the very sample that brings a sound, with every movement where it would have been (docs/adr/0011). On by default: off, it gives the reference to measure against.
    bool asleep() const noexcept { return asleep_; }
    void setSleepEnabled (bool enabled) noexcept { sleepEnabled_ = enabled; }

    // The dry sound is never delayed, and the cost of the conversions is taken out of the echo's own delay.
    static constexpr int latencySamples() noexcept { return 0; }

private:
    struct DuckTargets
    {
        double effect, dry, thresholdDb, releaseMs;
    };
    DuckTargets duckTargets() const noexcept;
    void updateTargets() noexcept;
    void settle() noexcept;
    Stereo stereo (int numOut) const noexcept;
    void aimEffectDc (Stereo) noexcept;
    void watch (float loudest) noexcept;
    void wake() noexcept;

    std::array<double, params::kCount> values_ {};
    double sampleRate_ = 48000.0;
    double bpm_ = tempo::kDefaultBpm;
    int rampLength_ = 1;
    bool changed_ = true; // some setting, since the targets were last computed
    bool fresh_ = true;   // no sound since reset()
    bool sleepEnabled_ = true, asleep_ = false;
    int quiet_ = 0, quietNeeded_ = 1; // samples
    std::int64_t slept_ = 0;          // samples
    float silence_ = 0.0f;            // at this level or under, a sample counts as quiet
    EchoLoop loop_;
    LateGain lateMakeup_;
    std::array<double, 2> effectDcHz_ {};
    std::array<DcBlocker, 2> effectDc_; // the clip that ends each pass can rectify a lopsided wave (docs/adr/0002)
    Ramp inputGate_; // input of the loop, closed by Bypass
    LinearRamp<double> drive_;
    float makeup_ = 1.0f; // level that Drive takes in the loop, given back here; the target of drive_
    Ramp width_;     // of the effect: 0, mono; 1, as the loop gives it
    Ducker ducker_;  // on the effect and on the dry sound, out of the loop
    Ramp wet_;       // Mix, forced to 0 by Bypass
    Ramp output_;    // Output, forced to unity by Bypass
};

} // namespace converse
