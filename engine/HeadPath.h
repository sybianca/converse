// SPDX-License-Identifier: AGPL-3.0-only
// Where the heads are. One path drives both heads: the output head follows it D samples early, which hides the
// cost of the conversions, and the loop head follows it D samples late. Without that lag, a moving head would
// put the first repeat and the next ones out of tune with each other (docs/ARCHITECTURE.md, Latence nulle).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "Clocked.h"
#include "Ramp.h"
#include "WornModes.h"

namespace converse
{

// Time crossfades between two heads, in every mode until CNVS-13. Wobble moves them, each mode in its own way.
class HeadPath
{
public:
    static constexpr double kFadeMs = 50.0;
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
    };

    void prepare (double internalRate, int lag) noexcept // the lag is that of both conversions
    {
        rate_ = internalRate;
        lag_ = lag;
        fadeLength_ = std::max (1, static_cast<int> (std::lround (kFadeMs * internalRate / 1000.0)));
        driftRamp_ = std::max (1, static_cast<int> (std::lround (kDriftRampMs * internalRate / 1000.0)));
    }

    void reset() noexcept
    {
        from_ = to_ = wanted_;
        fromMode_ = toMode_ = wantedMode_;
        fadeLeft_ = 0;
        drift_.reset (drift_.target());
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

    void advance() noexcept
    {
        if (fadeLeft_ > 0)
            --fadeLeft_;
        else if (wanted_ != to_ || wantedMode_ != toMode_)
        {
            from_ = to_;
            fromMode_ = toMode_;
            toMode_ = wantedMode_;
            to_ = wanted_;
            fadeLeft_ = fadeLength_;
        }
        drift_.next();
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

    const Position& now() const noexcept { return behind (1); }
    const Position& late() const noexcept { return behind (1 + lag_); }

private:
    const Position& behind (int steps) const noexcept
    {
        const int size = static_cast<int> (past_.size());
        return past_[static_cast<std::size_t> ((write_ - steps + size) % size)];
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
        const auto place = [&] (double time, Mode mode)
        {
            const double depth = drift_.value();
            const double most = longestSwingMs (mode) * rate_ / 1000.0;
            return depth == 0.0 || most == 0.0 ? time : time + depth * swing (mode) * std::min (most, kDriftOfTime * time);
        };
        const double x = 1.0 - static_cast<double> (fadeLeft_) / fadeLength_;
        return { place (from_, fromMode_), place (to_, toMode_), x * x * (3.0 - 2.0 * x) };
    }

    double rate_ = 96000.0;
    int lag_ = 0;
    int fadeLength_ = 1, fadeLeft_ = 0, driftRamp_ = 1;
    double wanted_ = 0.0, from_ = 0.0, to_ = 0.0;
    Mode wantedMode_ = Mode::Clean, fromMode_ = Mode::Clean, toMode_ = Mode::Clean;
    double phase_ = 0.0, bucketPhase_ = 0.0; // turns
    Clocked wow_ { 8 }, flutter_ { 9 }, jitter_ { 10 };
    LinearRamp<double> drift_;
    std::array<Position, kLongestLag + 1> past_ {};
    int write_ = 0;
};

} // namespace converse
