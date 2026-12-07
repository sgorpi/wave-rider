/*  Wave Rider — the slot matrix: one row of controls per evaluation slot
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "SlotRow.h"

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

        constexpr auto depth = Knob::Size::depth;
    }

    SlotRow::SlotRow (Apvts& apvts, int slotNumber)
        : slot (slotNumber),
          accent (colours::slot (slotNumber - 1)),
          on (apvts, sid (slotNumber, params::slot::on), "On"),
          mode (apvts, sid (slotNumber, params::slot::mode), "Mode"),
          position (apvts, sid (slotNumber, params::slot::posMs), "Position"),
          cycles (apvts, sid (slotNumber, params::slot::posCycles), "Cycles"),
          lfo1 (apvts, sid (slotNumber, params::slot::lfo1Depth), "LFO 1", depth),
          lfo2 (apvts, sid (slotNumber, params::slot::lfo2Depth), "LFO 2", depth),
          env (apvts, sid (slotNumber, params::slot::envDepth), "Env 1", depth),
          env2 (apvts, sid (slotNumber, params::slot::env2Depth), "Env 2", depth),
          link (apvts, sid (slotNumber, params::slot::injectLink), "Link"),
          inject (apvts, sid (slotNumber, params::slot::injectMs), "Inject"),
          injectLfo1 (apvts, sid (slotNumber, params::slot::injectLfo1Depth), "LFO 1", depth),
          injectLfo2 (apvts, sid (slotNumber, params::slot::injectLfo2Depth), "LFO 2", depth),
          injectEnv (apvts, sid (slotNumber, params::slot::injectEnvDepth), "Env 1", depth),
          injectEnv2 (apvts, sid (slotNumber, params::slot::injectEnv2Depth), "Env 2", depth),
          level (apvts, sid (slotNumber, params::slot::gainDb), "Level"),
          levelLfo2 (apvts, sid (slotNumber, params::slot::levelLfo2Depth), "LFO 2", depth),
          levelEnv2 (apvts, sid (slotNumber, params::slot::levelEnv2Depth), "Env 2", depth),
          tame (apvts, sid (slotNumber, params::slot::tame), "Tame"),
          invert (apvts, sid (slotNumber, params::slot::invert), "Invert"),
          ceiling (apvts, sid (slotNumber, params::slot::ceilingDb), "Ceiling"),
          ceilingShape (apvts, sid (slotNumber, params::slot::ceilingShape), "Shape"),
          modeWatcher (apvts, sid (slotNumber, params::slot::mode), [this] (float v) { updateMode (v >= 0.5f); }),
          linkWatcher (apvts, sid (slotNumber, params::slot::injectLink), [this] (float v) { updateLink (v >= 0.5f); }),
          onWatcher (apvts, sid (slotNumber, params::slot::on), [this] (float) { repaint(); })
    {
        setAccent (*this, accent);
        mode.setLabelHeight (0);
        ceilingShape.setLabelHeight (0);
        link.setGlyph (glyphs::link);

        mode.getBox().setTooltip ("Free: Position in ms. Note: Cycles of the tracked MIDI note.");
        ceilingShape.getBox().setTooltip ("Ceiling shape: Hard clips the slot's value at the ceiling; Log bends it above the ceiling, so extreme values keep their motion.");
        link.setTooltip ("Link: the inject offset follows the read position, so a prediction lands where the real sample would be. Inject is then off.");
        levelLfo2.getSlider().setTooltip ("Level LFO 2: LFO 2 turns the slot down. At +100 % it runs from silence to full level; a negative depth flips the phase, so two slots at +100 % and -100 % take turns.");
        levelEnv2.getSlider().setTooltip ("Level Env 2: positive, envelope 2 opens the slot (silent until a note comes); negative, it ducks the slot.");
        tame.setTooltip ("Tame: turns the slot down as its position moves outside the window, where the fit gains level. Half of the gain stays. It never turns the slot up.");

        for (auto* c : std::initializer_list<juce::Component*> { &on, &mode, &position, &cycles, &lfo1, &lfo2, &env, &env2, &link, &inject, &injectLfo1, &injectLfo2, &injectEnv, &injectEnv2, &level, &levelLfo2, &levelEnv2, &tame, &invert, &ceiling, &ceilingShape })
            addAndMakeVisible (c);

        // The watchers ran before the controls were visible; run them again.
        updateMode (noteMode);
        updateLink (link.getToggleState());
    }

    void SlotRow::updateMode (bool isNoteMode)
    {
        noteMode = isNoteMode;
        position.setVisible (! noteMode);
        cycles.setVisible (noteMode);
    }

    void SlotRow::updateLink (bool linked)
    {
        inject.setEnabled (! linked);
    }

    void SlotRow::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        const auto active = on.getToggleState();

        g.setColour (colours::panel);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (active ? accent.withAlpha (0.55f) : colours::panelOutline);
        g.drawRoundedRectangle (bounds, 8.0f, active ? 1.5f : 1.0f);

        g.setColour (accent);
        g.setFont (juce::Font (juce::FontOptions (13.0f)).boldened());
        g.drawText ("SLOT " + juce::String (slot), juce::Rectangle<int> (10, 4, Columns::read - 10, 20), juce::Justification::centredLeft);
    }

    void SlotRow::resized()
    {
        using C = Columns;
        constexpr int top = 4; // of the knobs
        constexpr int dialCentre = top + 13 + knobSize::mainDial / 2 + 2;

        mode.setBounds (8, 28, C::read - 16, 22);
        on.setBounds (8, 52, C::read - 16, 22);

        const auto knobRow = [] (int x, Knob& main, Knob* mainAlt, std::initializer_list<Knob*> depths) {
            main.setBounds (x, top, knobSize::mainWidth, knobSize::height);

            if (mainAlt != nullptr)
                mainAlt->setBounds (main.getBounds());

            x += knobSize::mainWidth;

            for (auto* knob : depths)
            {
                knob->setBounds (x, top, knobSize::depthWidth, knobSize::height);
                x += knobSize::depthWidth;
            }
        };

        knobRow (C::read, position, &cycles, { &lfo1, &lfo2, &env, &env2 });
        link.setBounds (C::link, dialCentre - 10, 20, 20);
        knobRow (C::inject, inject, nullptr, { &injectLfo1, &injectLfo2, &injectEnv, &injectEnv2 });
        knobRow (C::output, level, nullptr, { &levelLfo2, &levelEnv2 });

        tame.setBounds (C::switches, dialCentre - 24, 56, 22);
        invert.setBounds (C::switches, dialCentre + 2, 56, 22);

        knobRow (C::ceiling, ceiling, nullptr, {});
        ceilingShape.setBounds (C::shape, dialCentre - 11, 64, 22);
    }

    //==============================================================================
    SlotMatrix::SlotMatrix (Apvts& apvts)
    {
        static_assert (params::numSlots == 4);

        for (int n = 0; n < params::numSlots; ++n)
        {
            rows[(size_t) n] = std::make_unique<SlotRow> (apvts, n + 1);
            addAndMakeVisible (*rows[(size_t) n]);
        }
    }

    void SlotMatrix::paint (juce::Graphics& g)
    {
        using C = SlotRow::Columns;
        const auto caption = [&g] (int from, int to, const juce::String& text) {
            drawCaption (g, { from + 2, 0, to - from - 2, captionHeight }, text, colours::dimText);
        };

        caption (C::read, C::link - 4, "READ");
        caption (C::inject, C::output - 12, "INJECT");
        caption (C::output, C::ceiling - 12, "OUTPUT");
        caption (C::ceiling, C::width - 8, "CEILING");
    }

    void SlotMatrix::resized()
    {
        auto area = getLocalBounds().withTrimmedTop (captionHeight);

        for (auto& row : rows)
        {
            row->setBounds (area.removeFromTop (SlotRow::height));
            area.removeFromTop (rowGap);
        }
    }
}
