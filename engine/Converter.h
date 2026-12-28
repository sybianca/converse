// SPDX-License-Identifier: AGPL-3.0-only
// Half-band filter adapted from Convect, engine/Oversampler.h (commit 2ede4f0), itself from Contort, AGPL-3.0-only.
// The two directions of a 2x conversion, separated because the echo loop runs between them.
//
// Latency. The prototype is a linear-phase half-band FIR of 97 taps at the internal (doubled) rate, so
// its centre is tap 48 and each direction delays by exactly 48 internal samples = 24 host samples.
// No half-sample offset between the polyphase branches:
//  - up: the even output 2n is x[n-24] (internal time 2n-48); the odd output 2n+1 is filtered around
//    x[n-23.5] (internal time 2n-47). Both are 48 internal samples late.
//  - down: the output at host sample n is centred on internal time 2n-48, both for the even branch
//    (sample 2n-48) and the odd branch (between 2n-49 and 2n-47). It does not use the odd sample 2n+1.
// Up then down is therefore exactly 48 host samples.
#pragma once

#include <array>
#include <cstddef>

namespace converse
{
namespace detail
{
// SciPy 1.13.1 signal.remez(97, [0, .225, .275, .5], [1, 0],
//                         fs=1, maxiter=100, grid_density=64).
// Frequencies are relative to the doubled rate. Average mirrored taps, set
// tap 48 to .5, and zero all other even taps. Store odd taps 1 through 47.
inline constexpr std::array<double, 24> kHalfBandTaps {
    -8.9444018274814461e-05, 0.00013472256042955277, -0.00023220710506177117, 0.00037226273964614738,
    -0.00056644293818952749, 0.000828064743262542, -0.0011723503176721058, 0.001616625025158247,
    -0.0021806443995602423, 0.0028871381985681246, -0.0037626879414841392, 0.0048391552758135096,
    -0.0061560478284739548, 0.0077644042541379008, -0.0097333494187110802, 0.012161505244914354,
    -0.015197741478747147, 0.019081278230285686, -0.024225690602589348, 0.03141502129250421,
    -0.042335968099248542, 0.061387164011031281, -0.10472452713663438, 0.31784796230307366,
};

class HalfBandStage
{
public:
    // The even polyphase branch is a pure delay. The odd branch evaluates
    // both symmetric taps together at the input rate.
    std::array<double, 2> interpolate (double input) noexcept
    {
        input_.push (input);
        return { input_[kPhaseLength / 2], 2.0 * oddPhase (input_) };
    }

    // At the even output phase, the newest odd sample is still one tick in
    // the future. Filter with the previous odd history before appending it.
    double decimate (double even, double odd) noexcept
    {
        even_.push (even);
        const auto output = 0.5 * even_[kPhaseLength / 2] + oddPhase (odd_);
        odd_.push (odd);
        return output;
    }

private:
    static constexpr std::size_t kPhaseLength = 2 * kHalfBandTaps.size();
    static constexpr std::size_t kHistoryLength = 64; // power of two, for the index mask
    static_assert (kHistoryLength >= kPhaseLength);

    template <std::size_t MirrorLength>
    class History
    {
    public:
        void push (double value) noexcept
        {
            head_ = (head_ - 1) & (kHistoryLength - 1);
            samples_[head_] = value;
            if constexpr (MirrorLength != 0)
                samples_[head_ + kHistoryLength] = value;
        }

        double operator[] (std::size_t delay) const noexcept
        {
            if constexpr (MirrorLength != 0)
                return samples_[head_ + delay];
            else
                return samples_[(head_ + delay) & (kHistoryLength - 1)];
        }

    private:
        std::array<double, kHistoryLength + MirrorLength> samples_ {};
        std::size_t head_ {};
    };

    using MirroredHistory = History<kHistoryLength>;

    static double oddPhase (const MirroredHistory& samples) noexcept
    {
        // Independent accumulators allow overlapping the additions.
        std::array<double, 4> sums {};
        for (std::size_t tap = 0; tap < kHalfBandTaps.size(); tap += sums.size())
        {
            for (std::size_t lane = 0; lane < sums.size(); ++lane)
            {
                const auto index = tap + lane;
                sums[lane] += kHalfBandTaps[index]
                              * (samples[index] + samples[kPhaseLength - 1 - index]);
            }
        }
        return (sums[0] + sums[1]) + (sums[2] + sums[3]);
    }

    MirroredHistory input_;
    History<0> even_;
    MirroredHistory odd_;
};
} // namespace detail

// One channel. Factor 1 is a bit-exact pass-through.
class Converter
{
public:
    static constexpr double kOversampleBelowHz = 80000.0;
    static constexpr int kDirectionLatencySamples = 24; // host samples, see the top of the file

    static constexpr int factorFor (double hostRate) noexcept { return hostRate < kOversampleBelowHz ? 2 : 1; }

    void prepare (int factor) noexcept
    {
        factor_ = factor == 2 ? 2 : 1;
        reset();
    }

    void reset() noexcept { stage_ = {}; }

    int factor() const noexcept { return factor_; }
    int upLatency() const noexcept { return factor_ == 2 ? kDirectionLatencySamples : 0; }
    int roundTripLatency() const noexcept { return 2 * upLatency(); }

    // Writes factor() samples at the internal rate.
    void up (float input, float* out) noexcept
    {
        if (factor_ == 1)
        {
            out[0] = input;
            return;
        }
        const auto samples = stage_.interpolate (static_cast<double> (input));
        out[0] = static_cast<float> (samples[0]);
        out[1] = static_cast<float> (samples[1]);
    }

    // Reads factor() samples and returns one at the host rate.
    float down (const float* in) noexcept
    {
        if (factor_ == 1)
            return in[0];
        return static_cast<float> (stage_.decimate (static_cast<double> (in[0]), static_cast<double> (in[1])));
    }

private:
    detail::HalfBandStage stage_;
    int factor_ = 1;
};

} // namespace converse
