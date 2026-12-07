/*  Wave Rider — the wet path's magnitude response, for the scope
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "ScopeSnapshot.h"

#include <array>
#include <complex>

/*  The magnitude response of the wet path at one moment, from the settings
    and the slots' current positions, without audio. Everything in it is
    linear: the pre-filter, each slot's fit as a FIR filter at its position
    times its gain, its inject delay, the sum, then Peak cut. The Ceiling,
    the shapers and the dry signal are left out.

    A slot reading at x = W - 1 + p is the filter h (j) = Σ_k φ_k (x) φ_k (j)
    over the window samples j (PolyFit::orthonormalBasis). Its response is
    Σ_k φ_k (x) B_k (f), with B_k the spectrum of basis polynomial k over
    the window. B_k depends only on the window, so prepare() computes it once
    per window, in O(9 W F); compute() is then O(9 F) per slot.

    The two filters are TPT state-variable filters, which are the bilinear
    transform of their analog shape with the frequency pre-warped, so their
    response is exact.

    For the editor (message thread). Fixed-size arrays: nothing allocates.
*/
class WetResponse
{
  public:
    static constexpr int numPoints = 256;
    static constexpr double lowestHz = 20.0;
    static constexpr double highestHz = 20000.0;
    static constexpr int numSlots = ScopeMoment::numSlots;

    /** A floor for silence, so the curves stay finite. */
    static constexpr float floorDb = -200.0f;

    /** Sets the frequency grid (log, lowestHz to highestHz, below 0.49 of
        the sample rate) and computes the basis spectra for a window. Does
        nothing if both are as they were. */
    void prepare (double sampleRate, int windowSamples) noexcept;

    int getWindowSamples() const noexcept { return window; }
    double getSampleRate() const noexcept { return sampleRate; }

    /** The curves for one moment, with the window of the last prepare(). */
    void compute (const ScopeMoment& moment) noexcept;

    double getFrequencyHz (int point) const noexcept { return frequencyHz[(size_t) point]; }

    /** The sum of the active slots, in dB, through the pre-filter and Peak cut. */
    float getSumDb (int point) const noexcept { return sumDb[(size_t) point]; }

    /** One slot's own curve, in dB, through the same filters. Only for slots
        that are on; see isSlotShown(). */
    float getSlotDb (int slot, int point) const noexcept { return slotDb[(size_t) slot][(size_t) point]; }
    bool isSlotShown (int slot) const noexcept { return slotShown[(size_t) slot]; }
    bool hasCurves() const noexcept { return anyShown; }

    /** The highest point of every curve shown, in dB. */
    float getHighestDb() const noexcept { return highestDb; }

    /** A slot's fit at `positionSamples` from the newest sample, as a filter,
        at a point of the grid. */
    std::complex<double> slotResponse (int point, double positionSamples, int degree) const noexcept;

    /** The pre-filter (12 dB/oct low-pass, Q 1/√2) blended with its input,
        at a frequency in cycles per sample. */
    static std::complex<double> preFilterResponse (double frequency, double cutoff, double amount) noexcept;

    /** Peak cut's bell at a frequency in cycles per sample. 1 at 0 dB. */
    static std::complex<double> peakCutResponse (double frequency, double centre, double q, double cutDb) noexcept;

  private:
    using Row = std::array<double, numPoints>;
    using DbRow = std::array<float, numPoints>;

    double sampleRate = 0.0;
    int window = 0;

    Row frequencyHz {};
    Row cyclesPerSample {};

    // B_k, the spectra of the basis polynomials, real and imaginary parts.
    std::array<Row, PolyFit::numCoefficients> basisRe {}, basisIm {};

    DbRow sumDb {};
    std::array<DbRow, numSlots> slotDb {};
    std::array<bool, numSlots> slotShown {};
    bool anyShown = false;
    float highestDb = floorDb;
};
