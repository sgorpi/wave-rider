/*  Wave Rider — tests for FitPair
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <dsp/FitPair.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <cstdio>
#include <random>
#include <vector>

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int fadeSamples = 480; // FitPair::crossfadeSeconds at 48 kHz

    std::vector<double> whiteNoise (size_t numSamples, unsigned seed)
    {
        std::mt19937 rng (seed);
        std::uniform_real_distribution<double> dist (-1.0, 1.0);
        std::vector<double> v (numSamples);
        for (auto& x : v)
            x = dist (rng);
        return v;
    }

    /*  A PolyFit built from nothing but the last `window` samples up to and
        including x[newest] (silence before the start of x). It has run for
        exactly one window length, so it carries no drift. */
    class FreshFit
    {
    public:
        FreshFit (const std::vector<double>& x, size_t newest, int window)
            : newestCoordinate (window - 1)
        {
            fit.prepare (window);
            fit.configure (window);

            for (int k = window - 1; k >= 0; --k)
                fit.update ((size_t) k <= newest ? x[newest - (size_t) k] : 0.0);
        }

        double at (double position, int degree) const { return fit.evaluate (newestCoordinate + position, degree); }

    private:
        PolyFit fit;
        double newestCoordinate;
    };

    // Largest difference between the pair and a fresh fit of `window`, over
    // positions spread through the window, for one degree.
    double errorAgainstFresh (const FitPair& pair, const std::vector<double>& x, size_t newest, int window, int degree)
    {
        const FreshFit fresh (x, newest, window);
        double worst = 0.0;

        for (int step = 0; step <= 8; ++step)
        {
            const double position = -(window - 1) * step / 8.0;
            worst = std::max (worst, std::abs (pair.evaluate (position, degree) - fresh.at (position, degree)));
        }

        return worst;
    }
}

TEST_CASE ("FitPair matches a fresh fit of the same window at all times", "[dsp][fitpair]")
{
    for (const int window : { 10, 96, 441, 2400 })
    {
        CAPTURE (window);
        const auto x = whiteNoise ((size_t) window * 7 + 13, 11);

        FitPair pair;
        pair.prepare (sampleRate, 2400);
        pair.setWindow (window);
        pair.reset();

        REQUIRE (pair.getWindowSamples() == window);

        double worst = 0.0;

        for (size_t n = 0; n < x.size(); ++n)
        {
            pair.push (x[n]);

            // Includes the first window (history is silence) and samples
            // right before and after every hand-over between the two fits.
            const auto phase = (int) ((n + 1) % (size_t) window);
            if (phase <= 1 || phase == window - 1 || n % 37 == 0)
                for (const int degree : { 0, 3, 8 })
                    worst = std::max (worst, errorAgainstFresh (pair, x, n, window, degree));
        }

        CAPTURE (worst);
        CHECK (worst < 1.0e-7);
        CHECK_FALSE (pair.isTransitioning());
    }
}

TEST_CASE ("FitPair changes the window by warm-up, crossfade and swap", "[dsp][fitpair]")
{
    const int oldWindow = 96;
    const int newWindow = GENERATE_COPY (10, 300, 2400);
    const int degree = 3;
    CAPTURE (newWindow);

    const auto x = whiteNoise (8000, 5);

    FitPair pair;
    pair.prepare (sampleRate, 2400);
    pair.setWindow (oldWindow);
    pair.reset();

    size_t n = 0;
    const auto push = [&] { pair.push (x[n]); return n++; };

    for (int i = 0; i < 500; ++i)
        push();

    pair.setWindow (newWindow);
    CHECK_FALSE (pair.isTransitioning());

    // The sample that notices the change, then the warm-up: still the old fit.
    for (int i = 0; i <= newWindow; ++i)
    {
        const auto newest = push();
        REQUIRE (pair.isTransitioning());
        REQUIRE (pair.getWindowSamples() == oldWindow);
        REQUIRE (errorAgainstFresh (pair, x, newest, oldWindow, degree) < 1.0e-7);
    }

    // The crossfade: a straight line from the old fit to the new one.
    for (int i = 1; i < fadeSamples; ++i)
    {
        const auto newest = push();
        REQUIRE (pair.isTransitioning());

        const FreshFit from (x, newest, oldWindow);
        const FreshFit to (x, newest, newWindow);
        const double amount = (double) i / fadeSamples;

        for (const double position : { 0.0, -4.5, 20.0 })
        {
            const double expected = from.at (position, degree) + amount * (to.at (position, degree) - from.at (position, degree));
            REQUIRE (std::abs (pair.evaluate (position, degree) - expected) < 1.0e-6 * std::max (1.0, std::abs (expected)));
        }
    }

    const auto newest = push();
    CHECK_FALSE (pair.isTransitioning());
    CHECK (pair.getWindowSamples() == newWindow);
    CHECK (errorAgainstFresh (pair, x, newest, newWindow, degree) < 1.0e-7);
}

