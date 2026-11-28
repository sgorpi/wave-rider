/*  Wave Rider — tests for PolyFit against FFAL
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <dsp/PolyFit.h>
#include "reference/ffal/OrthogonalPolynomialSlidingWindow.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>

namespace
{
    std::vector<double> whiteNoise (size_t numSamples, unsigned seed)
    {
        std::mt19937 rng (seed);
        std::uniform_real_distribution<double> dist (-1.0, 1.0);
        std::vector<double> v (numSamples);
        for (auto& x : v)
            x = dist (rng);
        return v;
    }

    /*  How closely PolyFit must follow FFAL. Both run the same recurrences,
        but the compiler may reorder them under fast math. MSVC's /fp:fast
        reorders more than -Ofast does with GCC or Clang, and degree 8 read
        beyond a long window magnifies that: up to about 1e-6 of full scale. */
#if JUCE_MSVC
    constexpr double ffalTolerance = 1e-5;
#else
    constexpr double ffalTolerance = 1e-9;
#endif

    bool closeTo (double value, double expected, double relativeTolerance)
    {
        return std::abs (value - expected) <= relativeTolerance * std::max (1.0, std::abs (expected));
    }

    // Bit-for-bit equality, for results that must not differ at all.
    bool identical (double a, double b)
    {
        return std::bit_cast<std::uint64_t> (a) == std::bit_cast<std::uint64_t> (b);
    }

    /*  Independent reference for the survey: least-squares fit of the given
        degree to `window` (oldest sample first), solved in long double through
        the normal equations in a Chebyshev basis on [-1, 1]. Shares nothing
        with the recurrences in PolyFit. */
    class DirectFit
    {
    public:
        DirectFit (const std::vector<double>& window, int degreeToUse)
            : degree (degreeToUse), m ((long double) window.size() - 1.0L)
        {
            constexpr int n = PolyFit::numCoefficients;
            const int size = degree + 1;
            std::array<std::array<long double, n + 1>, n> a {};
            std::array<long double, n> basis {};

            for (size_t k = 0; k < window.size(); ++k)
            {
                chebyshev ((long double) k, basis);

                for (int i = 0; i < size; ++i)
                {
                    for (int j = 0; j < size; ++j)
                        a[(size_t) i][(size_t) j] += basis[(size_t) i] * basis[(size_t) j];

                    a[(size_t) i][(size_t) size] += basis[(size_t) i] * (long double) window[k];
                }
            }

            // Gaussian elimination with partial pivoting.
            for (int col = 0; col < size; ++col)
            {
                int pivot = col;
                for (int row = col + 1; row < size; ++row)
                    if (std::abs (a[(size_t) row][(size_t) col]) > std::abs (a[(size_t) pivot][(size_t) col]))
                        pivot = row;

                std::swap (a[(size_t) col], a[(size_t) pivot]);

                for (int row = col + 1; row < size; ++row)
                {
                    const auto f = a[(size_t) row][(size_t) col] / a[(size_t) col][(size_t) col];
                    for (int j = col; j <= size; ++j)
                        a[(size_t) row][(size_t) j] -= f * a[(size_t) col][(size_t) j];
                }
            }

            for (int row = size - 1; row >= 0; --row)
            {
                auto sum = a[(size_t) row][(size_t) size];
                for (int j = row + 1; j < size; ++j)
                    sum -= a[(size_t) row][(size_t) j] * coefs[(size_t) j];
                coefs[(size_t) row] = sum / a[(size_t) row][(size_t) row];
            }
        }

        double evaluate (double x) const
        {
            std::array<long double, PolyFit::numCoefficients> basis {};
            chebyshev ((long double) x, basis);

            long double sum = 0.0L;
            for (int i = 0; i <= degree; ++i)
                sum += coefs[(size_t) i] * basis[(size_t) i];
            return (double) sum;
        }

    private:
        void chebyshev (long double x, std::array<long double, PolyFit::numCoefficients>& t) const
        {
            const long double u = m > 0.0L ? 2.0L * x / m - 1.0L : 0.0L;
            t[0] = 1.0L;
            t[1] = u;
            for (size_t i = 2; i < t.size(); ++i)
                t[i] = 2.0L * u * t[i - 1] - t[i - 2];
        }

        int degree;
        long double m;
        std::array<long double, PolyFit::numCoefficients> coefs {};
    };
}

