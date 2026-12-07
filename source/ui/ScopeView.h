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
    class ScopeView;

    /*  The one reader of the processor's scope snapshots. It fetches at the
        chosen rate and hands each snapshot to every view: the exchange has a
        single reader, so the strip and the large view share one feed. While
        frozen it keeps the last snapshot.
    */
    class ScopeFeed : private juce::Timer
    {
    public:
        explicit ScopeFeed (PluginProcessor& processor);
        ~ScopeFeed() override;

        void setFrozen (bool shouldFreeze);
        bool isFrozen() const noexcept { return frozen; }

        void setRateHz (int hz);
        int getRateHz() const noexcept { return rateHz; }

        /** Fetches a new snapshot if there is one and not frozen, and passes
            it to the views. Returns true if one was fetched. Called by the
            timer; public for the tests. */
        bool update();

        /** The snapshot being drawn, or nullptr before the first one. */
        const ScopeSnapshot* getSnapshot() const noexcept { return shown; }

    private:
        friend class ScopeView;

        void timerCallback() override;

        PluginProcessor& processor;
        const ScopeSnapshot* shown = nullptr;
        bool frozen = false;
        int rateHz = 0;
        std::vector<ScopeView*> views;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeFeed)
    };

    /*  Draws the input of the first channel around the fit: the polynomial
        over its window and extended to each active slot's read position, and
        per slot a marker for the read position and one for the inject
        position. The fit's newest sample is in the middle; to the right is
        the input that came after it, so a positive inject offset shows which
        input sample its value lands on.

        Draws what its feed fetched. The time axis widens at once to show
        every marker and narrows over a fraction of a second, so moving
        positions do not make it jump.
    */
    class ScopeView : public juce::Component
    {
    public:
        explicit ScopeView (ScopeFeed& feed);
        ~ScopeView() override;

        ScopeFeed& getFeed() noexcept { return feed; }

        // The feed's, for convenience.
        void setFrozen (bool shouldFreeze) { feed.setFrozen (shouldFreeze); }
        bool isFrozen() const noexcept { return feed.isFrozen(); }
        void setRateHz (int hz) { feed.setRateHz (hz); }
        int getRateHz() const noexcept { return feed.getRateHz(); }
        bool update() { return feed.update(); }
        const ScopeSnapshot* getSnapshot() const noexcept { return feed.getSnapshot(); }

        /** Keeps the top right corner free of labels, for controls laid over it. */
        void setTopRightInset (int width) { topRightInset = width; }

        /** Leaves out the names of the regions (window, after the fit,
            lookback), for a view too small to hold them. */
        void setRegionNamesShown (bool shouldShow) { regionNamesShown = shouldShow; }

        void paint (juce::Graphics&) override;

    private:
        friend class ScopeFeed;

        void updateView (const ScopeSnapshot& snapshot);

        ScopeFeed& feed;
        int topRightInset = 0;
        bool regionNamesShown = true;

        // The view in samples on either side of the fit's newest sample.
        double viewHalf = 0.0;
        double viewPeak = 0.1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeView)
    };
}
