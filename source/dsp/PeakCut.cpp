/*  Wave Rider — Peak cut: a bell cut at the fit's resonance peak
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PeakCut.h"

#include <algorithm>
#include <cmath>

void PeakCut::prepare (double sampleRate)
{
    cutDb.reset (sampleRate, smoothingSeconds);
    snapToTarget();
}

void PeakCut::setTarget (float newCutDb) noexcept
{
    cutDb.setTargetValue (juce::jmin (0.0f, newCutDb));
}

void PeakCut::snapToTarget() noexcept
{
    cutDb.setCurrentAndTargetValue (cutDb.getTargetValue());
    countdown = 0;

    for (auto& s : state)
        s.fill (0.0);
}

void PeakCut::advance (const FitPair& fit, const DegreeMix& degree) noexcept
{
    const auto shapeOf = [] (int d) -> const Shape& {
        return shapes[(size_t) juce::jlimit (0, PolyFit::maxDegree, d)];
    };

    bool changed = false;

    if (--countdown <= 0)
    {
        countdown = updateInterval;

        // log f for one degree, through the window crossfade.
        const double logF = degree.blend ([&fit, &shapeOf] (int d) {
            const auto& shape = shapeOf (d);
            return fit.crossfaded ([&shape] (const RefreshingFit& f) {
                return std::log (shape.cyclesPerWindow / (double) f.getWindowSamples());
            });
        });

        const double logQ = degree.blend ([&shapeOf] (int d) { return std::log (shapeOf (d).q); });

        frequency = std::min (std::exp (logF), maxFrequency);
        q = std::exp (logQ);
        g = std::tan (juce::MathConstants<double>::pi * frequency);
        changed = true;
    }

    const double depth = degree.blend ([&shapeOf] (int d) { return shapeOf (d).depth; });
    const double db = (double) cutDb.getNextValue() * depth;

    if (changed || ! juce::exactlyEqual (db, currentDb))
    {
        currentDb = db;
        updateCoefficients();
    }
}

void PeakCut::updateCoefficients() noexcept
{
    // Exactly the input at 0 dB; the filter then runs as the plain band-pass.
    active = currentDb < 0.0;
    const double a = active ? std::pow (10.0, currentDb / 40.0) : 1.0;

    k = 1.0 / (q * a);
    m1 = k * (a * a - 1.0);
    h = 1.0 / (1.0 + g * (g + k));
}
