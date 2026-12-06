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
          env (apvts, sid (slotNumber, params::slot::envDepth), "Env 1"),
          env2 (apvts, sid (slotNumber, params::slot::env2Depth), "Env 2"),
          inject (apvts, sid (slotNumber, params::slot::injectMs), "Inject"),
          link (apvts, sid (slotNumber, params::slot::injectLink), "Link"),
          injectLfo1 (apvts, sid (slotNumber, params::slot::injectLfo1Depth), "LFO 1"),
          injectLfo2 (apvts, sid (slotNumber, params::slot::injectLfo2Depth), "LFO 2"),
          injectEnv (apvts, sid (slotNumber, params::slot::injectEnvDepth), "Env 1"),
          injectEnv2 (apvts, sid (slotNumber, params::slot::injectEnv2Depth), "Env 2"),
          level (apvts, sid (slotNumber, params::slot::gainDb), "Level"),
          levelLfo2 (apvts, sid (slotNumber, params::slot::levelLfo2Depth), "LFO 2"),
          levelEnv2 (apvts, sid (slotNumber, params::slot::levelEnv2Depth), "Env 2"),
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
        levelLfo2.getSlider().setTooltip ("Level LFO 2: LFO 2 turns the slot down. At +100 % it runs from silence to full level; a negative depth flips the phase, so two slots at +100 % and -100 % take turns.");
        levelEnv2.getSlider().setTooltip ("Level Env 2: positive, envelope 2 opens the slot (silent until a note comes); negative, it ducks the slot.");
        levelComp.setTooltip ("Level comp: turns the slot down as its position moves beyond the newest sample, so a prediction is about as loud as the newest sample. It never turns the slot up.");

        for (auto* c : std::initializer_list<juce::Component*> { &on, &mode, &position, &cycles, &lfo1, &lfo2, &env, &env2, &inject, &link, &injectLfo1, &injectLfo2, &injectEnv, &injectEnv2, &level, &levelLfo2, &levelEnv2, &ceiling, &ceilingShape, &invert, &levelComp })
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
        drawCaption (g, ceilingCaption, "CEILING", captionColour);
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
        constexpr int numSmall = 4;
        const auto bigWidth = juce::roundToInt (area.getWidth() * 0.28);
        const auto smallWidth = (area.getWidth() - bigWidth) / numSmall;

        // A big knob, then up to four small ones; returns what is left of the row.
        const auto layoutRow = [&] (juce::Rectangle<int>& caption, juce::Component& big, juce::Component* bigAlt, std::initializer_list<Knob*> small) {
            caption = area.removeFromTop (captionHeight);
            auto row = area.removeFromTop (rowHeight);
            const auto bigArea = row.removeFromLeft (bigWidth);
            big.setBounds (bigArea);

            if (bigAlt != nullptr)
                bigAlt->setBounds (bigArea);

            for (auto* knob : small)
                knob->setBounds (row.removeFromLeft (smallWidth).withTrimmedTop (8));

            return row;
        };

        // A switch at the end of a caption.
        const auto captionButton = [] (juce::Rectangle<int>& caption, juce::Component& button, int width) {
            button.setBounds (caption.withTrimmedLeft (caption.getWidth() - width).withSizeKeepingCentre (width, 15));
            caption = caption.withTrimmedRight (width + 6);
        };

        area.removeFromTop (2);
        layoutRow (readCaption, position, &cycles, { &lfo1, &lfo2, &env, &env2 });
        area.removeFromTop (4);

        layoutRow (injectCaption, inject, nullptr, { &injectLfo1, &injectLfo2, &injectEnv, &injectEnv2 });
        captionButton (injectCaption, link, 48);
        area.removeFromTop (4);

        // Level with its modulation; Invert in the space left over, level
        // with the knobs' dials.
        auto rest = layoutRow (outputCaption, level, nullptr, { &levelLfo2, &levelEnv2 });
        captionButton (outputCaption, levelComp, 56);
        const auto besideDial = [] (juce::Rectangle<int> r) { return r.withTrimmedTop (16).withHeight (52).withSizeKeepingCentre (r.getWidth() - 8, 22); };
        invert.setBounds (besideDial (rest));
        area.removeFromTop (4);

        // The ceiling and its shape.
        rest = layoutRow (ceilingCaption, ceiling, nullptr, {});
        ceilingShape.setBounds (besideDial (rest.removeFromLeft (smallWidth * 2)));
    }
}
