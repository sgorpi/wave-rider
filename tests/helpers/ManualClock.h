/*  Wave Rider — a clock that tests advance by hand
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <presets/Clock.h>

#include <atomic>

/** A presets::Clock that stands still until advanced. Give it to a
    PluginProcessor or CurrentPreset to make the load timeout and the
    "audio is running" check independent of how fast the test runs. */
struct ManualClock final : presets::Clock
{
    juce::uint32 nowMs() const noexcept override { return now.load(); }

    void advance (double ms) { now.fetch_add ((juce::uint32) juce::roundToInt (ms)); }

    std::atomic<juce::uint32> now { 1000 };
};
