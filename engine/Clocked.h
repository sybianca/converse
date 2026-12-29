// SPDX-License-Identifier: AGPL-3.0-only
// Randomness that belongs to time, not to samples: a draw every so many milliseconds, with a fixed seed. The same
// hiss, the same flutter and the same losses come out at every sample rate and at every render.
#pragma once

#include <cmath>
#include <cstdint>

namespace converse
{

// Added to a stream for the right channel, when Wide gives it draws of its own.
inline constexpr std::uint32_t kRightStream = 32;

// One draw in [-1, 1) for each index of each stream.
inline double draw (std::uint32_t stream, std::int64_t index) noexcept
{
    // Finaliser of SplitMix64 (public domain, S. Vigna).
    std::uint64_t z = (static_cast<std::uint64_t> (stream) << 40) + static_cast<std::uint64_t> (index) * 0x9e3779b97f4a7c15ull + 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    z ^= z >> 31;
    return static_cast<double> (static_cast<std::int64_t> (z)) * 0x1p-63;
}

class Clocked
{
public:
    explicit Clocked (std::uint32_t stream = 0) noexcept : stream_ (stream) {}

    void reset() noexcept { restart (0.0); }

    // `turns`: where the clock stands, in ticks, 0 or below.
    void restart (double turns) noexcept
    {
        index_ = 0;
        while (turns < 0.0)
        {
            turns += 1.0;
            --index_;
        }
        phase_ = turns;
        load();
    }

    // The same instant as another clock, with the draws of this one.
    void follow (const Clocked& other) noexcept
    {
        index_ = other.index_;
        phase_ = other.phase_;
        load();
    }

    // `step` in ticks, below 1.
    void advance (double step) noexcept
    {
        phase_ += step;
        if (phase_ >= 1.0)
        {
            phase_ -= 1.0;
            ++index_;
            a_ = b_;
            b_ = c_;
            c_ = d_;
            d_ = draw (stream_, index_ + 2);
        }
    }

    // Many steps at once.
    void skip (double turns) noexcept
    {
        const double place = phase_ + turns, whole = std::floor (place);
        index_ += static_cast<std::int64_t> (whole);
        phase_ = place - whole;
        load();
    }

    double phase() const noexcept { return phase_; }
    std::int64_t index() const noexcept { return index_; }

    double held() const noexcept { return b_; }
    double linear() const noexcept { return b_ + phase_ * (c_ - b_); }

    // Uniform cubic B-spline: level and slope are continuous, and it never leaves [-1, 1].
    double smooth() const noexcept
    {
        const double t = phase_, u = 1.0 - t;
        return (u * u * u * a_ + (4.0 - 6.0 * t * t + 3.0 * t * t * t) * b_
                + (4.0 - 6.0 * u * u + 3.0 * u * u * u) * c_ + t * t * t * d_) / 6.0;
    }

private:
    void load() noexcept
    {
        a_ = draw (stream_, index_ - 1);
        b_ = draw (stream_, index_);
        c_ = draw (stream_, index_ + 1);
        d_ = draw (stream_, index_ + 2);
    }

    std::uint32_t stream_;
    std::int64_t index_ = 0;
    double phase_ = 0.0;
    double a_ = 0.0, b_ = 0.0, c_ = 0.0, d_ = 0.0;
};

} // namespace converse
