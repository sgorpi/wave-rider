/*  Wave Rider — the controls of one evaluation slot
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Controls.h"

namespace ui
{
    /*  The controls of one evaluation slot: where it reads, where it places
        the result, at what level, and its ceiling.

        The Position knob shows in Free mode and the Cycles knob in Note mode,
        in the same place. Inject is disabled while Link is on; the inject
        depths stay enabled, because they add to the linked offset.
    */
    class SlotStrip : public juce::Component
    {
    public:
        /** `slot` is 1-based. */
        SlotStrip (Apvts& apvts, int slot);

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
        Knob inject;
        Toggle link;
        Knob injectLfo1;
        Knob injectLfo2;
        Knob injectEnv;
        Knob injectEnv2;
        Knob level;
        Knob levelLfo2;
        Knob levelEnv2;
        Knob ceiling;
        Choice ceilingShape;
        Toggle invert;
        Toggle levelComp;

        juce::Rectangle<int> readCaption, injectCaption, outputCaption, ceilingCaption;

        // After the controls they act on.
        ParameterWatcher modeWatcher;
        ParameterWatcher linkWatcher;
        ParameterWatcher onWatcher;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlotStrip)
    };
}