TEST_CASE ("PolyFit agrees with FFAL for every degree", "[dsp][polyfit]")
{
    for (int window : { 10, 96, 441, 2400 })
    {
        const auto input = whiteNoise ((size_t) (3 * window + 17), (unsigned) window);
        const double m = window - 1;
        const std::array<double, 7> positions { 0.0, 0.37 * m, m / 2.0, m, m + 1.5, m + 0.5 * window, -3.3 };

        PolyFit fit;
        fit.prepare (2400);
        fit.configure (window);

        std::vector<OrthogonalPolynomialSlidingWindow> references;
        for (int degree = 0; degree <= PolyFit::maxDegree; ++degree)
            references.emplace_back (degree, window);

        int mismatches = 0;
        double worst = 0.0;

        for (size_t n = 0; n < input.size(); ++n)
        {
            fit.update (input[n]);
            for (auto& reference : references)
                reference.update (input[n]);

            // Partly filled, exactly full, and well after wrap-around.
            if (n % 37 != 0 && n + 1 != (size_t) window && n + 1 != input.size())
                continue;

            for (int degree = 0; degree <= PolyFit::maxDegree; ++degree)
            {
                for (double x : positions)
                {
                    const double expected = references[(size_t) degree].eval (x);
                    const double actual = fit.evaluate (x, degree);
                    worst = std::max (worst, std::abs (actual - expected) / std::max (1.0, std::abs (expected)));

                    if (! closeTo (actual, expected, ffalTolerance))
                        ++mismatches;
                }
            }
        }

        CAPTURE (window, worst);
        CHECK (mismatches == 0);
    }
}

TEST_CASE ("PolyFit normalised coefficients match FFAL", "[dsp][polyfit]")
{
    const int window = 96;
    const auto input = whiteNoise (300, 7);

    PolyFit fit;
    fit.prepare (window);
    OrthogonalPolynomialSlidingWindow reference (PolyFit::maxDegree, window);

    for (double y : input)
    {
        fit.update (y);
        reference.update (y);
    }

    std::array<double, PolyFit::numCoefficients> coefs {};
    fit.getNormalisedCoefficients (coefs);
    const auto expected = reference.getOrthogonalCoefficients();

    // Relative to the largest coefficient: the high-degree ones are tiny.
    double largest = 0.0;
    for (const auto c : expected)
        largest = std::max (largest, std::abs (c));

    for (size_t i = 0; i < coefs.size(); ++i)
    {
        CAPTURE (i, coefs[i], expected[i]);
        CHECK (std::abs (coefs[i] - expected[i]) <= ffalTolerance * 1e-3 * largest);
    }
}

TEST_CASE ("PolyFit reproduces polynomial input, inside and beyond the window", "[dsp][polyfit]")
{
    // Coefficients of the input polynomial in t = n / 64, n the sample index.
    const std::array<double, 9> c { 0.3, -0.8, 0.5, 0.7, -0.4, 0.25, -0.15, 0.1, -0.05 };

    for (int window : { 32, 96 })
    {
        for (int inputDegree = 0; inputDegree <= PolyFit::maxDegree; ++inputDegree)
        {
            auto polynomial = [&] (double n) {
                const double t = n / 64.0;
                double sum = 0.0;
                for (int i = inputDegree; i >= 0; --i)
                    sum = sum * t + c[(size_t) i];
                return sum;
            };

            PolyFit fit;
            fit.prepare (window);

            // Just past the fill. The recursive update loses accuracy with
            // every window length it runs (see the survey at the end of this
            // file), so a long run would test the drift, not the fit.
            const int numSamples = window + 5;
            for (int n = 0; n < numSamples; ++n)
                fit.update (polynomial (n));

            const double m = window - 1;
            const double oldest = numSamples - window; // sample index at x = 0

            for (double x : { 0.0, 7.25, m / 2.0, m, m + 0.5, m + 10.0, m + 0.5 * window, -5.0 })
            {
                const double expected = polynomial (oldest + x);

                // Extrapolation magnifies the rounding error of the high
                // coefficients, so positions outside the window get a wider
                // tolerance. Both were set from the measured error (about
                // 2e-11 inside, 2e-7 outside) with some room.
                const bool inside = x >= 0.0 && x <= m;
                const double tolerance = inside ? 1e-9 : 1e-6;

                // Any fit degree from the input's degree upwards must reproduce it.
                for (int degree = inputDegree; degree <= PolyFit::maxDegree; ++degree)
                {
                    CAPTURE (window, inputDegree, degree, x);
                    CHECK (closeTo (fit.evaluate (x, degree), expected, tolerance));
                }
            }
        }
    }
}

