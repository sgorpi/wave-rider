/*  Wave Rider — the crossfade between two polynomial degrees
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_core/juce_core.h>

/*  Where the degree crossfade is for one sample: `from` fades into `to`,
    with mix 0 = from and 1 = to. All channels and readers share it. */
struct DegreeMix
{
    int from = 0;
    int to = 0;
    double mix = 1.0;

    /** One degree, no crossfade. */
    static DegreeMix steady (int degree) noexcept { return { degree, degree, 1.0 }; }

    /** A value that depends on the degree, mixed between the two degrees.
        Out of a crossfade valueAt is called once, for `to`; the result is
        then exactly that value. */
    template <typename F>
    double blend (F&& valueAt) const
    {
        const double atTo = valueAt (to);

        if (mix >= 1.0 || from == to)
            return atTo;

        const double atFrom = valueAt (from);
        return atFrom + mix * (atTo - atFrom);
    }
};

/*  The degree crossfade. A new degree fades in over a fixed number of
    samples. A change that arrives during a crossfade waits for it to end;
    the caller sets the target again each block, so the change is taken
    then. Call advance() once per sample. */
class DegreeFade
{
public:
    /** The length of a crossfade, at least 1 sample. Does not change the
        degree or a crossfade in progress. */
    void prepare (int newFadeSamples) noexcept { fadeSamples = juce::jmax (1, newFadeSamples); }

    /** Starts a crossfade to `degree`, unless one runs. */
    void setTarget (int degree) noexcept
    {
        if (remaining == 0 && degree != to)
        {
            from = to;
            to = degree;
            remaining = fadeSamples;
        }
    }

    /** Jumps to `degree`, ending any crossfade. */
    void snap (int degree) noexcept
    {
        from = degree;
        to = degree;
        remaining = 0;
    }

    /** The mix for this sample, then one step on. */
    DegreeMix advance() noexcept
    {
        const double mix = 1.0 - (double) remaining / (double) fadeSamples;

        if (remaining > 0)
            --remaining;

        return { from, to, mix };
    }

    /** The degree in use, or being faded to. */
    int getTarget() const noexcept { return to; }

private:
    int from = 3;
    int to = 3;
    int fadeSamples = 1;
    int remaining = 0;
};
