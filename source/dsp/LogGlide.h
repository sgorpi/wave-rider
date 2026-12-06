/*  Wave Rider — a smoother with no corners, for frequencies
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <array>
#include <cmath>

/*  Glides a positive value (a frequency) in log terms through two one-pole
    stages: a critically damped smoother. Its path and the slope of its path
    have no corners, also when the target changes once per block.

    A linear ramp (juce::SmoothedValue) starts and stops with a corner. A
    slot far beyond the window turns such a corner in the pre-filter's
    cutoff into a click: a high-degree fit there boosts high frequencies by
    tens of dB. See docs/architecture.md, "Pre-filter".
*/
class LogGlide
{
public:
    /** `settleSeconds` is the time to within 1 % of a step (10.05 time constants). */
    void reset (double sampleRate, double settleSeconds) noexcept
    {
        const double tau = settleSeconds / 10.05 * sampleRate;
        coefficient = 1.0 - std::exp (-1.0 / tau);
    }

    void setTargetValue (double value) noexcept { target = std::log (value); }
    double getTargetValue() const noexcept { return std::exp (target); }

    void setCurrentAndTargetValue (double value) noexcept
    {
        setTargetValue (value);
        stages.fill (target);
        current = value;
    }

    bool isSmoothing() const noexcept { return smoothing; }

    double getNextValue() noexcept
    {
        smoothing = false;

        for (const auto stage : stages)
            smoothing = smoothing || std::abs (stage - target) > tolerance;

        if (! smoothing)
        {
            stages.fill (target);
            current = std::exp (target);
            return current;
        }

        double in = target;

        for (auto& stage : stages)
        {
            stage += coefficient * (in - stage);
            in = stage;
        }

        current = std::exp (in);
        return current;
    }

    double getCurrentValue() const noexcept { return current; }

private:
    static constexpr double tolerance = 1.0e-7; // in log terms: far below a cent

    double coefficient = 1.0;
    double target = 0.0;
    std::array<double, 4> stages {};
    double current = 1.0;
    bool smoothing = false;
};
