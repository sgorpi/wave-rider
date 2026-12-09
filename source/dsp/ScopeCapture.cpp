/*  Wave Rider — takes the scope's moments on the audio thread and publishes them
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ScopeCapture.h"

#include <algorithm>
#include <cmath>

void ScopeCapture::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    historyLength = juce::jlimit (2, ScopeSnapshot::capacity, (int) std::ceil (historySeconds * sampleRate));
    futureSamples = juce::jlimit (0, historyLength / 2, juce::roundToInt (futureSeconds * sampleRate));
    intervalSamples = juce::jmax (1, juce::roundToInt (sampleRate / maxRateHz));
    writeIndex = 0;
    history.fill (0.0f);
    active = false;
}

void ScopeCapture::beginBlock() noexcept
{
    const auto open = viewers.load (std::memory_order_relaxed) > 0;

    if (open && ! active)
    {
        countdown = 0;
        captureCount = 0;
    }

    active = open;
}

ScopeMoment* ScopeCapture::takeMoment() noexcept
{
    if (--countdown > 0)
        return nullptr;

    countdown += intervalSamples;

    if (countdown <= 0)
        countdown = intervalSamples;

    if (captureCount >= (int) captures.size())
        return nullptr;

    auto& capture = captures[(size_t) ((captureFirst + captureCount) % (int) captures.size())];
    ++captureCount;

    capture.at = sampleCount;
    return &capture.moment;
}

void ScopeCapture::publishOldest() noexcept
{
    const auto& capture = captures[(size_t) captureFirst];
    auto& snapshot = exchange.getWriteBuffer();

    // The history ring, oldest first.
    const auto length = (size_t) historyLength;
    const auto split = (size_t) writeIndex;
    const auto ring = history.begin();
    std::copy (ring + (std::ptrdiff_t) split, ring + (std::ptrdiff_t) length, snapshot.samples.begin());
    std::copy (ring, ring + (std::ptrdiff_t) split, snapshot.samples.begin() + (std::ptrdiff_t) (length - split));
    snapshot.numSamples = historyLength;
    snapshot.futureSamples = (int) (sampleCount - capture.at);

    static_cast<ScopeMoment&> (snapshot) = capture.moment;
    snapshot.sampleRate = sampleRate;

    exchange.publish();

    captureFirst = (captureFirst + 1) % (int) captures.size();
    --captureCount;
}
