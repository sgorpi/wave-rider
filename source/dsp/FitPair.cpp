/*  Wave Rider — per-channel fit with click-free window-size changes
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "FitPair.h"

#include <algorithm>
#include <cmath>

//==============================================================================
void RefreshingFit::prepare (int maxWindowSamples)
{
    for (auto& fit : fits)
        fit.prepare (maxWindowSamples);

    configure (fits[0].getMaxWindowSamples());
}

void RefreshingFit::configure (int newWindowSamples) noexcept
{
    for (auto& fit : fits)
        fit.configure (newWindowSamples);

    windowSamples = fits[0].getWindowSamples();
    newest = windowSamples - 1;
    samplesUntilSwap = windowSamples;
    active = 0;
}

void RefreshingFit::update (double y) noexcept
{
    fits[0].update (y);
    fits[1].update (y);

    if (--samplesUntilSwap > 0)
        return;

    samplesUntilSwap = windowSamples;

    if (! refreshEnabled)
        return;

    // The other fit has seen at least W samples since it was cleared. Read
    // that one from now on and start this one afresh.
    fits[(size_t) active].reset();
    active = 1 - active;
}

//==============================================================================
void FitPair::prepare (double sampleRate, int maxWindowSamples)
{
    maxWindow = std::max (1, maxWindowSamples);
    fadeSamples = std::max (1, (int) std::lround (crossfadeSeconds * sampleRate));

    for (auto& fit : fits)
        fit.prepare (maxWindow);

    targetWindow = maxWindow;
    reset();
}

void FitPair::setWindow (int windowSamples) noexcept
{
    targetWindow = std::clamp (windowSamples, 1, maxWindow);
}

void FitPair::reset() noexcept
{
    active = 0;
    state = State::steady;
    remaining = 0;
    shadowAmount = 0.0;
    fits[0].configure (targetWindow);
}

void FitPair::setRefreshEnabled (bool shouldRefresh) noexcept
{
    for (auto& fit : fits)
        fit.setRefreshEnabled (shouldRefresh);
}

void FitPair::push (double y) noexcept
{
    auto& current = fits[(size_t) active];
    auto& shadow = fits[(size_t) (1 - active)];

    if (state == State::steady)
    {
        current.update (y);

        if (targetWindow != current.getWindowSamples())
        {
            // Warm-up starts with the next sample.
            shadow.configure (targetWindow);
            remaining = shadow.getWindowSamples();
            state = State::warming;
        }

        return;
    }

    current.update (y);
    shadow.update (y);
    --remaining;

    if (state == State::warming)
    {
        if (remaining <= 0)
        {
            state = State::fading;
            remaining = fadeSamples;
            shadowAmount = 0.0;
        }

        return;
    }

    if (remaining <= 0)
    {
        active = 1 - active;
        state = State::steady;
        shadowAmount = 0.0;
        return;
    }

    shadowAmount = 1.0 - (double) remaining / (double) fadeSamples;
}
