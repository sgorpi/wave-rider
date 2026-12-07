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

        juce::Colour glyphColour (const juce::Button& button)
        {
            const auto colour = button.getToggleState() ? colours::depthBottom : colours::text;
            return button.isEnabled() ? colour : colour.withMultipliedAlpha (0.45f);
        }
    }

    void setAccent (juce::Component& component, juce::Colour accent)
    {
        component.getProperties().set (OceanLookAndFeel::accentProperty, (juce::int64) accent.getARGB());
        component.repaint();
    }

    //==============================================================================
    Knob::Knob (Apvts& apvts, const juce::String& paramId, const juce::String& name, Size knobSize)
        : size (knobSize),
          attachment (apvts, paramId, slider)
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
        constexpr int labelHeight = 13;
        constexpr int valueHeight = 15;

        auto area = getLocalBounds();
        label.setBounds (area.removeFromTop (labelHeight));
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, area.getWidth(), valueHeight);

        // A depth dial sits low in the space a main dial would take, so the
        // value below it is on the same line.
        if (size == Size::depth)
            area = area.removeFromBottom (juce::jmin (area.getHeight(), knobSize::depthDial + valueHeight));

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
        labelLeftWidth = 0;
        label.setVisible (height > 0);
        resized();
    }

    void Choice::setLabelOnLeft (int width)
    {
        labelLeftWidth = width;
        labelHeight = 0;
        label.setVisible (width > 0);
        label.setJustificationType (juce::Justification::centredRight);
        label.setColour (juce::Label::textColourId, colours::dimText);
        resized();
    }

    void Choice::resized()
    {
        auto area = getLocalBounds();

        if (labelLeftWidth > 0)
            label.setBounds (area.removeFromLeft (labelLeftWidth).withTrimmedRight (6));
        else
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

    void Toggle::setGlyph (Glyph newGlyph)
    {
        glyph = std::move (newGlyph);
        repaint();
    }

    void Toggle::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
    {
        if (glyph == nullptr)
        {
            juce::TextButton::paintButton (g, isHighlighted, isDown);
            return;
        }

        getLookAndFeel().drawButtonBackground (g, *this, colours::controlFill, isHighlighted, isDown);
        g.setColour (glyphColour (*this));
        glyph (g, getLocalBounds().toFloat().reduced (3.0f));
    }

    //==============================================================================
    GlyphButton::GlyphButton (const juce::String& buttonName, Glyph glyphToDraw)
        : juce::Button (buttonName),
          glyph (std::move (glyphToDraw))
    {
        setTooltip (buttonName);
    }

    void GlyphButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
    {
        getLookAndFeel().drawButtonBackground (g, *this, colours::controlFill, isHighlighted, isDown);
        g.setColour (glyphColour (*this));
        glyph (g, getLocalBounds().toFloat().reduced (3.0f));
    }

    //==============================================================================
    namespace glyphs
    {
        void expand (juce::Graphics& g, juce::Rectangle<float> area)
        {
            const auto box = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight()), juce::jmin (area.getWidth(), area.getHeight())).reduced (1.5f);
            const auto arm = box.getWidth() * 0.36f;
            juce::Path p;

            // An L at each corner.
            for (const auto corner : { box.getTopLeft(), box.getTopRight(), box.getBottomRight(), box.getBottomLeft() })
            {
                const auto dx = corner.x < box.getCentreX() ? arm : -arm;
                const auto dy = corner.y < box.getCentreY() ? arm : -arm;
                p.startNewSubPath (corner.x + dx, corner.y);
                p.lineTo (corner);
                p.lineTo (corner.x, corner.y + dy);
            }

            g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
        }

        void close (juce::Graphics& g, juce::Rectangle<float> area)
        {
            const auto size = juce::jmin (area.getWidth(), area.getHeight()) * 0.6f;
            const auto box = area.withSizeKeepingCentre (size, size);
            juce::Path p;
            p.startNewSubPath (box.getTopLeft());
            p.lineTo (box.getBottomRight());
            p.startNewSubPath (box.getTopRight());
            p.lineTo (box.getBottomLeft());
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }

        void chevronDown (juce::Graphics& g, juce::Rectangle<float> area)
        {
            const auto size = juce::jmin (8.0f, area.getWidth() * 0.7f);
            const auto centre = area.getCentre();
            juce::Path p;
            p.startNewSubPath (centre.x - size / 2.0f, centre.y - size / 4.0f);
            p.lineTo (centre.x, centre.y + size / 4.0f);
            p.lineTo (centre.x + size / 2.0f, centre.y - size / 4.0f);
            g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void link (juce::Graphics& g, juce::Rectangle<float> area)
        {
            // Two rounded links, overlapping, along the diagonal.
            const auto size = juce::jmin (area.getWidth(), area.getHeight());
            const auto centre = area.getCentre();
            const auto length = size * 0.62f;
            const auto width = size * 0.34f;
            const auto offset = size * 0.17f;
            const auto rotation = juce::AffineTransform::rotation (-juce::MathConstants<float>::pi / 4.0f);
            juce::Path p;

            for (const auto shift : { -offset, offset })
                p.addRoundedRectangle (-width / 2.0f, shift - length / 2.0f, width, length, width / 2.0f);

            g.strokePath (p, juce::PathStrokeType (1.6f), rotation.translated (centre));
        }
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
