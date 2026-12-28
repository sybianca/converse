// SPDX-License-Identifier: AGPL-3.0-only
// Adapted from Confine, engine/Ceiling.h (commit 1b2580a), AGPL-3.0-only.
// What bounds the level when the loop no longer loses anything: a soft clip in the line, a guard on
// the effect, and a high-pass that keeps a constant input out of the loop.
#pragma once

#include <cmath>
#include <numbers>

namespace converse
{

// Untouched up to `knee`, then bent towards `ceiling`, which it never passes.
inline float softClip (float x, float knee, float ceiling) noexcept
{
    const float level = std::abs (x);
    if (level <= knee)
        return x;
    const float room = ceiling - knee;
    return std::copysign (knee + room * std::tanh ((level - knee) / room), x);
}

// In each line of the loop (linear amplitude, full scale = 1).
inline constexpr float kLineKnee = 0.5f;
inline constexpr float kLineCeiling = 1.0f;

// On the effect: intact under +3 dBFS, never past +6 dBFS.
inline constexpr float kGuardKnee = 1.41253754f;
inline constexpr float kGuardCeiling = 1.99526231f;

// A decaying state below this is set to exact zero: silence stays silent and never turns denormal.
inline constexpr double kDcSilenceAmplitude = 1.0e-30;

// First-order high-pass: y = x - previous x + pole * previous y, scaled to a peak gain of 1.
// The state is double: at high sample rates the pole sits very close to 1.
class DcBlocker
{
public:
    void prepare (double sampleRate, double cornerHz) noexcept
    {
        setCorner (sampleRate, cornerHz);
        reset();
    }

    // The state stays: a small move of the corner makes no jump.
    void setCorner (double sampleRate, double cornerHz) noexcept
    {
        pole_ = std::exp (-2.0 * std::numbers::pi * cornerHz / sampleRate);
        unityScale_ = 0.5 * (1.0 + pole_);
    }

    void reset() noexcept { input_ = output_ = 0.0; }

    // The peak gain at Nyquist is 2 / (1 + pole). In feedback even a
    // fraction of a dB above unity can overcome the loss on short lines.
    template <typename Sample>
    Sample process (Sample x) noexcept
    {
        const double in = flush (static_cast<double> (x));
        output_ = flush (in - input_ + pole_ * output_);
        input_ = in;
        return static_cast<Sample> (unityScale_ * output_);
    }

private:
    static double flush (double v) noexcept { return std::abs (v) < kDcSilenceAmplitude ? 0.0 : v; }

    double unityScale_ = 1.0;
    double pole_ = 0.0, input_ = 0.0, output_ = 0.0;
};

} // namespace converse
