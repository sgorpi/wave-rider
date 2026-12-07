/*  Wave Rider — colours and look and feel of the editor
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "OceanLookAndFeel.h"

namespace ui
{
    juce::Colour OceanLookAndFeel::accentOf (const juce::Component& component)
    {
        for (auto* c = &component; c != nullptr; c = c->getParentComponent())
            if (const auto* value = c->getProperties().getVarPointer (accentProperty))
                return juce::Colour ((juce::uint32) (juce::int64) *value);

        return colours::foam;
    }

    OceanLookAndFeel::OceanLookAndFeel()
    {
        using namespace colours;

        setColour (juce::ResizableWindow::backgroundColourId, depthBottom);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, foam.withAlpha (0.4f));
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::backgroundColourId, controlFill);
        setColour (juce::TextEditor::highlightColourId, foam.withAlpha (0.4f));
        setColour (juce::TextEditor::outlineColourId, controlOutline);
        setColour (juce::TextEditor::focusedOutlineColourId, foam);
        setColour (juce::CaretComponent::caretColourId, foam);

        setColour (juce::ComboBox::backgroundColourId, controlFill);
        setColour (juce::ComboBox::outlineColourId, controlOutline);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, dimText);
        setColour (juce::ComboBox::focusedOutlineColourId, foam);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0a2a47));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, foam.withAlpha (0.35f));
        setColour (juce::PopupMenu::highlightedTextColourId, pearl);

        setColour (juce::TextButton::buttonColourId, controlFill);
        setColour (juce::TextButton::buttonOnColourId, foam);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, depthBottom);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, foam);
        setColour (juce::ToggleButton::tickDisabledColourId, dimText);

        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff0a2a47));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, controlOutline);
    }

    void OceanLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
    {
        const auto accent = accentOf (slider);
        const auto alpha = slider.isEnabled() ? 1.0f : 0.35f;
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const auto centre = bounds.getCentre();
        const auto arcWidth = juce::jmax (2.0f, radius * 0.13f);
        const auto arcRadius = radius - arcWidth / 2.0f;
        const auto angle = startAngle + sliderPos * (endAngle - startAngle);

        // Track and value arc. A range that spans zero draws its arc from zero.
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (colours::knobTrack.withMultipliedAlpha (alpha));
        g.strokePath (track, { arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

        auto fromAngle = startAngle;
        const auto range = slider.getRange();

        if (range.getStart() < 0.0 && range.getEnd() > 0.0)
            fromAngle = startAngle + (float) slider.valueToProportionOfLength (0.0) * (endAngle - startAngle);

        if (slider.isEnabled() && std::abs (angle - fromAngle) > 0.001f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, juce::jmin (fromAngle, angle), juce::jmax (fromAngle, angle), true);
            g.setColour (accent);
            g.strokePath (value, { arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        }

        // Pearl body.
        const auto bodyRadius = radius - arcWidth * 2.2f;

        if (bodyRadius <= 2.0f)
            return;

        const auto body = juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f).withCentre (centre);
        g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
        g.fillEllipse (body.translated (0.0f, bodyRadius * 0.08f).expanded (1.0f));

        juce::ColourGradient gradient (colours::pearl, centre.x - bodyRadius * 0.4f, centre.y - bodyRadius * 0.5f,
            colours::pearlShade, centre.x + bodyRadius * 0.5f, centre.y + bodyRadius * 0.8f, true);
        gradient.multiplyOpacity (alpha);
        g.setGradientFill (gradient);
        g.fillEllipse (body);

        // Pointer.
        juce::Path pointer;
        const auto pointerLength = bodyRadius * 0.62f;
        const auto pointerWidth = juce::jmax (2.0f, bodyRadius * 0.16f);
        pointer.addRoundedRectangle (-pointerWidth / 2.0f, -bodyRadius + bodyRadius * 0.14f, pointerWidth, pointerLength, pointerWidth / 2.0f);
        g.setColour (colours::depthBottom.withMultipliedAlpha (alpha));
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
    }

    void OceanLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool isHighlighted, bool isDown)
    {
        const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        const auto corner = juce::jmin (6.0f, bounds.getHeight() / 2.0f);
        const auto on = button.getToggleState() || isPrimary (button);
        const auto accent = accentOf (button);

        auto fill = on ? accent : colours::controlFill;

        if (isDown)
            fill = fill.brighter (0.15f);
        else if (isHighlighted)
            fill = fill.brighter (0.08f);

        if (! button.isEnabled())
            fill = fill.withMultipliedAlpha (0.4f);

        g.setColour (fill);
        g.fillRoundedRectangle (bounds, corner);
        g.setColour (on ? accent.brighter (0.2f) : colours::controlOutline);
        g.drawRoundedRectangle (bounds, corner, 1.0f);
    }

    void OceanLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
    {
        const auto on = button.getToggleState() || isPrimary (button);
        auto colour = on ? colours::depthBottom : colours::text;

        if (! button.isEnabled())
            colour = colour.withMultipliedAlpha (0.45f);

        g.setColour (colour);
        g.setFont (getTextButtonFont (button, button.getHeight()));
        g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
    }

    void OceanLookAndFeel::drawTickBox (juce::Graphics& g, juce::Component& component, float x, float y, float w, float h, bool ticked, bool isEnabled, bool isHighlighted, bool)
    {
        const auto box = juce::Rectangle<float> (x, y, w, h).reduced (0.5f);
        const auto accent = accentOf (component);

        g.setColour (isHighlighted ? colours::controlFill.brighter (0.1f) : colours::controlFill);
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (colours::controlOutline);
        g.drawRoundedRectangle (box, 3.0f, 1.0f);

        if (ticked)
        {
            g.setColour (isEnabled ? accent : colours::dimText);
            g.fillRoundedRectangle (box.reduced (box.getWidth() * 0.22f), 2.0f);
        }
    }

    void OceanLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
    {
        const auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        const auto alpha = box.isEnabled() ? 1.0f : 0.4f;

        g.setColour (colours::controlFill.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour ((box.hasKeyboardFocus (true) ? accentOf (box) : colours::controlOutline).withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

        // A small chevron on the right.
        const auto arrowSize = juce::jmin (8.0f, (float) height * 0.35f);
        const auto centre = juce::Point<float> ((float) width - arrowSize - 4.0f, (float) height / 2.0f);
        juce::Path chevron;
        chevron.startNewSubPath (centre.x - arrowSize / 2.0f, centre.y - arrowSize / 4.0f);
        chevron.lineTo (centre.x, centre.y + arrowSize / 4.0f);
        chevron.lineTo (centre.x + arrowSize / 2.0f, centre.y - arrowSize / 4.0f);
        g.setColour (colours::dimText.withMultipliedAlpha (alpha));
        g.strokePath (chevron, juce::PathStrokeType (1.5f));
    }

    juce::Font OceanLookAndFeel::getComboBoxFont (juce::ComboBox& box)
    {
        return juce::Font (juce::FontOptions (juce::jmin (13.0f, (float) box.getHeight() * 0.62f)));
    }

    void OceanLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
    {
        label.setBounds (4, 1, box.getWidth() - 18, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centredLeft);
    }

    juce::Font OceanLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
    {
        return juce::Font (juce::FontOptions (juce::jmin (13.0f, (float) buttonHeight * 0.6f)).withStyle ("Bold"));
    }

    juce::Label* OceanLookAndFeel::createSliderTextBox (juce::Slider& slider)
    {
        auto* label = LookAndFeel_V4::createSliderTextBox (slider);
        label->setFont (juce::Font (juce::FontOptions (10.5f)));
        label->setColour (juce::Label::textColourId, colours::dimText);
        label->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        label->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        label->setColour (juce::Label::outlineWhenEditingColourId, colours::foam);
        return label;
    }

    void OceanLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
    {
        const auto colour = (isMouseOver || isMouseDragging) ? colours::foam : colours::dimText.withAlpha (0.6f);
        g.setColour (colour);

        for (float i = 0.3f; i < 1.0f; i += 0.3f)
            g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.5f);
    }

    void OceanLookAndFeel::drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& path, juce::Image&)
    {
        // A shadow, then the panel colour, opaque: it lies over controls.
        juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 10, { 0, 3 }).drawForPath (g, path);
        g.setColour (juce::Colour (0xff0a2a47));
        g.fillPath (path);
        g.setColour (colours::controlOutline);
        g.strokePath (path, juce::PathStrokeType (1.2f));
    }
}
