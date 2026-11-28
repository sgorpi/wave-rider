/*  Wave Rider — editor building blocks: knobs, choices, toggles, sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "Controls.h"

#include "OceanLookAndFeel.h"

namespace ui
{
    namespace
    {
        juce::RangedAudioParameter& parameter (Apvts& apvts, const juce::String& paramId)
        {
            auto* p = apvts.getParameter (paramId);
            jassert (p != nullptr); // an ID that is not in Parameters.cpp
            return *p;
        }

        // The box must hold the choices before the attachment selects one.
        juce::ComboBox& filled (juce::ComboBox& box, Apvts& apvts, const juce::String& paramId)
        {
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&parameter (apvts, paramId)))
                box.addItemList (choice->choices, 1);

            return box;
        }

        juce::Font captionFont()
        {
            return juce::Font (juce::FontOptions (11.0f));
        }
    }

    void setAccent (juce::Component& component, juce::Colour accent)
    {
        component.getProperties().set (OceanLookAndFeel::accentProperty, (juce::int64) accent.getARGB());
        component.repaint();
    }

    //==============================================================================
    Knob::Knob (Apvts& apvts, const juce::String& paramId, const juce::String& name)
        : attachment (apvts, paramId, slider)
    {
        setComponentID (paramId);

        label.setText (name, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (captionFont());
        label.setColour (juce::Label::textColourId, colours::text);
        label.setInterceptsMouseClicks (false, false);

        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 15);
        slider.setPopupDisplayEnabled (false, false, nullptr);
        slider.setDoubleClickReturnValue (true, (double) parameter (apvts, paramId).convertFrom0to1 (parameter (apvts, paramId).getDefaultValue()));
        slider.setTooltip (parameter (apvts, paramId).getName (64));

        const auto unit = parameter (apvts, paramId).getLabel();

        if (unit == "%")
            slider.setTextValueSuffix (unit);
        else if (unit.isNotEmpty())
            slider.setTextValueSuffix (" " + unit);

        addAndMakeVisible (label);
        addAndMakeVisible (slider);
    }

    void Knob::resized()
    {
        auto area = getLocalBounds();
        label.setBounds (area.removeFromTop (13));
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, area.getWidth(), 15);
        slider.setBounds (area);
    }

    //==============================================================================
    Choice::Choice (Apvts& apvts, const juce::String& paramId, const juce::String& name)
        : attachment (apvts, paramId, filled (box, apvts, paramId))
    {
        setComponentID (paramId);

        label.setText (name, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centredLeft);
        label.setFont (captionFont());
        label.setColour (juce::Label::textColourId, colours::text);
        label.setInterceptsMouseClicks (false, false);
        box.setTooltip (parameter (apvts, paramId).getName (64));

        addAndMakeVisible (label);
        addAndMakeVisible (box);
    }

    void Choice::setLabelHeight (int height)
    {
        labelHeight = height;
        label.setVisible (height > 0);
        resized();
    }

    void Choice::resized()
    {
        auto area = getLocalBounds();
        label.setBounds (area.removeFromTop (labelHeight));
        box.setBounds (area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 22)));
    }

    //==============================================================================
    Toggle::Toggle (Apvts& apvts, const juce::String& paramId, const juce::String& buttonText)
        : juce::TextButton (buttonText),
          attachment (apvts, paramId, *this)
    {
        setComponentID (paramId);
        setClickingTogglesState (true);
        setTooltip (parameter (apvts, paramId).getName (64));
    }

    //==============================================================================
    ParameterWatcher::ParameterWatcher (Apvts& apvts, const juce::String& paramId, std::function<void (float)> onChange)
        : attachment (parameter (apvts, paramId), std::move (onChange), nullptr)
    {
        attachment.sendInitialUpdate();
    }

    //==============================================================================
    Section::Section (const juce::String& sectionTitle)
        : title (sectionTitle)
    {
    }

    void Section::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (colours::panel);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (colours::panelOutline);
        g.drawRoundedRectangle (bounds, 8.0f, 1.0f);

        g.setColour (OceanLookAndFeel::accentOf (*this));
        g.setFont (juce::Font (juce::FontOptions (12.5f)).boldened());
        g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (titleHeight).reduced (10, 0), juce::Justification::centredLeft);
    }

    juce::Rectangle<int> Section::getContentBounds() const
    {
        return getLocalBounds().withTrimmedTop (titleHeight).reduced (8, 4);
    }

    juce::Rectangle<int> Section::getTitleBarRight (int width) const
    {
        return getLocalBounds().removeFromTop (titleHeight).reduced (8, 3).removeFromRight (width);
    }

    void drawCaption (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text, juce::Colour colour)
    {
        g.setColour (colour);
        g.setFont (captionFont().boldened());
        g.drawText (text, area, juce::Justification::centredLeft);

        const auto textWidth = juce::GlyphArrangement::getStringWidthInt (captionFont().boldened(), text);
        const auto lineY = (float) area.getCentreY();
        g.setColour (colour.withAlpha (0.3f));
        g.drawLine ((float) (area.getX() + textWidth + 6), lineY, (float) area.getRight(), lineY, 1.0f);
    }
}
