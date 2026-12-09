/*  Wave Rider — the clock the preset load reads
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_core/juce_core.h>

namespace presets
{
    /** Milliseconds for the load timeout and the "audio is running" check.
        Read on the message thread and once per block on the audio thread,
        so nowMs() must not allocate, lock or do I/O. Tests use a clock they
        advance by hand. */
    struct Clock
    {
        virtual ~Clock() = default;
        virtual juce::uint32 nowMs() const noexcept = 0;
    };

    /** juce::Time::getMillisecondCounter(). */
    struct SystemClock final : Clock
    {
        juce::uint32 nowMs() const noexcept override { return juce::Time::getMillisecondCounter(); }

        /** One shared instance: it has no state. */
        static const SystemClock& instance() noexcept
        {
            static const SystemClock clock;
            return clock;
        }
    };
}
