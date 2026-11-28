/*  Wave Rider — tests for InjectDelay
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/InjectDelay.h>
#include <dsp/SampleDelay.h>

#include <numbers>
#include <random>

namespace
{
    const InjectKernel& kernel()
    {
        static const InjectKernel k;
        return k;
    }

    void pushNoise (InjectDelay& delay, int count, unsigned seed = 7)
    {
        std::mt19937 random (seed);
        std::uniform_real_distribution<float> uniform (-1.0f, 1.0f);

        for (int n = 0; n < count; ++n)
            delay.push (uniform (random));
    }
}

TEST_CASE ("InjectDelay: a whole-sample delay passes the value unchanged", "[delay]")
{
    InjectDelay delay;
    delay.prepare (300);

    std::vector<float> pushed;
    std::mt19937 random (3);
    std::uniform_real_distribution<float> uniform (-1.0f, 1.0f);

    for (int n = 0; n < 1000; ++n)
    {
        pushed.push_back (uniform (random));
        delay.push (pushed.back());

        // In the linear zone, the blend zone, the full kernel, and both ends.
        for (const int d : { 0, 1, 3, 7, 8, 9, 40, 300 })
        {
            const float expected = n >= d ? pushed[(size_t) (n - d)] : 0.0f;
            CHECK (delay.read ((double) d, kernel()) == expected);
        }
    }
}

TEST_CASE ("InjectDelay: a fractional delay of a 10 kHz sine is accurate", "[delay]")
{
    const double cycles = 10000.0 / 48000.0;
    const double d = GENERATE (9.0 + 0.37, 20.5, 100.83, 299.01);
    CAPTURE (d);

    InjectDelay delay;
    delay.prepare (300);

    const auto sine = [cycles] (double n) { return std::sin (2.0 * std::numbers::pi * cycles * n); };
    const auto whole = std::floor (d);
    const auto fraction = d - whole;
    double worst = 0.0, worstLinear = 0.0;

    for (int n = 0; n < 1000; ++n)
    {
        delay.push ((float) sine (n));

        if (n < 400)
            continue;

        const auto exact = sine (n - d);
        worst = std::max (worst, std::abs ((double) delay.read (d, kernel()) - exact));

        const auto linear = sine (n - whole) + fraction * (sine (n - whole - 1.0) - sine (n - whole));
        worstLinear = std::max (worstLinear, std::abs (linear - exact));
    }

    CHECK (worst < 1.0e-3);

    // Linear interpolation would be far off: the test can tell the two apart.
    if (fraction > 0.1 && fraction < 0.9)
        CHECK (worstLinear > 0.05);
}

TEST_CASE ("InjectDelay: close to the newest sample the read is linear", "[delay]")
{
    InjectDelay delay;
    delay.prepare (100);
    pushNoise (delay, 200);

    for (double d = 0.0; d < InjectDelay::linearBelow; d += 0.0371)
    {
        CAPTURE (d);
        const int whole = (int) std::floor (d);
        const auto a = delay.read ((double) whole, kernel());
        const auto b = delay.read ((double) whole + 1.0, kernel());
        const auto expected = a + (float) (d - whole) * (b - a);
        CHECK (std::abs (delay.read (d, kernel()) - expected) < 1.0e-6f);
    }
}

TEST_CASE ("InjectDelay: the read changes smoothly with the delay, also across the blend", "[delay]")
{
    InjectDelay delay;
    delay.prepare (100);
    pushNoise (delay, 200);

    // Uniform noise moves by at most 2 per sample; over a step of 1/1000 of a
    // sample, a smooth read moves by a few thousandths at most.
    constexpr double step = 0.001;
    float previous = delay.read (5.0, kernel());
    float worst = 0.0f;

    for (double d = 5.0 + step; d < 12.0; d += step)
    {
        const auto now = delay.read (d, kernel());
        worst = std::max (worst, std::abs (now - previous));
        previous = now;
    }

    CHECK (worst < 0.01f);
}

TEST_CASE ("InjectDelay: a constant stays constant at any delay", "[delay]")
{
    InjectDelay delay;
    delay.prepare (100);

    for (int n = 0; n < 200; ++n)
        delay.push (0.75f);

    for (double d = 0.0; d <= 100.0; d += 0.173)
    {
        CAPTURE (d);
        CHECK (std::abs (delay.read (d, kernel()) - 0.75f) < 1.0e-6f);
    }
}

TEST_CASE ("InjectDelay: the delay is limited to 0 .. max", "[delay]")
{
    InjectDelay delay;
    delay.prepare (50);
    pushNoise (delay, 200);

    CHECK (delay.read (-3.5, kernel()) == delay.read (0.0, kernel()));
    CHECK (delay.read (50.0 + 7.25, kernel()) == delay.read (50.0, kernel()));
}

TEST_CASE ("InjectDelay: once the history within reach is silent, the read is 0", "[delay]")
{
    InjectDelay delay;
    delay.prepare (50);
    pushNoise (delay, 100);

    // The last noise sample is still within reach of the longest delay.
    for (int n = 0; n < 50; ++n)
        delay.push (0.0f);

    CHECK (delay.read (50.0, kernel()) != 0.0f);

    for (int n = 0; n < InjectKernel::halfTaps + 1; ++n)
        delay.push (0.0f);

    for (double d = 0.0; d <= 50.0; d += 0.5)
        CHECK (delay.read (d, kernel()) == 0.0f);

    // And a new value is heard again straight away.
    delay.push (0.5f);
    CHECK (delay.read (0.0, kernel()) == 0.5f);
}

TEST_CASE ("InjectDelay and SampleDelay do not allocate after prepare", "[delay]")
{
    InjectDelay inject;
    inject.prepare (3360);
    SampleDelay delay;
    delay.prepare (960);

    const AllocationCounter counter;

    for (int i = 0; i < 10000; ++i)
    {
        inject.push (0.1f);
        inject.read (0.37 * i, kernel());
        delay.process (0.5f, i % 961);
    }

    inject.clear();
    delay.clear();

    CHECK (counter.count() == 0);
}

TEST_CASE ("SampleDelay delays by whole samples", "[delay]")
{
    SampleDelay delay;
    delay.prepare (20);

    for (const int samples : { 0, 1, 7, 20 })
    {
        CAPTURE (samples);
        delay.clear();

        for (int i = 0; i < 100; ++i)
        {
            const auto out = delay.process ((float) (i + 1), samples);
            CHECK (out == (i < samples ? 0.0f : (float) (i + 1 - samples)));
        }
    }
}
