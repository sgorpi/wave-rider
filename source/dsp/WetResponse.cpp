/*  Wave Rider — the wet path's magnitude response, for the scope
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "WetResponse.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
    constexpr double pi = std::numbers::pi;

    float toDb (double magnitude) noexcept
    {
        const auto db = 20.0 * std::log10 (magnitude);
        return std::isfinite (db) ? (float) std::max (db, (double) WetResponse::floorDb) : WetResponse::floorDb;
    }

    // s = j Ω of the analog shape at a digital frequency, for a TPT filter
    // tuned to `tuned` (both in cycles per sample).
    double warped (double frequency, double tuned) noexcept
    {
        return std::tan (pi * frequency) / std::tan (pi * tuned);
    }
}

void WetResponse::prepare (double newSampleRate, int windowSamples) noexcept
{
    const int w = std::max (1, windowSamples);

    // Exactly the same rate: nothing to redo.
    if (!(newSampleRate < sampleRate || newSampleRate > sampleRate) && w == window)
        return;

    sampleRate = newSampleRate;
    window = w;

    const double top = std::min (highestHz, 0.49 * sampleRate);
    Row phasorRe {}, phasorIm {}, stepRe {}, stepIm {};

    for (size_t p = 0; p < (size_t) numPoints; ++p)
    {
        frequencyHz[p] = lowestHz * std::pow (top / lowestHz, (double) p / (numPoints - 1));
        cyclesPerSample[p] = frequencyHz[p] / sampleRate;
        phasorRe[p] = 1.0;
        stepRe[p] = std::cos (-2.0 * pi * cyclesPerSample[p]);
        stepIm[p] = std::sin (-2.0 * pi * cyclesPerSample[p]);
    }

    for (auto* rows : { &basisRe, &basisIm })
        for (auto& row : *rows)
            row.fill (0.0);

    // B_k (f) = Σ_m φ_k (W - 1 - m) e^(-j 2π f m), m the delay from the newest
    // sample. The phasor e^(-j 2π f m) turns one step per sample.
    const auto degrees = (size_t) std::min (w, PolyFit::numCoefficients);
    std::array<double, PolyFit::numCoefficients> phi {};

    for (int m = 0; m < w; ++m)
    {
        PolyFit::orthonormalBasis (w, (double) (w - 1 - m), phi);

        for (size_t k = 0; k < degrees; ++k)
        {
            const double value = phi[k];
            auto& re = basisRe[k];
            auto& im = basisIm[k];

            for (size_t p = 0; p < (size_t) numPoints; ++p)
            {
                re[p] += value * phasorRe[p];
                im[p] += value * phasorIm[p];
            }
        }

        for (size_t p = 0; p < (size_t) numPoints; ++p)
        {
            const double re = phasorRe[p] * stepRe[p] - phasorIm[p] * stepIm[p];
            phasorIm[p] = phasorRe[p] * stepIm[p] + phasorIm[p] * stepRe[p];
            phasorRe[p] = re;
        }
    }
}

std::complex<double> WetResponse::slotResponse (int point, double positionSamples, int degree) const noexcept
{
    std::array<double, PolyFit::numCoefficients> phi {};
    PolyFit::orthonormalBasis (window, (window - 1) + positionSamples, phi);

    const auto d = (size_t) std::clamp (degree, 0, std::clamp (window - 1, 0, PolyFit::maxDegree));
    std::complex<double> sum;

    for (size_t k = 0; k <= d; ++k)
        sum += phi[k] * std::complex<double> (basisRe[k][(size_t) point], basisIm[k][(size_t) point]);

    return sum;
}

std::complex<double> WetResponse::preFilterResponse (double frequency, double cutoff, double amount) noexcept
{
    if (amount <= 0.0)
        return 1.0;

    // 1 / (s² + √2 s + 1)
    const double omega = warped (frequency, cutoff);
    const auto lowpass = 1.0 / std::complex<double> (1.0 - omega * omega, std::numbers::sqrt2 * omega);
    return 1.0 + amount * (lowpass - 1.0);
}

std::complex<double> WetResponse::peakCutResponse (double frequency, double centre, double q, double cutDb) noexcept
{
    if (cutDb >= 0.0)
        return 1.0;

    // (s² + s A / Q + 1) / (s² + s / (A Q) + 1), A = 10^(cut / 40)
    const double a = std::pow (10.0, cutDb / 40.0);
    const double omega = warped (frequency, centre);
    const double real = 1.0 - omega * omega;
    return std::complex<double> (real, omega * a / q) / std::complex<double> (real, omega / (a * q));
}

void WetResponse::compute (const ScopeMoment& moment) noexcept
{
    anyShown = false;
    highestDb = floorDb;

    std::array<std::array<double, PolyFit::numCoefficients>, numSlots> phi {};
    const auto d = (size_t) std::clamp (moment.degree, 0, std::clamp (window - 1, 0, PolyFit::maxDegree));

    for (size_t n = 0; n < (size_t) numSlots; ++n)
    {
        const auto& slot = moment.slots[n];
        slotShown[n] = slot.on && std::isfinite (slot.positionSamples) && std::isfinite (slot.gain);

        if (slotShown[n])
        {
            PolyFit::orthonormalBasis (window, (window - 1) + slot.positionSamples, phi[n]);
            anyShown = true;
        }
    }

    const double cutoff = moment.preFilterHz / sampleRate;

    for (size_t p = 0; p < (size_t) numPoints; ++p)
    {
        const double f = cyclesPerSample[p];
        const auto filters = preFilterResponse (f, cutoff, moment.preFilterAmount)
                             * peakCutResponse (f, moment.peakCutFrequency, moment.peakCutQ, moment.peakCutDb);
        std::complex<double> sum;

        for (size_t n = 0; n < (size_t) numSlots; ++n)
        {
            if (!slotShown[n])
                continue;

            std::complex<double> slot;

            for (size_t k = 0; k <= d; ++k)
                slot += phi[n][k] * std::complex<double> (basisRe[k][p], basisIm[k][p]);

            slot *= moment.slots[n].gain;
            slotDb[n][p] = toDb (std::abs (filters * slot));
            highestDb = std::max (highestDb, slotDb[n][p]);

            sum += slot * std::polar (1.0, -2.0 * pi * f * moment.slots[n].injectSamples);
        }

        sumDb[p] = toDb (std::abs (filters * sum));

        if (anyShown)
            highestDb = std::max (highestDb, sumDb[p]);
    }
}