TEST_CASE ("PolyFit configure gives the same result as a fresh instance", "[dsp][polyfit]")
{
    const auto input = whiteNoise (1000, 11);

    PolyFit reused;
    reused.prepare (441);
    reused.configure (441);
    for (size_t n = 0; n < 700; ++n)
        reused.update (input[n]);

    for (int window : { 96, 441, 10 })
    {
        reused.configure (window);
        REQUIRE (reused.getWindowSamples() == window);

        PolyFit fresh;
        fresh.prepare (window);

        for (size_t n = 0; n < (size_t) window; ++n)
        {
            reused.update (input[700 + n]);
            fresh.update (input[700 + n]);
        }

        const double m = window - 1;
        for (int degree = 0; degree <= PolyFit::maxDegree; ++degree)
            for (double x : { 0.0, m / 2.0, m, m + 20.0 })
            {
                CAPTURE (window, degree, x);
                CHECK (identical (reused.evaluate (x, degree), fresh.evaluate (x, degree)));
            }
    }
}

TEST_CASE ("PolyFit limits the degree to what a short window carries", "[dsp][polyfit]")
{
    const auto input = whiteNoise (40, 3);

    SECTION ("window of 5 behaves as degree 4 at most")
    {
        PolyFit fit;
        fit.prepare (64);
        fit.configure (5);
        OrthogonalPolynomialSlidingWindow reference (4, 5);

        for (double y : input)
        {
            fit.update (y);
            reference.update (y);
        }

        for (double x : { 0.0, 1.0, 2.5, 4.0, 6.0 })
        {
            CAPTURE (x);
            CHECK (closeTo (fit.evaluate (x, 8), reference.eval (x), 1e-9));
            CHECK (identical (fit.evaluate (x, 8), fit.evaluate (x, 4)));
        }

        // Degree W - 1 interpolates the window.
        for (int k = 0; k < 5; ++k)
            CHECK (closeTo (fit.evaluate (k, 8), input[input.size() - 5 + (size_t) k], 1e-9));

        std::array<double, PolyFit::numCoefficients> coefs {};
        fit.getNormalisedCoefficients (coefs);
        for (size_t i = 5; i < coefs.size(); ++i)
            CHECK (identical (coefs[i], 0.0));

        CHECK (fit.isFinite());
    }

    SECTION ("window of 1 returns the newest sample")
    {
        PolyFit fit;
        fit.prepare (64);
        fit.configure (1);
        for (double y : input)
            fit.update (y);

        // A running sum, so equal only to rounding.
        CHECK (closeTo (fit.evaluate (0.0, 8), input.back(), 1e-12));
        CHECK (closeTo (fit.evaluate (12.0, 8), input.back(), 1e-12));
    }

    SECTION ("configure clamps to the prepared maximum")
    {
        PolyFit fit;
        fit.prepare (64);
        fit.configure (1000);
        CHECK (fit.getWindowSamples() == 64);
        fit.configure (0);
        CHECK (fit.getWindowSamples() == 1);
    }
}

TEST_CASE ("PolyFit reports non-finite state and recovers on reset", "[dsp][polyfit]")
{
    PolyFit fit;
    fit.prepare (48);
    CHECK (fit.isFinite());

    for (double y : { 0.1, 0.2, std::numeric_limits<double>::quiet_NaN(), 0.3 })
        fit.update (y);
    CHECK_FALSE (fit.isFinite());

    // The NaN leaves the window but not the recursive state.
    for (int n = 0; n < 100; ++n)
        fit.update (0.5);
    CHECK_FALSE (fit.isFinite());

    fit.reset();
    CHECK (fit.isFinite());
    for (int n = 0; n < 100; ++n)
        fit.update (0.5);
    CHECK (closeTo (fit.evaluate (47.0, 3), 0.5, 1e-9));

    fit.update (std::numeric_limits<double>::infinity());
    CHECK_FALSE (fit.isFinite());
    fit.configure (24);
    CHECK (fit.isFinite());
}

