/*  Wave Rider — the slot matrix: one row of controls per evaluation slot
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "../Parameters.h"
#include "Controls.h"

namespace ui
{
    /*  The controls of one evaluation slot in a row: where it reads, where it
        places the result, at what level, and its ceiling.

        The Position knob shows in Free mode and the Cycles knob in Note mode,
        in the same place. The chain between READ and INJECT is Link: while
        it is lit, Inject is disabled; the inject depths stay enabled,
        because they add to the linked offset.
    */
    class SlotRow : public juce::Component
    {
    public:
        /** Where each group starts, from the row's left edge. The same in
            every row, so the controls line up in columns. */
        struct Columns
        {
            static constexpr int read = 80;
            static constexpr int link = read + knobSize::mainWidth + 4 * knobSize::depthWidth + 4;
            static constexpr int inject = link + 24;
            static constexpr int output = inject + knobSize::mainWidth + 4 * knobSize::depthWidth + 12;
            static constexpr int switches = output + knobSize::mainWidth + 2 * knobSize::depthWidth + 4;
            static constexpr int ceiling = switches + 56 + 12;
            static constexpr int shape = ceiling + knobSize::mainWidth + 6;
            static constexpr int width = shape + 64 + 8;
        };

        static constexpr int height = 78;

        /** `slot` is 1-based. */
        SlotRow (Apvts& apvts, int slot);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void updateMode (bool isNoteMode);
        void updateLink (bool linked);

        const int slot;
        const juce::Colour accent;
        bool noteMode = false;

        Toggle on;
        Choice mode;
        Knob position;
        Knob cycles;
        Knob lfo1;
        Knob lfo2;
        Knob env;
        Knob env2;
        Toggle link;
        Knob inject;
        Knob injectLfo1;
        Knob injectLfo2;
        Knob injectEnv;
        Knob injectEnv2;
        Knob level;
        Knob levelLfo2;
        Knob levelEnv2;
        Toggle tame;
        Toggle invert;
        Knob ceiling;
        Choice ceilingShape;

        // After the controls they act on.
        ParameterWatcher modeWatcher;
        ParameterWatcher linkWatcher;
        ParameterWatcher onWatcher;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlotRow)
    };

    /** The four slot rows, under one caption per group. */
    class SlotMatrix : public juce::Component
    {
    public:
        static constexpr int captionHeight = 18;
        static constexpr int rowGap = 4;
        static constexpr int width = SlotRow::Columns::width;
        static constexpr int height = captionHeight + params::numSlots * (SlotRow::height + rowGap) - rowGap;

        explicit SlotMatrix (Apvts& apvts);

        void paint (juce::Graphics&) override;
        void resized() override;

        SlotRow& getRow (int slot) noexcept { return *rows[(size_t) slot - 1]; } // 1-based

    private:
        std::array<std::unique_ptr<SlotRow>, params::numSlots> rows;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlotMatrix)
    };
}
