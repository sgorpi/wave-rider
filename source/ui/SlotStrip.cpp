/*  Wave Rider — the controls of one evaluation slot
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "SlotStrip.h"

#include "../Parameters.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    namespace
    {
        juce::String sid (int slot, const char* suffix)
        {
            return params::slotId (slot, suffix);
        }
    }

    SlotStrip::SlotStrip (Apvts& apvts, int slotNumber)
        : slot (slotNumber),
          accent (colours::slot (slotNumber - 1)),
          on (apvts, sid (slotNumber, params::slot::on), "On"),
          mode (apvts, sid (slotNumber, params::slot::mode), "Mode"),
          position (apvts, sid (slotNumber, params::slot::posMs), "Position"),
          cycles (apvts, sid (slotNumber, params::slot::posCycles), "Cycles"),
          lfo1 (apvts, sid (slotNumber, params::slot::lfo1Depth), "LFO 1"),
          lfo2 (apvts, sid (slotNumber, params::slot::lfo2Depth), "LFO 2"),
          env (apvts, sid (slotNumber, params::slot::envDepth), "Env"),
          inject (apvts, sid (slotNumber, params::slot::injectMs), "Inject"),
          link (apvts, sid (slotNumber, params::slot::injectLink), "Link"),
          injectLfo1 (apvts, sid (slotNumber, params::slot::injectLfo1Depth), "LFO 1"),
          injectLfo2 (apvts, sid (slotNumber, params::slot::injectLfo2Depth), "LFO 2"),
          injectEnv (apvts, sid (slotNumber, params::slot::injectEnvDepth), "Env"),
          level (apvts, sid (slotNumber, params::slot::gainDb), "Level"),
          ceiling (apvts, sid (slotNumber, params::slot::ceilingDb), "Ceiling"),
          ceilingShape (apvts, sid (slotNumber, params::slot::ceilingShape), "Shape"),
          invert (apvts, sid (slotNumber, params::slot::invert), "Invert"),
          levelComp (apvts, sid (slotNumber, params::slot::levelComp), "Comp"),
          modeWatcher (apvts, sid (slotNumber, params::slot::mode), [this] (float v) { updateMode (v >= 0.5f); }),
          linkWatcher (apvts, sid (slotNumber, params::slot::injectLink), [this] (float v) { updateLink (v >= 0.5f); }),
          onWatcher (apvts, sid (slotNumber, params::slot::on), [this] (float) { repaint(); })
    {
        setAccent (*this, accent);
        mode.setLabelHeight (0);
        ceilingShape.setLabelHeight (0);
        ceilingShape.getBox().setTooltip ("Ceiling shape: Hard clips the slot's value at the ceiling; Log bends it above the ceiling, so extreme values keep their motion.");
        link.setTooltip ("Link: the inject offset follows the read position, so a prediction lands where the real sample would be.");
        levelComp.setTooltip ("Level comp: turns the slot down as its position moves beyond the newest sample, so a prediction is about as loud as the newest sample. It never turns the slot up.");

        for (auto* c : std::initializer_list<juce::Component*> { &on, &mode, &position, &cycles, &lfo1, &lfo2, &env, &inject, &link, &injectLfo1, &injectLfo2, &injectEnv, &level, &ceiling, &ceilingShape, &invert, &levelComp })
            addAndMakeVisible (c);

        // The watchers ran before the controls were visible; run them again.
        updateMode (noteMode);
        updateLink (link.getToggleState());
    }

    void SlotStrip::updateMode (bool isNoteMode)
    {
        noteMode = isNoteMode;
        position.setVisible (! noteMode);
        cycles.setVisible (noteMode);
    }

    void SlotStrip::updateLink (bool linked)
    {
        inject.setEnabled (! linked);
    }

    void SlotStrip::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        const auto active = on.getToggleState();

        g.setColour (colours::panel);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (active ? accent.withAlpha (0.55f) : colours::panelOutline);
        g.drawRoundedRectangle (bounds, 8.0f, active ? 1.5f : 1.0f);

        g.setColour (accent);
        g.setFont (juce::Font (juce::FontOptions (13.0f)).boldened());
        g.drawText ("SLOT " + juce::String (slot), getLocalBounds().removeFromTop (Section::titleHeight + 4).reduced (10, 0), juce::Justification::centredLeft);

        const auto captionColour = colours::dimText;
        drawCaption (g, readCaption, "READ", captionColour);
        drawCaption (g, injectCaption, "INJECT", captionColour);
        drawCaption (g, outputCaption, "OUTPUT", captionColour);
    }

    void SlotStrip::resized()
    {
        auto area = getLocalBounds().reduced (6, 4);

        auto header = area.removeFromTop (Section::titleHeight).withTrimmedLeft (52);
        on.setBounds (header.removeFromRight (44).reduced (0, 1));
        header.removeFromRight (6);
        mode.setBounds (header.removeFromRight (70));

        constexpr int captionHeight = 16;
        constexpr int rowHeight = 70;
        const auto bigWidth = juce::roundToInt (area.getWidth() * 0.34);

        const auto layoutRow = [&] (juce::Rectangle<int>& caption, juce::Component& big, juce::Component* bigAlt, std::array<Knob*, 3> small) {
            caption = area.removeFromTop (captionHeight);
            auto row = area.removeFromTop (rowHeight);
            const auto bigArea = row.removeFromLeft (bigWidth);
            big.setBounds (bigArea);

            if (bigAlt != nullptr)
                bigAlt->setBounds (bigArea);

            const auto smallWidth = row.getWidth() / 3;

            for (auto* knob : small)
                knob->setBounds (row.removeFromLeft (smallWidth).withTrimmedTop (8));
        };

        area.removeFromTop (2);
        layoutRow (readCaption, position, &cycles, { &lfo1, &lfo2, &env });
        area.removeFromTop (4);

        // Link sits next to the INJECT caption.
        layoutRow (injectCaption, inject, nullptr, { &injectLfo1, &injectLfo2, &injectEnv });
        link.setBounds (injectCaption.withTrimmedLeft (injectCaption.getWidth() - 48).withSizeKeepingCentre (48, 15));
        injectCaption = injectCaption.withTrimmedRight (54);
        area.removeFromTop (4);

        // Level comp sits next to the OUTPUT caption.
        outputCaption = area.removeFromTop (captionHeight);
        levelComp.setBounds (outputCaption.withTrimmedLeft (outputCaption.getWidth() - 56).withSizeKeepingCentre (56, 15));
        outputCaption = outputCaption.withTrimmedRight (62);
        auto row = area.removeFromTop (rowHeight);
        level.setBounds (row.removeFromLeft (bigWidth));
        ceiling.setBounds (row.removeFromLeft (bigWidth));

        // The ceiling's shape above Invert, level with the knobs' dials.
        auto column = row.reduced (4, 0).withTrimmedTop (16).withHeight (52);
        ceilingShape.setBounds (column.removeFromTop (22));
        invert.setBounds (column.removeFromBottom (22));
    }
}
