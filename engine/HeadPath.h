// SPDX-License-Identifier: AGPL-3.0-only
// Where the heads are. One path drives both heads: the output head follows it D samples early, which hides the
// cost of the conversions, and the loop head follows it D samples late. Without that lag, a moving head would
// put the first repeat and the next ones out of tune with each other (docs/ARCHITECTURE.md, Latence nulle).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "Ramp.h"

namespace converse
{

// Clean: Time crossfades between two still heads, Wobble moves both slowly.
class HeadPath
{
public:
    static constexpr double kFadeMs = 50.0;
    static constexpr double kDriftHz = 0.15;
    static constexpr double kDriftMs = 5.0;           // at Wobble 100 %: 8 cents at most
    static constexpr double kDriftOfTime = 0.25;      // and never more than this share of Time
    static constexpr double kDriftRampMs = 1000.0;    // the depth moves the head too: faster would bend the pitch
    static constexpr int kLongestLag = 96;            // internal samples

    struct Position
    {
        double from = 0.0, to = 0.0; // delays in internal samples
        double fade = 1.0;           // 0: `from` alone, 1: `to` alone
    };

    void prepare (double internalRate, int lag) noexcept
    {
        rate_ = internalRate;
        lag_ = lag;
        fadeLength_ = std::max (1, static_cast<int> (std::lround (kFadeMs * internalRate / 1000.0)));
        driftRamp_ = std::max (1, static_cast<int> (std::lround (kDriftRampMs * internalRate / 1000.0)));
    }

    void reset() noexcept
    {
        from_ = to_ = wanted_;
        fadeLeft_ = 0;
        drift_.reset (drift_.target());
        phase_ = 0.0;
        past_.fill (compute());
        write_ = 0;
    }

    // A head at rest sits on a whole internal sample, 6 microseconds away at most: Time alone then never costs
    // any highs, however many passes the echo makes.
    void setTimeMs (double ms) noexcept { wanted_ = std::round (ms * rate_ / 1000.0); }
    void setWobble (double amount) noexcept { drift_.setTarget (amount, driftRamp_); }

    void advance() noexcept
    {
        if (fadeLeft_ > 0)
            --fadeLeft_;
        else if (wanted_ != to_)
        {
            from_ = to_;
            to_ = wanted_;
            fadeLeft_ = fadeLength_;
        }
        drift_.next();
        phase_ += kDriftHz / rate_;
        if (phase_ >= 1.0)
            phase_ -= 1.0;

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

    Position compute() const noexcept
    {
        const double swing = drift_.value() == 0.0 ? 0.0 : drift_.value() * std::sin (2.0 * std::numbers::pi * phase_);
        const double most = kDriftMs * rate_ / 1000.0;
        const auto place = [&] (double time) { return time + swing * std::min (most, kDriftOfTime * time); };
        const double x = 1.0 - static_cast<double> (fadeLeft_) / fadeLength_;
        return { place (from_), place (to_), x * x * (3.0 - 2.0 * x) };
    }

    double rate_ = 96000.0;
    int lag_ = 0;
    int fadeLength_ = 1, fadeLeft_ = 0, driftRamp_ = 1;
    double wanted_ = 0.0, from_ = 0.0, to_ = 0.0;
    double phase_ = 0.0; // turns
    LinearRamp<double> drift_;
    std::array<Position, kLongestLag + 1> past_ {};
    int write_ = 0;
};

} // namespace converse
