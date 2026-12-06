/*  Wave Rider — per-channel fit with click-free window-size changes
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "PolyFit.h"

#include <array>

/*  A PolyFit of one window size that stays numerically accurate for as long
    as it runs.

    The recursive update of PolyFit loses accuracy with every window length
    it has been running (docs/architecture.md, "Numerical accuracy of the
    recursive update"). Two fits therefore run side by side, half a lifetime
    apart: each is cleared every 2 W samples and is read only while its age
    is between W and 2 W samples, when it holds a full window and has had
    little time to drift. The hand-over is not crossfaded; both fits describe
    the same window and agree far below audibility.

    Straight after configure() the fit that is read is younger than W. It is
    still exact: it is the fit of a window whose older part is silence.
*/
class RefreshingFit
{
public:
    void prepare (int maxWindowSamples);

    /** Sets the window size and clears both fits. No allocation. */
    void configure (int windowSamples) noexcept;

    void update (double y) noexcept;

    /** `position` is relative to the newest sample: 0 is the newest sample,
        negative is inside the window (down to -(W - 1)), positive extrapolates. */
    double evaluate (double position, int degree) const noexcept
    {
        return fits[(size_t) active].evaluate (newest + position, degree);
    }

    /** PolyFit::noisePower at a position relative to the newest sample. */
    double noisePower (double position, int degree) const noexcept
    {
        return fits[(size_t) active].noisePower (newest + position, degree);
    }

    int getWindowSamples() const noexcept { return windowSamples; }
    bool isFinite() const noexcept { return fits[0].isFinite() && fits[1].isFinite(); }
    const PolyFit& getActiveFit() const noexcept { return fits[(size_t) active]; }

    /** For measurements only: with the refresh off, one fit runs forever. */
    void setRefreshEnabled (bool shouldRefresh) noexcept { refreshEnabled = shouldRefresh; }

private:
    std::array<PolyFit, 2> fits;
    int windowSamples = 1;
    int samplesUntilSwap = 1;
    int active = 0;
    double newest = 0.0; // W - 1, the window coordinate of the newest sample
    bool refreshEnabled = true;
};

/*  The fit of one channel, with a click-free change of window size.

    A window change configures the shadow fit for the new size and feeds it
    alongside the active one. After W_new samples it holds a full window;
    the two are then crossfaded and swap roles. A new target that arrives
    during a transition is picked up when the transition has finished.

    See docs/architecture.md, "Changing the window, and numerical drift".
*/
class FitPair
{
public:
    static constexpr double crossfadeSeconds = 0.01;

    /** The only place that allocates. Leaves the pair at the maximum window. */
    void prepare (double sampleRate, int maxWindowSamples);

    /** Sets the window size to move to. Takes effect on the next push(). */
    void setWindow (int windowSamples) noexcept;

    /** Clears everything and starts at the target window with no transition. */
    void reset() noexcept;

    /** Feeds one input sample. */
    void push (double y) noexcept;

    /** Value of the fit at `position` samples from the newest input sample,
        for the given polynomial degree. During a window change this is the
        crossfade of the old and the new fit, each at the same distance from
        the newest sample. */
    double evaluate (double position, int degree) const noexcept
    {
        const double a = fits[(size_t) active].evaluate (position, degree);

        if (state != State::fading)
            return a;

        return a + shadowAmount * (fits[(size_t) (1 - active)].evaluate (position, degree) - a);
    }

    /** `fn (const RefreshingFit&)` for the fit being read. During a window
        change, the results for the old and the new fit are crossfaded like
        the value, so a quantity that depends on the window does not jump. */
    template <typename Fn>
    double crossfaded (Fn&& fn) const noexcept
    {
        const double a = fn (fits[(size_t) active]);

        if (state != State::fading)
            return a;

        return a + shadowAmount * (fn (fits[(size_t) (1 - active)]) - a);
    }

    /** Window of the fit that is being read (the old one during a transition). */
    int getWindowSamples() const noexcept { return fits[(size_t) active].getWindowSamples(); }
    int getTargetWindowSamples() const noexcept { return targetWindow; }
    int getMaxWindowSamples() const noexcept { return maxWindow; }
    bool isTransitioning() const noexcept { return state != State::steady; }
    bool isFinite() const noexcept { return fits[0].isFinite() && fits[1].isFinite(); }

    /** The PolyFit currently being read, for the scope. */
    const PolyFit& getActiveFit() const noexcept { return fits[(size_t) active].getActiveFit(); }

    /** For measurements only; see RefreshingFit. */
    void setRefreshEnabled (bool shouldRefresh) noexcept;

private:
    enum class State
    {
        steady, // only the active fit runs
        warming, // the shadow fit is filling its window
        fading // both are read and crossfaded
    };

    std::array<RefreshingFit, 2> fits;
    State state = State::steady;
    int active = 0;
    int maxWindow = 1;
    int targetWindow = 1;
    int fadeSamples = 1;
    int remaining = 0; // samples left in the current warming or fading state
    double shadowAmount = 0.0;
};
