// SPDX-License-Identifier: AGPL-3.0-only
// The audio engine. No JUCE here. Everything the audio thread needs is reserved in prepare().
#pragma once

#include <array>

#include "EchoLoop.h"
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

    // Host tempo for the synced Time. An unusable value means 120 BPM.
    void setTempo (double bpm) noexcept;

    // How late the right channel is in Wide, for the listening tests of CNVS-20. Call it after prepare().
    void setWideDelayMs (double ms) noexcept { loop_.setWideDelayMs (ms); }

    // What Time really lasts: the knob, or the synced note.
    double timeMs() const noexcept;

    // Channel pointers may alias (in-place). numIn and numOut are 1 or 2; a mono input feeds both outputs.
    // With a single output, Stereo and Width have no effect.
    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples) noexcept;

    // The dry sound is never delayed, and the cost of the conversions is taken out of the echo's own delay.
    static constexpr int latencySamples() noexcept { return 0; }

private:
    void updateTargets() noexcept;
    Stereo stereo (int numOut) const noexcept;
    void aimEffectDc (Stereo) noexcept;

    std::array<double, params::kCount> values_ {};
    double sampleRate_ = 48000.0;
    double bpm_ = tempo::kDefaultBpm;
    int rampLength_ = 1;
    EchoLoop loop_;
    std::array<double, 2> effectDcHz_ {};
    std::array<DcBlocker, 2> effectDc_; // the clip that ends each pass can rectify a lopsided wave (docs/adr/0002)
    Ramp inputGate_; // input of the loop, closed by Bypass
    Ramp makeup_;    // level that Drive takes in the loop, given back here
    Ramp width_;     // of the effect: 0, mono; 1, as the loop gives it
    Ramp wet_;       // Mix, forced to 0 by Bypass
    Ramp output_;    // Output, forced to unity by Bypass
};

} // namespace converse
