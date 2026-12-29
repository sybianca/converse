// SPDX-License-Identifier: AGPL-3.0-only
// Where the heads are. One path drives both heads: the output head follows it D samples early, which hides the
// cost of the conversions, and the loop head follows it D samples late. Without that lag, a moving head would
// put the first repeat and the next ones out of tune with each other (docs/ARCHITECTURE.md, Latence nulle).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "Clocked.h"
#include "Ramp.h"
#include "WornModes.h"

namespace converse
{

// When Time moves, Clean and Diffuse crossfade between two still heads. The others move one head, which bends the
// pitch: Bucket slides at once, Tape has inertia, Digital holds a speed, then takes another.
// Wobble moves the heads too, each mode in its own way. In Wide it moves those of the right channel the opposite way.
class HeadPath
{
public:
    static constexpr double kFadeMs = 50.0;
    static constexpr double kSlideMs = 16.0;          // Bucket: time constant
    static constexpr double kSlideEaseMs = 3.0;       // and how its speed settles, twice over
    static constexpr double kInertiaMs = 100.0;       // Tape: both time constants, 90 % of the way in 390 ms
    static constexpr double kStepMs = 40.0;           // Digital: one speed per step
    static constexpr double kStepEaseMs = 4.0;        // from one speed to the next
    static constexpr double kStepShare = 0.5;         // each step covers this share of what is left
    static constexpr double kLastStepMs = 1.0;        // under this distance, one step ends the move
    // Delay lost or gained per second, so reading speeds of 1.5, or 2 for Tape, and 1/4. Faster, the harmonics that the
    // loop adds climb by two octaves at each pass and end up as a burst of highs (R08, docs/adr/0004).
    static constexpr double kFastest = 0.52, kFastestTape = 1.0, kSlowest = 0.75;
    static constexpr double kCreep = 1.0e-4;          // 0.2 cent: the end of a slide, so that it lands on its target
    static constexpr double kDriftHz = 0.15;
    static constexpr double kDriftMs = 5.0;           // at Wobble 100 %: 8 cents at most
    static constexpr double kBucketHz = 0.8, kBucketMs = 3.4;    // a regular swing: 30 cents
    static constexpr double kWowClockHz = 3.0, kWowMs = 7.0;      // Tape: slow and irregular, under 1.5 Hz
    static constexpr double kFlutterClockHz = 20.0, kFlutterMs = 0.37;
    static constexpr double kJitterClockHz = 12.0, kJitterMs = 1.2; // Digital: the speed holds, then jumps
    static constexpr double kLongestSwingMs = kWowMs + kFlutterMs;
    static constexpr double kDriftOfTime = 0.25;      // and never more than this share of Time
    static constexpr double kDriftRampMs = 1000.0;    // the depth moves the head too: faster would bend the pitch
    static constexpr int kLongestLag = 96;            // internal samples

    struct Position
    {
        double from = 0.0, to = 0.0; // delays in internal samples
        double fade = 1.0;           // 0: `from` alone, 1: `to` alone
        double fromRight = 0.0, toRight = 0.0; // the same delays for the right channel

        bool apart() const noexcept { return toRight != to || fromRight != from; }
        Position right() const noexcept { return { fromRight, toRight, fade, fromRight, toRight }; }
    };

    void prepare (double internalRate, int lag) noexcept // the lag is that of both conversions
    {
        rate_ = internalRate;
        lag_ = lag;
        fadeLength_ = std::max (1, static_cast<int> (std::lround (kFadeMs * internalRate / 1000.0)));
        stepEase_ = std::max (1, static_cast<int> (std::lround (kStepEaseMs * internalRate / 1000.0)));
        stepLength_ = std::max (1, static_cast<int> (std::lround (kStepMs * internalRate / 1000.0)));
        driftRamp_ = std::max (1, static_cast<int> (std::lround (kDriftRampMs * internalRate / 1000.0)));
    }

    void reset() noexcept
    {
        from_ = to_ = wanted_;
        fromMode_ = toMode_ = wantedMode_;
        fadeLeft_ = stepLeft_ = 0;
        speed_ = eased_ = 0.0;
        drift_.reset (drift_.target());
        spread_.reset (spread_.target());
        phase_ = 0.0;
        bucketPhase_ = -0.5 * lag_ * kBucketHz / rate_;
        for (auto* clock : { &wow_, &flutter_, &jitter_ })
            clock->restart (-0.5 * lag_ * hzOf (*clock) / rate_);
        past_.fill (compute());
        write_ = 0;
    }

