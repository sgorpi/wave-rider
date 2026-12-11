/*  Wave Rider — keyboard focus that survives a Linux host's focus delay
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
    /*  Gives a component the keyboard focus, and keeps asking for it for a
        short while.

        A plugin window inside a Linux host gets the system's keyboard focus
        only some time after the click that asked for it. Until then, JUCE
        drops a focus request, and when the focus does arrive it goes back to
        whichever component had it last, not the field that was clicked.
        Asking again until the window's focus has settled puts it where the
        user wanted it.
    */
    class FocusRequest : private juce::Timer
    {
      public:
        FocusRequest() = default;

        void request (juce::Component& component);

        /** Stops asking, e.g. when the user clicks something else. */
        void stop();

        /** The component it is still trying to focus, if any. */
        juce::Component* getTarget() const noexcept { return target.getComponent(); }

      private:
        /** How long it keeps asking. */
        static constexpr juce::uint32 retryMs = 1000;

        void timerCallback() override;
        void tryFocus();

        juce::Component::SafePointer<juce::Component> target;
        juce::uint32 retryUntilMs = 0;

        JUCE_DECLARE_NON_COPYABLE (FocusRequest)
    };
}
