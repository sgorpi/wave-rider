/*  Wave Rider — Peak comp: a bell cut at the fit's resonance peak
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PeakComp.h"

#include <algorithm>
#include <cmath>

void PeakComp::prepare (double sampleRate)
{
    cutDb.reset (sampleRate, smoothingSeconds);
    snapToTarget();
}

void PeakComp::setTarget (float newCutDb) noexcept
{
    cutDb.setTargetValue (juce::jmin (0.0f, newCutDb));
}

void PeakComp::snapToTarget() noexcept
{
    cutDb.setCurrentAndTargetValue (cutDb.getTargetValue());
    countdown = 0;

    for (auto& s : state)
        s.fill (0.0);
}

void PeakComp::advance (const FitPair& fit, int degreeFrom, int degreeTo, double degreeMix) noexcept
{
    const auto& to = shapes[(size_t) juce::jlimit (0, PolyFit::maxDegree, degreeTo)];
    const auto& from = shapes[(size_t) juce::jlimit (0, PolyFit::maxDegree, degreeFrom)];
    const bool mixing = degreeMix < 1.0 && degreeFrom != degreeTo;

    bool changed = false;

    if (--countdown <= 0)
    {
        countdown = updateInterval;

        // log f for one degree, through the window crossfade.
        const auto logFrequency = [&fit] (const Shape& shape) {
            return fit.crossfaded ([&shape] (const RefreshingFit& f) {
                return std::log (shape.cyclesPerWindow / (double) f.getWindowSamples());
            });
        };

        double logF = logFrequency (to);
        double logQ = std::log (to.q);

        if (mixing)
        {
            const double fromF = logFrequency (from);
            const double fromQ = std::log (from.q);
            logF = fromF + degreeMix * (logF - fromF);
            logQ = fromQ + degreeMix * (logQ - fromQ);
        }

        frequency = std::min (std::exp (logF), maxFrequency);
        q = std::exp (logQ);
        g = std::tan (juce::MathConstants<double>::pi * frequency);
        changed = true;
    }

    const double depth = mixing ? from.depth + degreeMix * (to.depth - from.depth) : to.depth;
    const double db = (double) cutDb.getNextValue() * depth;

    if (changed || ! juce::exactlyEqual (db, currentDb))
    {
        currentDb = db;
        updateCoefficients();
    }
}

void PeakComp::updateCoefficients() noexcept
{
    // Exactly the input at 0 dB; the filter then runs as the plain band-pass.
    active = currentDb < 0.0;
    const double a = active ? std::pow (10.0, currentDb / 40.0) : 1.0;

    k = 1.0 / (q * a);
    m1 = k * (a * a - 1.0);
    h = 1.0 / (1.0 + g * (g + k));
}
