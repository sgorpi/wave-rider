/*  Wave Rider — the randomiser's buttons and its options call-out
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "RandomControls.h"

#include "OceanLookAndFeel.h"

namespace ui
{
    RandomOptions::RandomOptions (Randomiser& r)
        : randomiser (r)
    {
        setAccent (*this, colours::slot (2));

        // It sits in a modal call-out: a value entry outside it would be blocked.
        ValueEntry::markAsPopupLayer (*this);

        amountLabel.setJustificationType (juce::Justification::centred);
        amountLabel.setFont (juce::FontOptions (11.0f));
        amountSlider.setRange (0.0, 100.0, 1.0);
        amountSlider.setWheelKind (wheel::Kind::percent); // whole percent: the wheel steps by at least the interval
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

        for (auto* c : std::initializer_list<juce::Component*> { &amountLabel, &amountSlider, &allToggle })
            addAndMakeVisible (c);

        setSize (width, height);
        refresh();
    }

    void RandomOptions::storeSettings()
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

    void RandomOptions::refresh()
    {
        const auto settings = randomiser.getSettings();

        amountSlider.setValue (settings.amountPercent, juce::dontSendNotification);

        for (size_t g = 0; g < groupToggles.size(); ++g)
            groupToggles[g].setToggleState (settings.groups[g], juce::dontSendNotification);

        for (size_t s = 0; s < slotToggles.size(); ++s)
            slotToggles[s].setToggleState (settings.slots[s], juce::dontSendNotification);

        allToggle.setToggleState (settings.groups.all(), juce::dontSendNotification);
    }

    void RandomOptions::parentHierarchyChanged()
    {
        // It joins the editor only when the call-out opens, after the editor
        // set its look; without this the slider keeps a text box in the
        // default look.
        sendLookAndFeelChange();
    }

    void RandomOptions::paint (juce::Graphics& g)
    {
        drawCaption (g, slotGroupsCaption, "SLOT GROUPS", colours::dimText);
        drawCaption (g, globalGroupsCaption, "GLOBAL GROUPS", colours::dimText);
        drawCaption (g, slotsCaption, "SLOTS", colours::dimText);
    }

    void RandomOptions::resized()
    {
        constexpr int captionHeight = 16;
        constexpr int rowHeight = 18;
        constexpr int gap = 14;

        auto area = getLocalBounds().reduced (2);

        // The amount, and under it the slots that slot groups change.
        auto left = area.removeFromLeft (knobSize::mainWidth + 16);
        area.removeFromLeft (gap);
        amountLabel.setBounds (left.removeFromTop (13));
        amountSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, true, left.getWidth(), 15);
        amountSlider.setBounds (left.removeFromTop (knobSize::height - 13).withSizeKeepingCentre (knobSize::mainWidth, knobSize::height - 13));
        left.removeFromTop (8);
        slotsCaption = left.removeFromTop (captionHeight);

        for (int row = 0; row < 2; ++row)
        {
            auto line = left.removeFromTop (rowHeight);

            for (int column = 0; column < 2; ++column)
                slotToggles[(size_t) (row * 2 + column)].setBounds (line.removeFromLeft (left.getWidth() / 2));
        }

        // Slot groups, then global groups and All.
        auto slotColumn = area.removeFromLeft ((area.getWidth() - gap) / 2);
        area.removeFromLeft (gap);
        auto globalColumn = area;

        slotGroupsCaption = slotColumn.removeFromTop (captionHeight);
        globalGroupsCaption = globalColumn.removeFromTop (captionHeight);

        for (int g = 0; g < Randomiser::numGroups; ++g)
        {
            auto& column = Randomiser::isSlotGroup ((Randomiser::Group) g) ? slotColumn : globalColumn;
            groupToggles[(size_t) g].setBounds (column.removeFromTop (rowHeight));
        }

        globalColumn.removeFromTop (8);
        allToggle.setBounds (globalColumn.removeFromTop (rowHeight));
    }

    //==============================================================================
    void RandomControls::RandomiseButton::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            if (onRightClick != nullptr)
                onRightClick();

            return;
        }

        juce::TextButton::mouseDown (e);
    }

    void RandomControls::RandomiseButton::mouseUp (const juce::MouseEvent& e)
    {
        if (!e.mods.isPopupMenu())
            juce::TextButton::mouseUp (e);
    }

    RandomControls::RandomControls (Randomiser& r, juce::Component& parent)
        : randomiser (r),
          popupParent (parent),
          optionsButton ("Randomiser options", glyphs::chevronDown),
          options (r)
    {
        setAccent (*this, colours::slot (2));

        randomiseButton.setTooltip ("Randomises the ticked groups in the ticked slots by the amount. Right click for the options.");
        randomiseButton.onClick = [this] {
            randomiser.apply();
            refresh();
        };
        randomiseButton.onRightClick = [this] { openOptions(); };

        optionsButton.setTooltip ("What Randomise changes, and by how much.");
        optionsButton.onClick = [this] { openOptions(); };

        undoButton.setTooltip ("Restores the values from before the last Randomise.");
        undoButton.onClick = [this] {
            randomiser.undo();
            refresh();
        };

        for (auto* c : std::initializer_list<juce::Component*> { &randomiseButton, &optionsButton, &undoButton })
            addAndMakeVisible (c);

        refresh();
    }

    RandomControls::~RandomControls()
    {
        callOut.reset();
    }

    void RandomControls::openOptions()
    {
        if (callOut != nullptr)
            return;

        options.refresh();
        const auto target = popupParent.getLocalArea (&optionsButton, optionsButton.getLocalBounds());
        callOut = std::make_unique<juce::CallOutBox> (options, target, &popupParent);

        // A click outside ends the modal state; the box goes once that is done.
        callOut->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<RandomControls> (this)] (int) {
            if (safe != nullptr)
                safe->callOut.reset();
        }),
            false);
    }

    void RandomControls::closeOptions()
    {
        if (callOut != nullptr)
            callOut->exitModalState (0);
    }

    void RandomControls::refresh()
    {
        options.refresh();
        undoButton.setEnabled (randomiser.canUndo());
    }

    void RandomControls::resized()
    {
        auto area = getLocalBounds();
        undoButton.setBounds (area.removeFromRight (50));
        area.removeFromRight (4);
        optionsButton.setBounds (area.removeFromRight (22));
        area.removeFromRight (2);
        randomiseButton.setBounds (area);
    }
}