TEST_CASE ("FitPair picks up a window change made during a transition afterwards", "[dsp][fitpair]")
{
    const auto x = whiteNoise (6000, 9);

    FitPair pair;
    pair.prepare (sampleRate, 2400);
    pair.setWindow (96);
    pair.reset();

    size_t n = 0;

    for (; n < 200; ++n)
        pair.push (x[n]);

    pair.setWindow (300);
    for (int i = 0; i < 100; ++i)
        pair.push (x[n++]);

    pair.setWindow (50); // in the middle of the warm-up for 300

    for (int i = 0; i < 300 + fadeSamples; ++i)
        pair.push (x[n++]);

    // The first transition ran to its end ...
    CHECK (pair.getWindowSamples() == 300);

    // ... and the second one follows.
    for (int i = 0; i < 1 + 50 + fadeSamples; ++i)
        pair.push (x[n++]);

    CHECK (pair.getWindowSamples() == 50);
    CHECK_FALSE (pair.isTransitioning());
    CHECK (errorAgainstFresh (pair, x, n - 1, 50, 8) < 1.0e-7);
}

TEST_CASE ("FitPair clamps the window to the prepared maximum", "[dsp][fitpair]")
{
    FitPair pair;
    pair.prepare (sampleRate, 100);

    pair.setWindow (5000);
    pair.reset();
    CHECK (pair.getWindowSamples() == 100);

    pair.setWindow (0);
    pair.reset();
    CHECK (pair.getWindowSamples() == 1);
}

TEST_CASE ("FitPair recovers from non-finite input on reset", "[dsp][fitpair]")
{
    FitPair pair;
    pair.prepare (sampleRate, 96);

    pair.push (std::numeric_limits<double>::quiet_NaN());
    CHECK_FALSE (pair.isFinite());
    CHECK_FALSE (std::isfinite (pair.evaluate (0.0, 3)));

    pair.reset();
    pair.push (0.5);
    CHECK (pair.isFinite());
    CHECK (std::isfinite (pair.evaluate (0.0, 3)));
}

TEST_CASE ("FitPair does not allocate after prepare", "[dsp][fitpair]")
{
    const auto x = whiteNoise (12000, 3);

    FitPair pair;
    pair.prepare (sampleRate, 2400);

    double sink = 0.0;
    int allocations = 0;

    {
        const AllocationCounter counter;

        pair.setWindow (96);
        pair.reset();

        for (size_t n = 0; n < x.size(); ++n)
        {
            if (n == 1000)
                pair.setWindow (2400);
            if (n == 6000)
                pair.setWindow (7);

            pair.push (x[n]);
            sink += pair.evaluate (0.25, 8);
        }

        allocations = counter.count();
    }

    CHECK (allocations == 0);
    CHECK (std::isfinite (sink));
}

// 10 minutes of full-scale noise. With the default window that is 300 000
// window lengths, and 2.9 million for the 10-sample window.
TEST_CASE ("FitPair stays accurate over 10 minutes of noise", "[dsp][fitpair][slow]")
{
    const int degree = 8;
    const size_t total = (size_t) (600.0 * sampleRate);
    // Compare about once a second. One sample short of a second, so that the
    // comparisons walk through every age of the fit being read, including the
    // last sample before a hand-over, where it is oldest.
    const size_t blockLength = (size_t) sampleRate - 1;

    for (const int window : { 10, 96 })
    {
        CAPTURE (window);

        FitPair pair;
        pair.prepare (sampleRate, 2400);
        pair.setWindow (window);
        pair.reset();

        std::mt19937 rng (77);
        std::uniform_real_distribution<double> dist (-1.0, 1.0);
        std::vector<double> block (blockLength);

        double worst = 0.0;

        for (size_t done = 0; done < total; done += blockLength)
        {
            for (auto& v : block)
            {
                v = dist (rng);
                pair.push (v);
            }

            worst = std::max (worst, errorAgainstFresh (pair, block, blockLength - 1, window, degree));
        }

        CAPTURE (worst);
        CHECK (pair.isFinite());
        CHECK (worst < 1.0e-6);
    }
}

// Not a pass/fail test. Run with: ./build/Tests "[fitsurvey]"
// Prints the drift of the fit with and without the refresh.
TEST_CASE ("FitPair drift survey, refresh on and off", "[.fitsurvey]")
{
    const int window = 96;
    const size_t blockLength = (size_t) sampleRate - 1; // see the test above

    for (const bool refresh : { false, true })
    {
        std::printf ("\nrefresh %s, window %d samples, error against a fresh fit (in-window, full-scale noise)\n", refresh ? "on" : "off", window);
        std::printf ("%10s %12s %12s %12s\n", "seconds", "degree 3", "degree 6", "degree 8");

        FitPair pair;
        pair.prepare (sampleRate, 2400);
        pair.setRefreshEnabled (refresh);
        pair.setWindow (window);
        pair.reset();

        std::mt19937 rng (77);
        std::uniform_real_distribution<double> dist (-1.0, 1.0);
        std::vector<double> block (blockLength);
        std::array<double, 3> worst {};

        for (int second = 1; second <= 600; ++second)
        {
            for (auto& v : block)
            {
                v = dist (rng);
                pair.push (v);
            }

            int column = 0;
            for (const int degree : { 3, 6, 8 })
            {
                auto& w = worst[(size_t) column++];
                w = std::max (w, errorAgainstFresh (pair, block, blockLength - 1, window, degree));
            }

            if (second == 1 || second == 10 || second == 60 || second == 600)
                std::printf ("%10d %12.1e %12.1e %12.1e\n", second, worst[0], worst[1], worst[2]);
        }
    }
}
