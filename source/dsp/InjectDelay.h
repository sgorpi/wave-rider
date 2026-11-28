/*  Wave Rider — fractional-delay read-back of a slot's value stream
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <array>
#include <cmath>
#include <vector>

/*  The interpolation kernel for InjectDelay: a Kaiser-windowed sinc of
    16 taps with its cutoff at Nyquist, tabulated at 512 fractional phases.

    The cutoff at Nyquist keeps it an interpolator: at a whole-sample delay
    every tap but one is zero, so the value passes unchanged. Every phase is
    normalised to a sum of 1, so a constant stays constant at any delay.

    Built once in the constructor (it allocates nothing, but computing it
    is not cheap); the processor owns one and shares it.
*/
class InjectKernel
{
public:
    static constexpr int halfTaps = 8;
    static constexpr int taps = 2 * halfTaps;
    static constexpr int phases = 512;
    static constexpr double kaiserBeta = 7.0;

    InjectKernel();

    /** The weights for the samples at delays D - 7 .. D + 8, for a delay of
        D + fraction (0 <= fraction < 1), written to `weights`. */
    void getWeights (double fraction, std::array<float, taps>& weights) const noexcept;

private:
    // Row p holds the weights for fraction p / phases; one extra row for
    // interpolating up to fraction 1.
    std::array<std::array<float, taps>, phases + 1> table {};
};

/*  One slot's value stream for one channel, read back at a fractional
    delay. This is how a slot's inject offset q is applied: the value for
    time n is pushed at n and the wet output for time n - L reads the
    stream at delay L + q.

    Per sample: push() once, then read() once. A delay of 0 reads the value
    just pushed.

    Reading needs halfTaps samples on both sides of the delay. Closer than
    that to the newest sample there is no future to read, so below 7
    samples of delay the read is a linear interpolation, blended into the
    full kernel between 7 and 9 samples. Whole-sample delays are exact
    everywhere.

    See docs/architecture.md, "Definitions".
*/
class InjectDelay
{
public:
    /** Delays where the read is linear, and where it is the full kernel. */
    static constexpr double linearBelow = InjectKernel::halfTaps - 1;
    static constexpr double kernelFrom = InjectKernel::halfTaps + 1;

    /** The only place that allocates. Leaves the history silent. */
    void prepare (int maxDelaySamples);

    void clear() noexcept;

    void push (float value) noexcept
    {
        writeIndex = (writeIndex + 1) & mask;
        history[(size_t) writeIndex] = value;

        if (std::abs (value) > 0.0f)
            quietFor = 0;
        else if (quietFor <= maxDelay + InjectKernel::halfTaps)
            ++quietFor;
    }

    /** The stream at `delaySamples` ago, limited to 0 .. maxDelaySamples. */
    float read (double delaySamples, const InjectKernel& kernel) const noexcept;

    int getMaxDelay() const noexcept { return maxDelay; }

private:
    float at (int delay) const noexcept { return history[(size_t) ((writeIndex - delay) & mask)]; }

    std::vector<float> history { 0.0f };
    int mask = 0;
    int writeIndex = 0;
    int maxDelay = 0;
    int quietFor = 0; // samples since the last non-zero push
};
