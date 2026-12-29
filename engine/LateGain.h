// SPDX-License-Identifier: AGPL-3.0-only
// A gain that follows the sound through the line. What is heard now was written a while ago, under the settings of that
// moment: its level must be made up for as it was then. With the gain of now, moving Drive would leave the echo already
// in the line up to 15 dB too loud, or too soft, for as long as Time lasts.
#pragma once

#include <cstddef>
#include <vector>

namespace converse
{

class LateGain
{
public:
    static constexpr int kPeriod = 16; // samples between two notes of the gain, joined by straight lines

    void prepare (int longest)
    {
        notes_.assign (static_cast<std::size_t> (longest / kPeriod + 3), 1.0f);
        reset (1.0f);
    }

    void reset (float gain) noexcept
    {
        now_ = gain;
        for (auto& note : notes_)
            note = gain;
        newest_ = 0;
        sinceNote_ = 0;
        moving_ = 0;
    }

    // Once per sample, before read().
    void write (float gain) noexcept
    {
        if (gain != now_)
            moving_ = static_cast<int> (notes_.size()) * kPeriod;
        else if (moving_ > 0)
            --moving_;
        now_ = gain;
        if (moving_ == 0)
            return; // every note is this gain
        if (++sinceNote_ < kPeriod)
            return;
        sinceNote_ = 0;
        newest_ = newest_ == 0 ? notes_.size() - 1 : newest_ - 1;
        notes_[newest_] = gain;
    }

    // The gain of `delay` samples ago.
    float read (double delay) const noexcept
    {
        if (moving_ == 0)
            return now_;
        const double place = (delay - sinceNote_) / kPeriod; // the newest note is sinceNote_ samples old
        const auto whole = static_cast<std::size_t> (place > 0.0 ? place : 0.0);
        if (whole + 1 >= notes_.size())
            return note (notes_.size() - 1);
        const float a = note (whole);
        return a + static_cast<float> (place - static_cast<double> (whole)) * (note (whole + 1) - a);
    }

private:
    float note (std::size_t ago) const noexcept
    {
        const std::size_t place = newest_ + ago;
        return notes_[place < notes_.size() ? place : place - notes_.size()];
    }

    std::vector<float> notes_ = std::vector<float> (3, 1.0f);
    std::size_t newest_ = 0;
    float now_ = 1.0f;
    int sinceNote_ = 0;
    int moving_ = 0; // samples until every note is the same
};

} // namespace converse
