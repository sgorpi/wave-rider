/*  Wave Rider — the slider inside a knob: drag, fine drag, wheel, type a value
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "ValueEntry.h"
#include "WheelSteps.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
    /*  A rotary slider with its value below, and its own mouse handling.

        A drag moves the value by the mouse's movement since the last drag
        event (right and up is more), so pressing or releasing a modifier
        mid-drag never makes it jump. The full range takes 250 px, or 2500 px
        with Cmd/Ctrl or Shift held (a fine drag). It stops at the ends.
        A drag is one gesture for the host.

        The mouse wheel steps the value by its kind's step (see WheelSteps),
        finer with Cmd/Ctrl or Shift. A scroll is one gesture.

        A press released without moving opens a ValueEntry, to type a value,
        when it is on the value line, or on the dial with Cmd/Ctrl or Shift.
        A double-click returns to the default. The value line itself is
        display-only.
    */
    class KnobSlider : public juce::Slider
    {
      public:
        static constexpr double pixelsForFullRange = 250.0;

        KnobSlider();

        /** Cmd/Ctrl or Shift: a fine drag, or, with a click, type a value. */
        static bool isFine (const juce::ModifierKeys& mods) noexcept;

        /** The pixels a drag needs for the full range, with `mods` held. */
        static double pixelsForFullDrag (const juce::ModifierKeys& mods) noexcept;

        /** What the wheel steps by; nothing passes the wheel on. */
        void setWheelKind (std::optional<wheel::Kind> kind) noexcept { wheelKind = kind; }
        std::optional<wheel::Kind> getWheelKind() const noexcept { return wheelKind; }

        /** Ends a drag's or a scroll's gesture now. Call it before the
            slider's attachment goes. */
        void endGestures();

        /** Opens the text field over the value line. */
        void openValueEntry();
        ValueEntry& getValueEntry() noexcept { return valueEntry; }

        /** The value line, or nullptr if the slider has no text box. */
        juce::Label* getValueBox() const;

        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void lookAndFeelChanged() override;

      private:
        ValueEntry valueEntry;

        std::unique_ptr<ScopedDragNotification> gesture; // while a drag moves the value
        juce::Point<float> lastPosition;
        double dragProportion = 0.0; // kept unsnapped, so small moves add up on a stepped range
        bool pressed = false;
        bool moved = false;
        bool clickOpensEntry = false;

        std::optional<wheel::Kind> wheelKind;
        std::unique_ptr<ScopedDragNotification> wheelGesture;
        wheel::WheelRun wheelRun; // after wheelGesture: it may end it when it goes

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobSlider)
    };
}
