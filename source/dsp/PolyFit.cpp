/*  Wave Rider — sliding-window least-squares polynomial fit
    Copyright (C) 2026 Hedde Bosman

    Derived from OrthogonalPolynomialSlidingWindow in FFAL, the Fast Function
    Approximation Library: Copyright (C) 2013 Intelligent Embedded Systems,
    University of Kassel; authors Dr. Thiemo Gruber and Peter Rudolph.
    See tests/reference/ffal/README.md.

    Algorithm:
      E. Fuchs, "Schnelle Quadratmittelapproximation in gleitenden Zeitfenstern
      mit diskreten orthogonalen Polynomen", Ph.D. thesis, Universität Passau, 1999.
    See also:
      E. Fuchs, T. Gruber, J. Nitschke, B. Sick, "Online Segmentation of Time
      Series Based on Polynomial Least-Squares Approximations", IEEE TPAMI 32(12),
      pp. 2232–2245, 2010.

    SPDX-License-Identifier: LGPL-3.0-only
*/

#include "PolyFit.h"

#include <algorithm>
#include <cmath>

void PolyFit::prepare (int maxWindowSamples)
{
    history.assign ((size_t) std::max (1, maxWindowSamples), 0.0);
    configure ((int) history.size());
}

void PolyFit::configure (int newWindowSamples) noexcept
{
    if (history.empty())
        return; // prepare() has not been called

    windowSamples = std::clamp (newWindowSamples, 1, (int) history.size());

    const double m = windowSamples - 1;
    centre = m / 2.0;

    // delta and the squared norms of the basis polynomials. delta[W] is
    // exactly zero, so the norms from degree W upwards are zero as well.
    std::array<double, numCoefficients + 1> norm {};
    delta[0] = m + 1.0;
    norm[0] = delta[0];

    const double windowSquared = (m + 1.0) * (m + 1.0);

    for (int i = 1; i <= numCoefficients; ++i)
    {
        const double iSquared = (double) i * i;
        delta[(size_t) i] = iSquared * (windowSquared - iSquared) / (16.0 * iSquared - 4.0);
        norm[(size_t) i] = norm[(size_t) i - 1] * delta[(size_t) i];
    }

    for (int i = 0; i < numCoefficients; ++i)
        inverseNorm[(size_t) i] = i < windowSamples ? 1.0 / norm[(size_t) i] : 0.0;

    // gamma, zero-padded so the recurrence can read past the last entry of a row.
    std::array<std::array<double, numCoefficients + 3>, numCoefficients> gamma {};
    gamma[0][0] = 1.0;
    gamma[1][0] = 1.0;
    gamma[1][1] = 1.0;

    for (size_t i = 2; i < numCoefficients; ++i)
    {
        for (size_t j = 0; j <= i; ++j)
        {
            gamma[i][j] = gamma[i - 1][j + 1] * delta[j + 1]
                          + gamma[i - 1][j]
                          - gamma[i - 2][j] * delta[i - 1];

            if (j > 0)
                gamma[i][j] += gamma[i - 1][j - 1];
        }
    }

    for (auto& row : updateCoefs)
        row.fill (0.0);

    updateCoefs[0][0] = 1.0;
    updateCoefs[0][1] = -1.0;

    for (size_t i = 1; i < numCoefficients; ++i)
    {
        const auto di = (double) i;
        updateCoefs[i][0] = updateCoefs[i - 1][0] * di / (4.0 * di - 2.0) * (m + di + 1.0);
        updateCoefs[i][1] = updateCoefs[i - 1][1] * -di / (4.0 * di - 2.0) * (m - di + 1.0);

        for (size_t j = 2; j < i + 2; ++j)
            updateCoefs[i][j] = -gamma[i][j - 2];
    }

    reset();
}

void PolyFit::reset() noexcept
{
    alpha.fill (0.0);
    std::fill_n (history.begin(), windowSamples, 0.0);
    writeIndex = 0;
}

void PolyFit::update (double y) noexcept
{
    const double dropped = history[(size_t) writeIndex];

    // In order: row i uses the already updated alpha[0 .. i-1].
    for (size_t i = 0; i < numCoefficients; ++i)
    {
        const auto& c = updateCoefs[i];
        double a = alpha[i] + y * c[0] + dropped * c[1];

        for (size_t j = 0; j < i; ++j)
            a += c[j + 2] * alpha[j];

        alpha[i] = a;
    }

    history[(size_t) writeIndex] = y;

    if (++writeIndex >= windowSamples)
        writeIndex = 0;
}

