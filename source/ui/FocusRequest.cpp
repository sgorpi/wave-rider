/*  Wave Rider — keyboard focus that survives a Linux host's focus delay
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "FocusRequest.h"

namespace ui
{
    void FocusRequest::request (juce::Component& component)
    {
        target = &component;
        retryUntilMs = juce::Time::getMillisecondCounter() + retryMs;
        tryFocus();
        startTimer (15);
    }

    void FocusRequest::stop()
    {
        target = nullptr;
        stopTimer();
    }

    void FocusRequest::tryFocus()
    {
        if (auto* component = target.getComponent(); component != nullptr && component->isShowing() && !component->hasKeyboardFocus (false))
            component->grabKeyboardFocus();
    }

    void FocusRequest::timerCallback()
    {
        tryFocus();

        if (juce::Time::getMillisecondCounter() >= retryUntilMs)
            stop();
    }
}