    // A head at rest sits on a whole internal sample, 6 microseconds away at most: Time alone then never costs
    // any highs, however many passes the echo makes.
    void setTimeMs (double ms) noexcept { wanted_ = std::round (ms * rate_ / 1000.0); }
    void setMode (Mode mode) noexcept { wantedMode_ = mode; }
    void setWobble (double amount) noexcept { drift_.setTarget (amount, driftRamp_); }
    void setWide (bool wide) noexcept { spread_.setTarget (wide ? 1.0 : 0.0, driftRamp_); }

    void advance() noexcept
    {
        if (fadeLeft_ > 0)
            --fadeLeft_;
        else if (wantedMode_ != toMode_ || (! slides (toMode_) && wanted_ != to_))
        {
            from_ = to_;
            fromMode_ = toMode_;
            toMode_ = wantedMode_;
            speed_ = eased_ = 0.0;
            stepLeft_ = 0;
            if (! slides (toMode_))
                to_ = wanted_;
            fadeLeft_ = fadeLength_;
        }
        if (slides (toMode_))
            slide();
        drift_.next();
        spread_.next();
        phase_ += kDriftHz / rate_;
        if (phase_ >= 1.0)
            phase_ -= 1.0;
        bucketPhase_ += kBucketHz / rate_;
        if (bucketPhase_ >= 1.0)
            bucketPhase_ -= 1.0;
        for (auto* clock : { &wow_, &flutter_, &jitter_ })
            clock->advance (hzOf (*clock) / rate_);

        past_[static_cast<std::size_t> (write_)] = compute();
        write_ = write_ + 1 == static_cast<int> (past_.size()) ? 0 : write_ + 1;
    }

    // As many steps of advance(), once settled: the clocks jump, and the last positions are computed again.
    void skip (std::int64_t steps) noexcept
    {
        if (const auto far = steps - static_cast<std::int64_t> (past_.size()); far > 0)
        {
            const double seconds = static_cast<double> (far) / rate_;
            phase_ += kDriftHz * seconds;
            phase_ -= std::floor (phase_);
            bucketPhase_ += kBucketHz * seconds;
            bucketPhase_ -= std::floor (bucketPhase_);
            for (auto* clock : { &wow_, &flutter_, &jitter_ })
                clock->skip (hzOf (*clock) * seconds);
            steps -= far;
        }
        for (; steps > 0; --steps)
            advance();
    }

    // No move of Time or change of mode on its way. Wobble does not count: it never ends.
    bool settled() const noexcept { return fadeLeft_ == 0 && to_ == wanted_ && toMode_ == wantedMode_; }

    const Position& now() const noexcept { return behind (1); }
    const Position& late() const noexcept { return behind (1 + lag_); }

private:
    const Position& behind (int steps) const noexcept
    {
        const int place = write_ - steps; // `steps` is never more than the size
        return past_[static_cast<std::size_t> (place < 0 ? place + static_cast<int> (past_.size()) : place)];
    }

    static constexpr bool slides (Mode mode) noexcept { return mode == Mode::Bucket || mode == Mode::Tape || mode == Mode::Digital; }

