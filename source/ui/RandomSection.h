/*  Wave Rider — the editor's randomise section
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "../Randomiser.h"
#include "Controls.h"

namespace ui
{
    /*  The Randomise button, its amount, Undo, and the group and slot
        tickboxes. These are not parameters: they read and write the
        Randomiser's settings in the plugin state. The parameter controls
        follow the new values through their own attachments.
    */
    class RandomSection : public Section
    {
    public:
        explicit RandomSection (Randomiser& randomiser);

        /** Reads the settings and the undo state again, e.g. after a state load. */
        void refresh();

        void resized() override;

        // For the tests.
        juce::TextButton& getRandomiseButton() noexcept { return randomiseButton; }
        juce::TextButton& getUndoButton() noexcept { return undoButton; }
        juce::Slider& getAmountSlider() noexcept { return amountSlider; }
        juce::ToggleButton& getGroupToggle (Randomiser::Group group) noexcept { return groupToggles[(size_t) group]; }
        juce::ToggleButton& getSlotToggle (int slot) noexcept { return slotToggles[(size_t) slot - 1]; }
        juce::ToggleButton& getAllToggle() noexcept { return allToggle; }

    private:
        void storeSettings();

        Randomiser& randomiser;

        juce::TextButton randomiseButton { "Randomise" };
        juce::TextButton undoButton { "Undo" };
        juce::Label amountLabel { {}, "Amount" };
        juce::Slider amountSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        std::array<juce::ToggleButton, Randomiser::numGroups> groupToggles;
        std::array<juce::ToggleButton, params::numSlots> slotToggles;
        juce::ToggleButton allToggle { "All groups" };
        juce::Label slotsLabel { {}, "Slots" };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandomSection)
    };
}
