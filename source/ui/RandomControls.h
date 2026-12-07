/*  Wave Rider — the randomiser's buttons and its options call-out
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "../Randomiser.h"
#include "Controls.h"

namespace ui
{
    /*  What the randomiser changes: the amount, the group tick boxes and the
        slot tick boxes. These are not parameters: they read and write the
        Randomiser's settings in the plugin state.
    */
    class RandomOptions : public juce::Component
    {
    public:
        static constexpr int width = 440;
        static constexpr int height = 150;

        explicit RandomOptions (Randomiser& randomiser);

        /** Reads the settings again. */
        void refresh();

        void paint (juce::Graphics&) override;
        void resized() override;
        void parentHierarchyChanged() override;

        juce::Slider& getAmountSlider() noexcept { return amountSlider; }
        juce::ToggleButton& getGroupToggle (Randomiser::Group group) noexcept { return groupToggles[(size_t) group]; }
        juce::ToggleButton& getSlotToggle (int slot) noexcept { return slotToggles[(size_t) slot - 1]; }
        juce::ToggleButton& getAllToggle() noexcept { return allToggle; }

    private:
        void storeSettings();

        Randomiser& randomiser;

        juce::Label amountLabel { {}, "Amount" };
        juce::Slider amountSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        std::array<juce::ToggleButton, Randomiser::numGroups> groupToggles;
        std::array<juce::ToggleButton, params::numSlots> slotToggles;
        juce::ToggleButton allToggle { "All groups" };

        juce::Rectangle<int> slotGroupsCaption, globalGroupsCaption, slotsCaption;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandomOptions)
    };

    /*  Randomise, the options button and Undo. The options open in a
        call-out inside `popupParent`, not in a window of their own; a right
        click on Randomise opens them too. They stay open while you tick
        boxes, and a click outside closes them. The parameter controls follow
        the new values through their own attachments.
    */
    class RandomControls : public juce::Component
    {
    public:
        RandomControls (Randomiser& randomiser, juce::Component& popupParent);
        ~RandomControls() override;

        /** Reads the settings and the undo state again, e.g. after a state load. */
        void refresh();

        void resized() override;

        void openOptions();
        void closeOptions();
        bool isOptionsOpen() const noexcept { return callOut != nullptr; }
        juce::CallOutBox* getOptionsCallOut() const noexcept { return callOut.get(); }

        // For the tests.
        juce::TextButton& getRandomiseButton() noexcept { return randomiseButton; }
        juce::Button& getOptionsButton() noexcept { return optionsButton; }
        juce::TextButton& getUndoButton() noexcept { return undoButton; }
        RandomOptions& getOptions() noexcept { return options; }
        juce::Slider& getAmountSlider() noexcept { return options.getAmountSlider(); }
        juce::ToggleButton& getGroupToggle (Randomiser::Group group) noexcept { return options.getGroupToggle (group); }
        juce::ToggleButton& getSlotToggle (int slot) noexcept { return options.getSlotToggle (slot); }
        juce::ToggleButton& getAllToggle() noexcept { return options.getAllToggle(); }

    private:
        /** A right click opens the options instead of randomising. */
        class RandomiseButton : public juce::TextButton
        {
        public:
            using juce::TextButton::TextButton;
            std::function<void()> onRightClick;

            void mouseDown (const juce::MouseEvent&) override;
            void mouseUp (const juce::MouseEvent&) override;
        };

        Randomiser& randomiser;
        juce::Component& popupParent;

        RandomiseButton randomiseButton { "Randomise" };
        GlyphButton optionsButton;
        juce::TextButton undoButton { "Undo" };

        RandomOptions options; // kept while closed, so its settings stay in view
        std::unique_ptr<juce::CallOutBox> callOut; // after the options it shows

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandomControls)
    };
}