    // One sample of the move towards `wanted_`. speed_: change of the delay, in samples per sample.
    void slide() noexcept
    {
        const double left = wanted_ - to_;
        if (left == 0.0 && speed_ == 0.0 && stepLeft_ == 0)
            return;
        const double fastest = toMode_ == Mode::Tape ? kFastestTape : kFastest;
        const auto limit = [fastest] (double speed) { return std::clamp (speed, -fastest, kSlowest); };
        const double sample = 1000.0 / rate_; // ms
        if (toMode_ == Mode::Digital)
        {
            if (stepLeft_ == 0)
            {
                if (std::abs (left) < 0.01 && std::abs (speed_) < kCreep)
                {
                    to_ = wanted_;
                    speed_ = 0.0;
                    return;
                }
                // The ease keeps part of the last speed: the new one makes up for it.
                const double share = std::abs (left) * sample <= kLastStepMs ? 1.0 : kStepShare;
                eased_ = speed_;
                speed_ = limit ((share * left - 0.5 * stepEase_ * eased_) / (stepLength_ - 0.5 * stepEase_));
                stepLeft_ = stepLength_;
            }
            const double progress = std::min (1.0, (stepLength_ - stepLeft_ + 0.5) / stepEase_);
            to_ += eased_ + progress * (speed_ - eased_);
            --stepLeft_;
            return;
        }
        if (toMode_ == Mode::Bucket)
        {
            eased_ += (limit (left * sample / kSlideMs) - eased_) * sample / kSlideEaseMs;
            speed_ += (eased_ - speed_) * sample / kSlideEaseMs;
        }
        else
            speed_ = limit (speed_ + sample / kInertiaMs * (left * sample / kInertiaMs - 2.0 * speed_));
        const double step = std::abs (speed_) < kCreep ? std::copysign (kCreep, left) : speed_;
        // Close and slow: land. A whole sample again, where the head loses no highs.
        if (std::abs (left) <= std::abs (step) && std::abs (step) < 10.0 * kCreep)
        {
            to_ = wanted_;
            speed_ = eased_ = 0.0;
        }
        else
            to_ += step;
    }

    static constexpr double longestSwingMs (Mode mode) noexcept
    {
        switch (mode)
        {
            case Mode::Clean: return kDriftMs;
            case Mode::Bucket: return kBucketMs;
            case Mode::Tape: return kWowMs + kFlutterMs;
            case Mode::Digital: return kJitterMs;
            case Mode::Diffuse: break; // moves inside its cloud instead
        }
        return 0.0;
    }

    // From -1 to 1.
    double swing (Mode mode) const noexcept
    {
        switch (mode)
        {
            case Mode::Clean: return std::sin (2.0 * std::numbers::pi * phase_);
            case Mode::Bucket: return std::sin (2.0 * std::numbers::pi * bucketPhase_);
            case Mode::Tape: return (kWowMs * wow_.smooth() + kFlutterMs * flutter_.smooth()) / (kWowMs + kFlutterMs);
            case Mode::Digital: return jitter_.linear();
            case Mode::Diffuse: break;
        }
        return 0.0;
    }

    double hzOf (const Clocked& clock) const noexcept
    {
        return &clock == &wow_ ? kWowClockHz : &clock == &flutter_ ? kFlutterClockHz : kJitterClockHz;
    }

    Position compute() const noexcept
    {
        const double depth = drift_.value(), spread = spread_.value(), other = (1.0 - 2.0 * spread) * depth;
        const auto place = [&] (double time, Mode mode) -> std::array<double, 2> // of each channel
        {
            const double most = longestSwingMs (mode) * rate_ / 1000.0;
            if (depth == 0.0 || most == 0.0)
                return { time, time };
            const double now = swing (mode), reach = std::min (most, kDriftOfTime * time);
            const double left = time + depth * now * reach;
            return { left, spread == 0.0 ? left : time + other * now * reach };
        };
        const auto to = place (to_, toMode_);
        if (fadeLeft_ == 0)
            return { to[0], to[0], 1.0, to[1], to[1] }; // `from` is not heard
        const double x = 1.0 - static_cast<double> (fadeLeft_) / fadeLength_;
        const auto from = place (from_, fromMode_);
        return { from[0], to[0], x * x * (3.0 - 2.0 * x), from[1], to[1] };
    }

    double rate_ = 96000.0;
    int lag_ = 0;
    int fadeLength_ = 1, fadeLeft_ = 0, driftRamp_ = 1;
    int stepLength_ = 1, stepEase_ = 1, stepLeft_ = 0;
    double speed_ = 0.0, eased_ = 0.0;
    double wanted_ = 0.0, from_ = 0.0, to_ = 0.0;
    Mode wantedMode_ = Mode::Clean, fromMode_ = Mode::Clean, toMode_ = Mode::Clean;
    double phase_ = 0.0, bucketPhase_ = 0.0; // turns
    Clocked wow_ { 8 }, flutter_ { 9 }, jitter_ { 10 };
    LinearRamp<double> drift_;
    LinearRamp<double> spread_; // 0: both channels move together, 1: opposite ways
    std::array<Position, kLongestLag + 1> past_ {};
    int write_ = 0;
};

} // namespace converse
