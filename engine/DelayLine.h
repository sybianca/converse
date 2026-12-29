// SPDX-License-Identifier: AGPL-3.0-only
// One channel of the echo. One class per channel, so that a second line can be added later (docs/BACKLOG.md).
#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Interpolation.h"

namespace converse
{

// A place in the line, computed once for both channels.
struct ReadPoint
{
    static constexpr int kPoints = 8; // docs/adr/0001

    int whole = 0;
    bool exact = true; // on a sample: read as it is, with no loss at all
    std::array<double, kPoints> weights;

    static ReadPoint at (double delay) noexcept
    {
        ReadPoint p;
        const double floor = std::floor (delay);
        const double fraction = delay - floor;
        p.whole = static_cast<int> (floor);
        p.exact = fraction == 0.0;
        if (p.exact)
            p.weights.fill (0.0);
        else
            lagrangeWeights<kPoints> (fraction, p.weights);
        return p;
    }
};

class DelayLine
{
public:
    // Reading needs samples on both sides of the head.
    static constexpr int kMargin = ReadPoint::kPoints / 2;

    void prepare (int longestDelay)
    {
        samples_.assign (std::bit_ceil (static_cast<std::size_t> (longestDelay + 2 * kMargin)), 0.0f);
        mask_ = samples_.size() - 1;
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : samples_)
            s = 0.0f;
        head_ = 0;
    }

    // Read before write: a delay of n gives the sample written n writes ago, counting the coming one as 0.
    double read (const ReadPoint& p) const noexcept
    {
        if (p.exact)
            return at (p.whole);
        double sum = 0.0;
        const std::size_t newest = (head_ - static_cast<std::size_t> (p.whole - (ReadPoint::kPoints / 2 - 1))) & mask_;
        if (newest >= ReadPoint::kPoints - 1) // the points do not straddle the end of the memory
        {
            const float* const s = samples_.data() + newest;
            for (int i = 0; i < ReadPoint::kPoints; ++i)
                sum += p.weights[static_cast<std::size_t> (i)] * static_cast<double> (s[-i]);
            return sum;
        }
        for (int i = 0; i < ReadPoint::kPoints; ++i)
            sum += p.weights[static_cast<std::size_t> (i)] * at (p.whole - (ReadPoint::kPoints / 2 - 1) + i);
        return sum;
    }

    void write (float x) noexcept
    {
        samples_[head_] = x;
        head_ = (head_ + 1) & mask_;
    }

private:
    double at (int delay) const noexcept
    {
        return static_cast<double> (samples_[(head_ - static_cast<std::size_t> (delay)) & mask_]);
    }

    std::vector<float> samples_;
    std::size_t mask_ = 0;
    std::size_t head_ = 0;
};

} // namespace converse
