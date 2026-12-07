/*  Wave Rider — scope data and its lock-free hand-over to the editor
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "PolyFit.h"

#include <array>
#include <atomic>

/*  What the scope needs from one moment: the fit, the four slots and the
    filters on the wet path. The audio thread takes these at a sample and
    holds them until the input after that sample has come in.
*/
struct ScopeMoment
{
    static constexpr int numSlots = 4;

    struct Slot
    {
        bool on = false; // audible: switched on and above the silent level
        double positionSamples = 0.0; // read position, relative to the fit's newest sample
        double injectSamples = 0.0; // where the value lands, already limited to -lookback .. max

        /** The slot's gain on the fit's value: Level, polarity, the on fade,
            the level modulation and Tame. The Ceiling is left out. */
        double gain = 0.0;

        /** How far the modulation can move the read and inject positions,
            from the settings, not the sources' current values (see
            EvalSlot::getReach). The inject reach is limited like
            injectSamples. */
        double reachLow = 0.0, reachHigh = 0.0;
        double injectReachLow = 0.0, injectReachHigh = 0.0;
    };

    std::array<double, PolyFit::numCoefficients> coefficients {};
    int windowSamples = 1;
    int degree = 0;
    int lookbackSamples = 0;
    std::array<Slot, numSlots> slots {};

    // The pre-filter: its cutoff in Hz and how much of its output the fit
    // gets (0 = out of the path).
    double preFilterHz = 20000.0;
    double preFilterAmount = 0.0;

    // Peak cut's bell: frequency in cycles per sample, Q, and the cut in dB.
    double peakCutFrequency = 0.01;
    double peakCutQ = 1.0;
    double peakCutDb = 0.0;
};

/*  What the scope draws: one moment (the fit, the slots, the filters) and
    one channel's input around it.

    The input runs on past that moment by futureSamples, so the scope can
    show the audio that came after the fit next to where the slots' values
    land.

    Everything is a fixed-size array, so filling a snapshot never allocates
    and the editor can hold one by value. See docs/architecture.md,
    "Scope data".
*/
struct ScopeSnapshot : ScopeMoment
{
    /** Number of input samples kept: 150 ms at 192 kHz (100 ms before the
        fit's newest sample, 50 ms after it). At higher rates the scope
        shows less time. */
    static constexpr int capacity = 28800;

    /** Pre-filtered input samples, oldest first. The fit's newest sample is
        futureSamples before the last one. */
    std::array<float, capacity> samples {};
    int numSamples = 0;
    int futureSamples = 0;

    double sampleRate = 48000.0;

    /** The fit at `position` samples from its newest sample, as a slot with
        that position reads it. */
    double evaluate (double position) const noexcept
    {
        return PolyFit::evaluateNormalised (coefficients, windowSamples, (windowSamples - 1) + position, degree);
    }

    /** Samples kept before and after the fit's newest sample. */
    int getPastSamples() const noexcept { return numSamples - 1 - futureSamples; }
    int getFutureSamples() const noexcept { return futureSamples; }

    /** The input `offset` samples from the fit's newest sample: 0 is that
        sample, negative is older, positive came after it. 0 outside the
        kept range. */
    float inputAt (int offset) const noexcept
    {
        const auto index = numSamples - 1 - futureSamples + offset;
        return index >= 0 && index < numSamples ? samples[(size_t) index] : 0.0f;
    }
};

/*  Lock-free hand-over of the latest value from one writer thread to one
    reader thread (a triple buffer). The writer never waits and the reader
    always gets the newest published value; values the reader never fetched
    are overwritten.
*/
template <typename T>
class LatestValueExchange
{
  public:
    /** Writer: the buffer to fill, then publish(). */
    T& getWriteBuffer() noexcept { return buffers[(size_t) back]; }

    /** Writer: hands the filled buffer to the reader. */
    void publish() noexcept
    {
        back = middle.exchange (back | freshBit, std::memory_order_acq_rel) & indexMask;
    }

    /** Reader: true if a new value was published since the last fetch; it is
        then in getReadBuffer(). */
    bool fetch() noexcept
    {
        if ((middle.load (std::memory_order_acquire) & freshBit) == 0)
            return false;

        front = middle.exchange (front, std::memory_order_acq_rel) & indexMask;
        return true;
    }

    /** Reader: the value of the last successful fetch(). */
    const T& getReadBuffer() const noexcept { return buffers[(size_t) front]; }

  private:
    static constexpr int indexMask = 3;
    static constexpr int freshBit = 4;

    std::array<T, 3> buffers {};
    int back = 0; // writer only
    int front = 2; // reader only
    std::atomic<int> middle { 1 };

    static_assert (std::atomic<int>::is_always_lock_free);
};

using ScopeExchange = LatestValueExchange<ScopeSnapshot>;
