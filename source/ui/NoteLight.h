/*  Wave Rider — a light that flashes on every MIDI note-on
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace ui
{
    /*  Shows that notes arrive. It polls a note-on counter (the audio
        thread counts, the light compares) and stays lit for flashMs after a
        change, so even a short note is seen.
    */
    class NoteLight : public juce::Component,
                      public juce::SettableTooltipClient,
                      private juce::Timer
    {
    public:
        static constexpr int flashMs = 100;
        static constexpr int pollHz = 30;

        using Counter = std::function<juce::uint32()>;

        explicit NoteLight (Counter noteOnCount);

        void paint (juce::Graphics&) override;

        bool isLit() const noexcept { return lit; }

        /** One poll, as the timer does it; `nowMs` is the millisecond counter. Public for the tests. */
        void poll (juce::uint32 nowMs);

    private:
        void timerCallback() override { poll (juce::Time::getMillisecondCounter()); }

        Counter counter;
        juce::uint32 lastCount = 0;
        juce::uint32 litUntilMs = 0;
        bool lit = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoteLight)
    };
}