TEST_CASE ("PolyFit does not allocate after prepare", "[dsp][polyfit]")
{
    {
        // The counter itself works. The vector's data goes into a volatile,
        // or Clang may leave out the unused allocation altogether.
        AllocationCounter counter;
        std::vector<double> v (16);
        double* volatile kept = v.data();
        (void) kept;
        REQUIRE (counter.count() == 1);
    }

    const auto input = whiteNoise (2000, 5);

    PolyFit fit;
    fit.prepare (2400);

    std::array<double, PolyFit::numCoefficients> coefs {};
    double sink = 0.0;
    bool finite = true;

    AllocationCounter counter;

    for (int window : { 480, 2400, 9, 96 })
    {
        fit.configure (window);

        for (double y : input)
        {
            fit.update (y);
            sink += fit.evaluate (window - 1 + 3.5, 8) + fit.evaluate (0.0, 2);
        }

        fit.getNormalisedCoefficients (coefs);
        finite = finite && fit.isFinite();
        fit.reset();
    }

    const int allocations = counter.count();

    CHECK (allocations == 0);
    CHECK (finite);
    CHECK (std::isfinite (sink));
}

/*  Reported, not asserted. Hidden from the normal run; print the table with

        ./build/Tests "[survey]"

    Full-scale white noise into the fit. At each checkpoint the window is also
    fitted with a direct least-squares solve, and the table shows the largest
    difference inside the window for degrees 2, 3, 4, 6 and 8, plus the
    relative difference of the degree-8 fit half a window beyond the newest
    sample. "after" counts updates since configure(), in window lengths.
    The results are summarised in docs/architecture.md. */
TEST_CASE ("PolyFit numerical survey against a direct solve", "[.survey]")
{
    struct Case
    {
        double sampleRate;
        double windowMs;
    };

    const std::array<int, 5> degrees { 2, 3, 4, 6, 8 };

    for (auto [sampleRate, windowMs] : { Case { 48000.0, 0.5 }, Case { 48000.0, 2.0 }, Case { 48000.0, 50.0 }, Case { 96000.0, 50.0 }, Case { 192000.0, 50.0 } })
    {
        const int window = (int) std::lround (sampleRate * windowMs / 1000.0);
        const double m = window - 1;

        std::printf ("\n%.0f Hz, %.1f ms window (%d samples)\n", sampleRate, windowMs, window);
        std::printf ("%12s %9s |", "after", "seconds");
        for (int degree : degrees)
            std::printf ("  degree %d", degree);
        std::printf (" | deg 8 beyond\n");

        PolyFit fit;
        fit.prepare (window);

        std::mt19937 rng (1234);
        std::uniform_real_distribution<double> dist (-1.0, 1.0);
        std::vector<double> ring ((size_t) window, 0.0);
        std::vector<double> ordered ((size_t) window);
        size_t written = 0;

        for (int windows : { 1, 2, 4, 8, 16, 32, 64, 128, 256, 1024, 4096 })
        {
            const auto target = (size_t) windows * (size_t) window;

            if ((double) target > 60.0 * sampleRate)
                break;

            for (; written < target; ++written)
            {
                const double y = dist (rng);
                fit.update (y);
                ring[written % (size_t) window] = y;
            }

            for (size_t k = 0; k < (size_t) window; ++k)
                ordered[k] = ring[(written + k) % (size_t) window];

            std::printf ("%4d windows %9.4f |", windows, (double) written / sampleRate);

            for (int degree : degrees)
            {
                const DirectFit direct (ordered, degree);

                double inWindow = 0.0;
                for (int step = 0; step <= 64; ++step)
                {
                    const double x = m * step / 64.0;
                    inWindow = std::max (inWindow, std::abs (fit.evaluate (x, degree) - direct.evaluate (x)));
                }

                std::printf (" %9.1e", inWindow);

                if (degree == PolyFit::maxDegree)
                {
                    const double xBeyond = m + 0.5 * window;
                    const double reference = direct.evaluate (xBeyond);
                    std::printf (" | %12.1e", std::abs (fit.evaluate (xBeyond, degree) - reference) / std::abs (reference));
                }
            }

            std::printf ("\n");
        }
    }

    std::fflush (stdout);
    SUCCEED();
}
