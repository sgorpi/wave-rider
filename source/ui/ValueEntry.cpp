/*  Wave Rider — a text field over a knob, to type a value
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ValueEntry.h"

#include "OceanLookAndFeel.h"

namespace ui
{
    namespace
    {
        const juce::Identifier popupLayerProperty { "popupLayer" };

        constexpr int minWidth = 60;
        constexpr int height = 19;

        juce::Component& popupLayerOf (juce::Component& component)
        {
            for (auto* c = component.getParentComponent(); c != nullptr; c = c->getParentComponent())
                if (c->getProperties()[popupLayerProperty])
                    return *c;

            return *component.getTopLevelComponent();
        }

        // A sign, then a digit, a decimal point and a digit, or "inf".
        bool startsWithNumber (juce::String text)
        {
            text = text.trim();

            if (text.startsWithChar ('-') || text.startsWithChar ('+'))
                text = text.substring (1).trimStart();

            if (text.startsWithIgnoreCase ("inf"))
                return true;

            if (text.startsWithChar ('.'))
                text = text.substring (1);

            return juce::CharacterFunctions::isDigit (text[0]);
        }
    }

    ValueEntry::ValueEntry()
    {
        setFont (juce::FontOptions (12.0f));
        setJustification (juce::Justification::centred);
        setIndents (2, 2);
        setSelectAllWhenFocused (true);
        setPopupMenuEnabled (false);
        setTitle ("Value");
    }

    ValueEntry::~ValueEntry()
    {
        juce::Desktop::getInstance().removeGlobalMouseListener (&outsideClick);
    }

    void ValueEntry::markAsPopupLayer (juce::Component& component)
    {
        component.getProperties().set (popupLayerProperty, true);
    }

    void ValueEntry::open (juce::Slider& target, juce::Rectangle<int> area)
    {
        close();
        slider = &target;

        auto& layer = popupLayerOf (target);
        layer.addAndMakeVisible (this);
        toFront (false);

        const auto shown = layer.getLocalArea (&target, area);
        setBounds (shown.withSizeKeepingCentre (juce::jmax (shown.getWidth(), minWidth), height).constrainedWithin (layer.getLocalBounds()));
        setColour (focusedOutlineColourId, OceanLookAndFeel::accentOf (target));

        setText (valueText (target), false);
        selectAll();

        juce::Desktop::getInstance().addGlobalMouseListener (&outsideClick);
        focus.request (*this);
    }

    void ValueEntry::apply()
    {
        if (slider == nullptr)
            return;

        if (const auto value = parse (*slider, getText()); value.has_value() && !juce::exactlyEqual (*value, slider->getValue()))
        {
            const juce::Slider::ScopedDragNotification gesture (*slider);
            slider->setValue (*value, juce::sendNotificationSync);
        }

        close();
    }

    void ValueEntry::cancel()
    {
        close();
    }

    void ValueEntry::close()
    {
        if (slider == nullptr)
            return;

        slider = nullptr;
        focus.stop();
        juce::Desktop::getInstance().removeGlobalMouseListener (&outsideClick);
        setVisible (false);

        if (auto* parent = getParentComponent())
            parent->removeChildComponent (this);
    }

    std::optional<double> ValueEntry::parse (juce::Slider& target, const juce::String& text)
    {
        if (!startsWithNumber (text))
            return std::nullopt;

        const auto value = target.getValueFromText (text.trim().replaceCharacter (',', '.'));

        if (std::isnan (value))
            return std::nullopt;

        return juce::jlimit (target.getMinimum(), target.getMaximum(), value);
    }

    juce::String ValueEntry::valueText (juce::Slider& target)
    {
        auto text = target.getTextFromValue (target.getValue());
        const auto suffix = target.getTextValueSuffix();

        if (suffix.isNotEmpty() && text.endsWith (suffix))
            text = text.dropLastCharacters (suffix.length());

        return text.trim();
    }

    bool ValueEntry::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::returnKey)
        {
            apply();
            return true;
        }

        if (key == juce::KeyPress::escapeKey)
        {
            cancel();
            return true;
        }

        return juce::TextEditor::keyPressed (key);
    }

    void ValueEntry::mouseDown (const juce::MouseEvent& e)
    {
        juce::TextEditor::mouseDown (e);
        focus.request (*this);
    }

    void ValueEntry::OutsideClick::mouseDown (const juce::MouseEvent& e)
    {
        if (e.eventComponent != &entry && !entry.isParentOf (e.eventComponent))
            entry.apply();
    }
}