double PolyFit::evaluate (double x, int degree) const noexcept
{
    const int d = std::clamp (degree, 0, std::clamp (windowSamples - 1, 0, maxDegree));
    const double xc = x - centre;

    // Clenshaw summation over the basis recurrence.
    double q1 = 0.0, q2 = 0.0;

    for (int i = d; i >= 0; --i)
    {
        const auto k = (size_t) i;
        const double q0 = alpha[k] * inverseNorm[k] + xc * q1 - delta[k + 1] * q2;
        q2 = q1;
        q1 = q0;
    }

    return q1;
}

double PolyFit::noisePower (double x, int degree) const noexcept
{
    const int d = std::clamp (degree, 0, std::clamp (windowSamples - 1, 0, maxDegree));
    const double xc = x - centre;

    // The basis by its recurrence, p[0] = 1 and p[1] = xc.
    double previous = 1.0;
    double current = xc;
    double sum = inverseNorm[0];

    for (int i = 1; i <= d; ++i)
    {
        const auto k = (size_t) i;
        sum += current * current * inverseNorm[k];

        const double next = xc * current - delta[k] * previous;
        previous = current;
        current = next;
    }

    return sum;
}

void PolyFit::getNormalisedCoefficients (std::span<double, numCoefficients> destination) const noexcept
{
    for (size_t i = 0; i < numCoefficients; ++i)
        destination[i] = (int) i < windowSamples ? alpha[i] * inverseNorm[i] : 0.0;
}

double PolyFit::evaluateNormalised (std::span<const double, numCoefficients> coefficients,
    int windowSamples,
    double x,
    int degree) noexcept
{
    const int w = std::max (1, windowSamples);
    const int d = std::clamp (degree, 0, std::clamp (w - 1, 0, maxDegree));
    const double windowSquared = (double) w * (double) w;
    const double xc = x - (w - 1) / 2.0;

    // delta[i] for i >= 1, as in configure().
    const auto deltaAt = [windowSquared] (int i) {
        const double iSquared = (double) i * i;
        return iSquared * (windowSquared - iSquared) / (16.0 * iSquared - 4.0);
    };

    double q1 = 0.0, q2 = 0.0;

    for (int i = d; i >= 0; --i)
    {
        const double q0 = coefficients[(size_t) i] + xc * q1 - deltaAt (i + 1) * q2;
        q2 = q1;
        q1 = q0;
    }

    return q1;
}

void PolyFit::orthonormalBasis (int windowSamples, double x, std::span<double, numCoefficients> destination) noexcept
{
    const int w = std::max (1, windowSamples);
    const double windowSquared = (double) w * (double) w;
    const double xc = x - (w - 1) / 2.0;

    const auto deltaAt = [windowSquared] (int i) {
        const double iSquared = (double) i * i;
        return iSquared * (windowSquared - iSquared) / (16.0 * iSquared - 4.0);
    };

    // As in configure(): p[0] = 1, p[1] = xc, p[i] = xc p[i-1] - delta[i-1] p[i-2],
    // and |p[i]|² = |p[i-1]|² delta[i] with |p[0]|² = W.
    double older = 0.0, current = 1.0, norm = w;
    destination[0] = 1.0 / std::sqrt (norm);

    for (int i = 1; i < numCoefficients; ++i)
    {
        if (i >= w)
        {
            destination[(size_t) i] = 0.0;
            continue;
        }

        const double next = i == 1 ? xc : xc * current - deltaAt (i - 1) * older;
        older = current;
        current = next;
        norm *= deltaAt (i);
        destination[(size_t) i] = current / std::sqrt (norm);
    }
}

bool PolyFit::isFinite() const noexcept
{
    // A non-finite sample reaches alpha[0] in the same update and stays there.
    // Degrees the window cannot carry are never read, so they are not checked.
    const auto used = (size_t) std::clamp (windowSamples, 1, numCoefficients);
    return std::all_of (alpha.begin(), alpha.begin() + (std::ptrdiff_t) used, [] (double a) { return std::isfinite (a); });
}
