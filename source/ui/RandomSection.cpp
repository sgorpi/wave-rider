/*  Wave Rider — the editor's randomise section
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "RandomSection.h"

#include "OceanLookAndFeel.h"

namespace ui
{
    RandomSection::RandomSection (Randomiser& r)
        : Section ("Random"),
          randomiser (r)
    {
        setAccent (*this, colours::slot (2));

        randomiseButton.setTooltip ("Randomises the ticked groups in the ticked slots by the amount.");
        randomiseButton.onClick = [this] {
            randomiser.apply();
            refresh();
        };

        undoButton.setTooltip ("Restores the values from before the last Randomise.");
        undoButton.onClick = [this] {
            randomiser.undo();
            refresh();
        };

        amountLabel.setJustificationType (juce::Justification::centred);
        amountLabel.setFont (juce::FontOptions (11.0f));
        amountSlider.setRange (0.0, 100.0, 1.0);
        amountSlider.setTextValueSuffix (" %");
        amountSlider.setDoubleClickReturnValue (true, (double) Randomiser::Settings().amountPercent);
        amountSlider.setTooltip ("How far each value moves towards a random one. 100 % is fully random.");
        amountSlider.onValueChange = [this] { storeSettings(); };

        for (int g = 0; g < Randomiser::numGroups; ++g)
        {
            auto& toggle = groupToggles[(size_t) g];
            toggle.setButtonText (Randomiser::getName ((Randomiser::Group) g));

            if (Randomiser::isSlotGroup ((Randomiser::Group) g))
                toggle.setTooltip ("Changes only the ticked slots.");

            toggle.onClick = [this] { storeSettings(); };
            addAndMakeVisible (toggle);
        }

        for (int s = 0; s < params::numSlots; ++s)
        {
            auto& toggle = slotToggles[(size_t) s];
            toggle.setButtonText (juce::String (s + 1));
            toggle.setTooltip ("Slot groups only change the ticked slots.");
            setAccent (toggle, colours::slot (s));
            toggle.onClick = [this] { storeSettings(); };
            addAndMakeVisible (toggle);
        }

        allToggle.setTooltip ("Ticks or clears every group.");
        allToggle.onClick = [this] {
            for (auto& toggle : groupToggles)
                toggle.setToggleState (allToggle.getToggleState(), juce::dontSendNotification);

            storeSettings();
        };

        slotsLabel.setJustificationType (juce::Justification::centredRight);
        slotsLabel.setFont (juce::FontOptions (11.0f));
        slotsLabel.setColour (juce::Label::textColourId, colours::dimText);

        for (auto* c : std::initializer_list<juce::Component*> { &randomiseButton, &undoButton, &amountLabel, &amountSlider, &allToggle, &slotsLabel })
            addAndMakeVisible (c);

        refresh();
    }

    void RandomSection::storeSettings()
    {
        Randomiser::Settings settings;
        settings.amountPercent = (float) amountSlider.getValue();

        for (size_t g = 0; g < groupToggles.size(); ++g)
            settings.groups[g] = groupToggles[g].getToggleState();

        for (size_t s = 0; s < slotToggles.size(); ++s)
            settings.slots[s] = slotToggles[s].getToggleState();

        randomiser.setSettings (settings);
        allToggle.setToggleState (settings.groups.all(), juce::dontSendNotification);
    }

    void RandomSection::refresh()
    {
        const auto settings = randomiser.getSettings();

        amountSlider.setValue (settings.amountPercent, juce::dontSendNotification);

        for (size_t g = 0; g < groupToggles.size(); ++g)
            groupToggles[g].setToggleState (settings.groups[g], juce::dontSendNotification);

        for (size_t s = 0; s < slotToggles.size(); ++s)
            slotToggles[s].setToggleState (settings.slots[s], juce::dontSendNotification);

        allToggle.setToggleState (settings.groups.all(), juce::dontSendNotification);
        undoButton.setEnabled (randomiser.canUndo());
    }

    void RandomSection::resized()
    {
        auto area = getContentBounds();

        // Left: the buttons and the amount.
        auto left = area.removeFromLeft (92);
        randomiseButton.setBounds (left.removeFromTop (26));
        left.removeFromTop (6);
        undoButton.setBounds (left.removeFromTop (22).reduced (10, 0));
        left.removeFromTop (4);
        amountLabel.setBounds (left.removeFromTop (13));
        amountSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, left.getWidth(), 15);
        amountSlider.setBounds (left.withSizeKeepingCentre (left.getWidth(), juce::jmin (left.getHeight(), 70)));

        area.removeFromLeft (10);

        // Right: the groups in two columns, then All and the slots.
        constexpr int rows = (Randomiser::numGroups + 1) / 2;
        auto bottom = area.removeFromBottom (20);
        const auto rowHeight = area.getHeight() / rows;
        auto columnA = area.removeFromLeft (area.getWidth() / 2);
        auto columnB = area;

        for (int g = 0; g < Randomiser::numGroups; ++g)
        {
            auto& column = g < rows ? columnA : columnB;
            groupToggles[(size_t) g].setBounds (column.removeFromTop (rowHeight));
        }

        allToggle.setBounds (bottom.removeFromLeft (columnB.getX() - columnA.getX()));
        slotsLabel.setBounds (bottom.removeFromLeft (38));
        bottom.removeFromLeft (4);
        const auto slotWidth = bottom.getWidth() / params::numSlots;

        for (auto& toggle : slotToggles)
            toggle.setBounds (bottom.removeFromLeft (slotWidth));
    }
}
