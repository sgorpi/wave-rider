/*  Wave Rider — a light that flashes on every MIDI note-on
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "NoteLight.h"

#include "OceanLookAndFeel.h"

namespace ui
{
    NoteLight::NoteLight (Counter noteOnCount)
        : counter (std::move (noteOnCount))
    {
        // Notes before the editor opened are not shown.
        lastCount = counter();
        setTooltip ("Lights up on every MIDI note-on that reaches Wave Rider.");
        startTimerHz (pollHz);
    }

    void NoteLight::poll (juce::uint32 nowMs)
    {
        const auto count = counter();

        if (count != lastCount)
        {
            lastCount = count;
            litUntilMs = nowMs + (juce::uint32) flashMs;
        }

        // Wrap-safe: lit while the deadline is ahead.
        const auto shouldBeLit = (juce::int32) (litUntilMs - nowMs) > 0;

        if (shouldBeLit != lit)
        {
            lit = shouldBeLit;
            repaint();
        }
    }

    void NoteLight::paint (juce::Graphics& g)
    {
        const auto size = (float) juce::jmin (getWidth(), getHeight()) - 2.0f;
        const auto dot = getLocalBounds().toFloat().withSizeKeepingCentre (size, size);
        const auto accent = OceanLookAndFeel::accentOf (*this);

        if (lit)
        {
            g.setColour (accent.withAlpha (0.35f));
            g.fillEllipse (dot.expanded (1.0f));
        }

        g.setColour (lit ? accent : colours::knobTrack);
        g.fillEllipse (dot.reduced (1.5f));
        g.setColour (colours::controlOutline);
        g.drawEllipse (dot.reduced (1.5f), 1.0f);
    }
}
