/*  Wave Rider — a text field over a knob, to type a value
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "FocusRequest.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>

namespace ui
{
    /*  A small text field over a knob's value line, to type a value. It opens
        with the value's text without the unit, all selected.

        Return or a click anywhere outside applies the text; Escape closes
        without a change. Text that does not parse changes nothing; a value
        out of range is clamped. The change is one gesture for the host.

        It is a component in the editor, not a window of its own, like the
        preset overlays. It lies in the nearest parent marked as a popup
        layer (see markAsPopupLayer). Losing the keyboard focus does not
        close it: a Linux host moves the focus around for a while after a
        click, see FocusRequest.
    */
    class ValueEntry : public juce::TextEditor
    {
      public:
        ValueEntry();
        ~ValueEntry() override;

        /** Marks a component as the parent to show entries in: the editor's
            panel, or a call-out, whose modal state would block an entry
            outside it. */
        static void markAsPopupLayer (juce::Component& component);

        /** Opens over `area` of `slider` (its value line), with the slider's
            value. */
        void open (juce::Slider& slider, juce::Rectangle<int> area);

        bool isOpen() const noexcept { return slider != nullptr; }

        /** Sets the slider to the typed value, if it parses, and closes. */
        void apply();

        /** Closes without a change. */
        void cancel();

        /** The value `text` gives for `slider`, clamped to its range; nothing
            if it is not a number. A decimal comma is read as a point. */
        static std::optional<double> parse (juce::Slider& slider, const juce::String& text);

        /** The slider's value as text, without the unit. */
        static juce::String valueText (juce::Slider& slider);

        bool keyPressed (const juce::KeyPress&) override;
        void mouseDown (const juce::MouseEvent&) override;

      private:
        /** Applies on a click outside the entry, anywhere in the plugin. */
        struct OutsideClick : public juce::MouseListener
        {
            explicit OutsideClick (ValueEntry& e) : entry (e) {}
            void mouseDown (const juce::MouseEvent&) override;
            ValueEntry& entry;
        };

        void close();

        juce::Slider* slider = nullptr;
        OutsideClick outsideClick { *this };
        FocusRequest focus;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ValueEntry)
    };
}
