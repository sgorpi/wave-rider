/*  Wave Rider — fractional-delay read-back of a slot's value stream
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "InjectDelay.h"

#include <algorithm>
#include <numbers>

namespace
{
    // Modified Bessel function of the first kind, order 0.
    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        const double quarterSquare = 0.25 * x * x;

        for (int k = 1; k < 64 && term > 1.0e-17 * sum; ++k)
        {
            term *= quarterSquare / ((double) k * (double) k);
            sum += term;
        }

        return sum;
    }

    double windowedSinc (double x)
    {
        constexpr double half = InjectKernel::halfTaps;

        if (std::abs (x) >= half)
            return 0.0;

        const double sinc = std::abs (x) < 1.0e-12 ? 1.0 : std::sin (std::numbers::pi * x) / (std::numbers::pi * x);
        const double r = x / half;
        return sinc * besselI0 (InjectKernel::kaiserBeta * std::sqrt (1.0 - r * r)) / besselI0 (InjectKernel::kaiserBeta);
    }
}

InjectKernel::InjectKernel()
{
    for (int p = 0; p <= phases; ++p)
    {
        auto& row = table[(size_t) p];
        const double fraction = (double) p / phases;

        // Tap t is the sample at delay D + k with k = t - (halfTaps - 1).
        double sum = 0.0;
        std::array<double, taps> weights {};

        for (int t = 0; t < taps; ++t)
        {
            weights[(size_t) t] = windowedSinc (fraction - (t - (halfTaps - 1)));
            sum += weights[(size_t) t];
        }

        for (int t = 0; t < taps; ++t)
            row[(size_t) t] = (float) (weights[(size_t) t] / sum);
    }

    // The whole-sample rows exactly, rather than to rounding.
    table[0].fill (0.0f);
    table[0][(size_t) (halfTaps - 1)] = 1.0f;
    table[(size_t) phases].fill (0.0f);
    table[(size_t) phases][(size_t) halfTaps] = 1.0f;
}

void InjectKernel::getWeights (double fraction, std::array<float, taps>& weights) const noexcept
{
    const double position = std::clamp (fraction, 0.0, 1.0) * phases;
    const int p = std::min ((int) position, phases - 1);
    const auto between = (float) (position - p);
    const auto& lower = table[(size_t) p];
    const auto& upper = table[(size_t) p + 1];

    for (size_t t = 0; t < (size_t) taps; ++t)
        weights[t] = lower[t] + between * (upper[t] - lower[t]);
}

void InjectDelay::prepare (int maxDelaySamples)
{
    maxDelay = std::max (0, maxDelaySamples);

    // Room for the kernel's reach past the longest delay.
    int size = 1;

    while (size < maxDelay + InjectKernel::halfTaps + 2)
        size <<= 1;

    history.assign ((size_t) size, 0.0f);
    mask = size - 1;
    writeIndex = 0;
    quietFor = maxDelay + InjectKernel::halfTaps + 1;
}

void InjectDelay::clear() noexcept
{
    std::fill (history.begin(), history.end(), 0.0f);
    quietFor = maxDelay + InjectKernel::halfTaps + 1;
}

float InjectDelay::read (double delaySamples, const InjectKernel& kernel) const noexcept
{
    // Nothing but silence within reach.
    if (quietFor > maxDelay + InjectKernel::halfTaps)
        return 0.0f;

    const double delay = std::clamp (delaySamples, 0.0, (double) maxDelay);
    const double whole = std::floor (delay);
    const int d = (int) whole;
    const double fraction = delay - whole;

    // A whole-sample delay passes the value unchanged.
    if (fraction <= 0.0)
        return at (d);

    const auto linear = [&] {
        return at (d) + (float) fraction * (at (d + 1) - at (d));
    };

    if (delay < linearBelow)
        return linear();

    std::array<float, InjectKernel::taps> weights;
    kernel.getWeights (fraction, weights);

    float sum = 0.0f;

    for (int t = 0; t < InjectKernel::taps; ++t)
        sum += weights[(size_t) t] * at (d + t - (InjectKernel::halfTaps - 1));

    if (delay >= kernelFrom)
        return sum;

    // Between the two: blend, so the response changes without a step.
    const auto amount = (float) ((delay - linearBelow) / (kernelFrom - linearBelow));
    const auto lin = linear();
    return lin + amount * (sum - lin);
}
