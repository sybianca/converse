// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <array>
#include <cstddef>

namespace converse
{

namespace detail
{
    // Reciprocals of the Lagrange denominators, so that no division happens at run time.
    template <int Points>
    constexpr std::array<double, Points> lagrangeReciprocals() noexcept
    {
        std::array<double, Points> reciprocals {};

        for (int k = 0; k < Points; ++k)
        {
            double denominator = 1.0;

            for (int m = 0; m < Points; ++m)
                if (m != k)
                    denominator *= static_cast<double> (k - m);

            reciprocals[static_cast<std::size_t> (k)] = 1.0 / denominator;
        }

        return reciprocals;
    }
}

// Fractional delay read weights. With d the integer delay and fraction in [0, 1):
//   value at delay d + fraction = sum over k of w[k] * x[n - (d - (Points / 2 - 1) + k)]
//
// Lagrange and not Catmull-Rom: the read sits inside a feedback loop that must stay stable up to
// exactly 100 % feedback. Even-order Lagrange read in its central interval never exceeds unit gain,
// whereas Catmull-Rom boosts part of the spectrum, which would grow at every pass.
template <int Points>
constexpr void lagrangeWeights (double fraction, std::array<double, Points>& w) noexcept
{
    static_assert (Points == 4 || Points == 6 || Points == 8, "only 4, 6 or 8 points");

    constexpr auto reciprocals = detail::lagrangeReciprocals<Points>();
    constexpr int kCentre = Points / 2 - 1;

    // Product of all (t - node) except one, built from a forward and a backward running product.
    // At fraction 0 one factor is exactly zero, so the off-centre weights are exactly zero.
    double running = 1.0;

    for (int k = 0; k < Points; ++k)
    {
        w[static_cast<std::size_t> (k)] = running * reciprocals[static_cast<std::size_t> (k)];
        running *= fraction - static_cast<double> (k - kCentre);
    }

    running = 1.0;

    for (int k = Points - 1; k >= 0; --k)
    {
        w[static_cast<std::size_t> (k)] *= running;
        running *= fraction - static_cast<double> (k - kCentre);
    }
}

} // namespace converse
