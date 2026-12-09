/*  Wave Rider — takes the scope's moments on the audio thread and publishes them
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "ScopeSnapshot.h"

#include <juce_core/juce_core.h>

/*  The audio side of the scope. It keeps the fit's input in a ring of
    historySeconds. While at least one viewer is registered, it takes a
    ScopeMoment at most maxRateHz times per second, and publishes each one
    futureSeconds later, with the input of that time included.

    The caller fills each moment: the module only says when. Audio thread,
    except addViewer, removeViewer and the exchange's reader side.
    Everything is fixed-size: nothing here allocates. See
    docs/architecture.md, "Scope data".
*/
class ScopeCapture
{
  public:
    static constexpr double maxRateHz = 30.0;
    static constexpr double historySeconds = 0.15;
    static constexpr double futureSeconds = 0.05;

    /** Sets the lengths for the sample rate and clears the history. The
        scope starts afresh at the next block with a viewer. */
    void prepare (double sampleRate) noexcept;

    /** Reads the viewer count, once per block. A scope that opens starts
        afresh: moments from before it closed would not line up with the
        input any more. */
    void beginBlock() noexcept;

    /** True while a viewer was registered at the last beginBlock(). */
    bool isActive() const noexcept { return active; }

    /** The fit's input, every sample, also while no scope is open, so a
        scope that opens has history at once. */
    void pushInput (float sample) noexcept
    {
        history[(size_t) writeIndex] = sample;

        if (++writeIndex >= historyLength)
            writeIndex = 0;
    }

    /** Every sample after pushInput, while active. On a capture sample it
        calls fillMoment (ScopeMoment&) with the moment to fill. Publishes
        the oldest moment once the input after it has come in. */
    template <typename Fill>
    void advance (Fill&& fillMoment) noexcept
    {
        ++sampleCount;

        if (auto* moment = takeMoment())
            fillMoment (*moment);

        if (captureCount > 0 && sampleCount - captures[(size_t) captureFirst].at >= futureSamples)
            publishOldest();
    }

    /** A scope opens or closes. Any thread. */
    void addViewer() noexcept { viewers.fetch_add (1, std::memory_order_relaxed); }
    void removeViewer() noexcept { viewers.fetch_sub (1, std::memory_order_relaxed); }

    /** The published snapshots, for the editor (the one reader). */
    ScopeExchange& getExchange() noexcept { return exchange; }

  private:
    /** Counts down to the next capture. On a capture sample, the moment to
        fill, or nullptr if the FIFO is full. */
    ScopeMoment* takeMoment() noexcept;

    void publishOldest() noexcept;

    // The fit's input on channel 0, kept for historySeconds.
    std::array<float, ScopeSnapshot::capacity> history {};
    int historyLength = 1;
    int writeIndex = 0;
    int futureSamples = 0;
    int intervalSamples = 1;
    int countdown = 0;
    juce::int64 sampleCount = 0; // samples advanced while a scope was open
    bool active = false; // a scope is open, read once per block
    double sampleRate = 48000.0;

    // The moments taken, waiting for the input after them.
    struct Capture
    {
        juce::int64 at = 0; // sampleCount of the fit's newest sample
        ScopeMoment moment;
    };

    std::array<Capture, 4> captures {}; // a FIFO; futureSeconds holds at most two
    int captureFirst = 0;
    int captureCount = 0;

    std::atomic<int> viewers { 0 };
    ScopeExchange exchange;
};
