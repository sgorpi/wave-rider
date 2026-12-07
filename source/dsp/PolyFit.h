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

#pragma once

#include <array>
#include <span>
#include <vector>

/*  Sliding-window least-squares polynomial fit for the audio thread.

    Same recurrences as FFAL's OrthogonalPolynomialSlidingWindow
    (tests/reference/ffal/, the reference in tests), with these differences:

    - prepare() is the only place that allocates.
    - The window size can be changed with configure() without allocating.
    - The update always runs at maxDegree. The basis is orthogonal, so the
      fit of a lower degree is the same coefficients cut short; evaluate()
      takes the degree as an argument.
    - A window of W samples carries at most degree W - 1. evaluate() limits
      the degree to that, so windows shorter than maxDegree + 1 are allowed.

    See docs/architecture.md, "The fit engine".
*/
class PolyFit
{
public:
    static constexpr int maxDegree = 8;
    static constexpr int numCoefficients = maxDegree + 1;

    /** Allocates the sample history. Call from prepareToPlay, then configure(). */
    void prepare (int maxWindowSamples);

    /** Sets the window size (clamped to 1 .. the prepared maximum) and clears
        the state. O(maxDegree²), no allocation. */
    void configure (int windowSamples) noexcept;

    /** Clears the fit and the history; keeps the window size. */
    void reset() noexcept;

    /** Pushes one sample into the window and drops the oldest one. */
    void update (double y) noexcept;

    /** Value of the fitted polynomial of the given degree (0 .. maxDegree).
        x is in window coordinates: 0 is the oldest sample, W - 1 the newest.
        Any real x is allowed; outside 0 .. W - 1 it extrapolates. */
    double evaluate (double x, int degree) const noexcept;

    /** Noise power gain of evaluate() at x: the output power for white
        input of unit power. evaluate() is a linear filter over the window,
        and with orthonormal basis polynomials φ_k its squared norm is
        Σ φ_k(x)². Depends only on the window, the degree and x, not on the
        samples. O(degree). */
    double noisePower (double x, int degree) const noexcept;

    /** Coefficients of the orthogonal basis polynomials (alpha / qnorm in
        FFAL's terms), zero for degrees the window cannot carry. */
    void getNormalisedCoefficients (std::span<double, numCoefficients> destination) const noexcept;

    /** The same value as evaluate(), from coefficients that came out of
        getNormalisedCoefficients() for a window of `windowSamples`. Rebuilds
        the basis each call, so it is for the scope, not the audio path. */
    static double evaluateNormalised (std::span<const double, numCoefficients> coefficients,
        int windowSamples,
        double x,
        int degree) noexcept;

    /** The orthonormal basis polynomials of a window of `windowSamples` at
        x (window coordinates, as in evaluate()): φ_k = p_k / |p_k|. The fit
        of degree d at x is the filter h (j) = Σ_{k ≤ d} φ_k (x) φ_k (j) over
        the window samples j. Zero for degrees the window cannot carry.
        For the editor's response view, not the audio path. */
    static void orthonormalBasis (int windowSamples, double x, std::span<double, numCoefficients> destination) noexcept;

    /** False once a NaN or infinity has entered the fit. The state does not
        recover by itself; call reset() or configure(). */
    bool isFinite() const noexcept;

    int getWindowSamples() const noexcept { return windowSamples; }
    int getMaxWindowSamples() const noexcept { return (int) history.size(); }

private:
    // Recurrence p[i+1](x) = x p[i](x) - delta[i] p[i-1](x) of the basis.
    std::array<double, numCoefficients + 1> delta {};
    // 1 / |p[i]|², or 0 where the window is too short for degree i.
    std::array<double, numCoefficients> inverseNorm {};
    // Row i: weight of the new sample, weight of the dropped sample, then the
    // weights of alpha[0 .. i-1].
    std::array<std::array<double, numCoefficients + 1>, numCoefficients> updateCoefs {};
    // Unnormalised projections of the window onto the basis.
    std::array<double, numCoefficients> alpha {};

    std::vector<double> history;
    int windowSamples = 0;
    int writeIndex = 0;
    double centre = 0.0;
};
