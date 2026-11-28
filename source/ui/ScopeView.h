/*  Wave Rider — the scope: input and fit around the newest sample
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "../dsp/ScopeSnapshot.h"
#include <juce_gui_basics/juce_gui_basics.h>

class PluginProcessor;

namespace ui
{
    /*  Draws the input of the first channel around the fit: the polynomial
        over its window and extended to each active slot's read position, and
        per slot a marker for the read position and one for the inject
        position. The fit's newest sample is in the middle; to the right is
        the input that came after it, so a positive inject offset shows which
        input sample its value lands on.

        Fetches the newest snapshot from the processor at the chosen rate;
        while frozen it keeps drawing the last one. The time axis widens at
        once to show every marker and narrows over a fraction of a second, so
        moving positions do not make it jump.
    */
    class ScopeView : public juce::Component,
                      private juce::Timer
    {
    public:
        explicit ScopeView (PluginProcessor& processor);
        ~ScopeView() override;

        void setFrozen (bool shouldFreeze) noexcept { frozen = shouldFreeze; }
        bool isFrozen() const noexcept { return frozen; }

        void setRateHz (int hz);
        int getRateHz() const noexcept { return rateHz; }

        /** Fetches a new snapshot if there is one and not frozen. Returns true
            if one was fetched. Called by the timer; public for the tests. */
        bool update();

        /** The snapshot being drawn, or nullptr before the first one. */
        const ScopeSnapshot* getSnapshot() const noexcept { return shown; }

        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override;
        void updateView (const ScopeSnapshot& snapshot);

        PluginProcessor& processor;
        const ScopeSnapshot* shown = nullptr;
        bool frozen = false;
        int rateHz = 0;

        // The view in samples on either side of the fit's newest sample.
        double viewHalf = 0.0;
        double viewPeak = 0.1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeView)
    };
}
