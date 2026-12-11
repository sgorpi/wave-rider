/*  Wave Rider — the slider inside a knob: drag, fine drag, wheel, type a value
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "KnobSlider.h"

namespace ui
{
    KnobSlider::KnobSlider()
        : juce::Slider (RotaryHorizontalVerticalDrag, TextBoxBelow)
    {
        // The mouse handling is our own; this keeps JUCE's velocity-mode
        // swap on Ctrl, Alt or Cmd off in any case.
        setVelocityModeParameters (1.0, 1, 0.0, false);
        setTextBoxIsEditable (false);

        wheelRun.onBegin = [this] { wheelGesture = std::make_unique<ScopedDragNotification> (*this); };
        wheelRun.onEnd = [this] { wheelGesture.reset(); };
    }

    void KnobSlider::endGestures()
    {
        wheelRun.end();
        gesture.reset();
    }

    bool KnobSlider::isFine (const juce::ModifierKeys& mods) noexcept
    {
        return mods.isCommandDown() || mods.isShiftDown();
    }

    double KnobSlider::pixelsForFullDrag (const juce::ModifierKeys& mods) noexcept
    {
        return isFine (mods) ? pixelsForFullRange * wheel::current().fine : pixelsForFullRange;
    }

    juce::Label* KnobSlider::getValueBox() const
    {
        for (auto* child : getChildren())
            if (auto* label = dynamic_cast<juce::Label*> (child))
                return label;

        return nullptr;
    }

    void KnobSlider::lookAndFeelChanged()
    {
        juce::Slider::lookAndFeelChanged();

        // The value box is made anew here. Clicks on it come to the slider,
        // which opens the value entry.
        if (auto* box = getValueBox())
            box->setInterceptsMouseClicks (false, false);
    }

    void KnobSlider::openValueEntry()
    {
        const auto* box = getValueBox();
        valueEntry.open (*this, box != nullptr ? box->getBounds() : getLocalBounds().removeFromBottom (15));
    }

    void KnobSlider::mouseDown (const juce::MouseEvent& e)
    {
        pressed = isEnabled() && !e.mods.isPopupMenu();

        if (!pressed)
            return;

        // A drag is a gesture of its own.
        wheelRun.end();

        const auto position = e.getEventRelativeTo (this).position;
        const auto* box = getValueBox();
        const auto onValueLine = box != nullptr && box->getBounds().toFloat().contains (position);

        moved = false;
        clickOpensEntry = onValueLine || isFine (e.mods);
        lastPosition = position;
        dragProportion = valueToProportionOfLength (getValue());
    }

    void KnobSlider::mouseDrag (const juce::MouseEvent& e)
    {
        if (!pressed)
            return;

        // A small wobble during a click is not a drag.
        if (!moved)
        {
            if (!e.mouseWasDraggedSinceMouseDown())
                return;

            moved = true;
            gesture = std::make_unique<ScopedDragNotification> (*this);
        }

        const auto position = e.getEventRelativeTo (this).position;
        const auto pixels = (position.x - lastPosition.x) - (position.y - lastPosition.y);
        lastPosition = position;

        dragProportion = juce::jlimit (0.0, 1.0, dragProportion + (double) pixels / pixelsForFullDrag (e.mods));
        setValue (proportionOfLengthToValue (dragProportion), juce::sendNotificationSync);
    }

    void KnobSlider::mouseUp (const juce::MouseEvent&)
    {
        if (!pressed)
            return;

        pressed = false;

        if (moved)
            gesture.reset();
        else if (clickOpensEntry)
            openValueEntry();
    }

    void KnobSlider::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
    {
        if (!isEnabled() || !wheelKind.has_value())
        {
            juce::Component::mouseWheelMove (e, details); // to the parent
            return;
        }

        // Not while a button is down or a value is being typed.
        if (pressed || e.mods.isAnyMouseButtonDown() || valueEntry.isOpen())
            return;

        const auto notches = wheelRun.add (e, details);

        if (notches == 0)
            return;

        const auto value = getValue();
        auto next = wheel::step (*wheelKind, value, notches, isFine (e.mods), getRange());

        // A stepped range (a whole-number knob) moves at least one interval.
        if (const auto interval = getInterval(); interval > 0.0)
            next = juce::jlimit (getMinimum(), getMaximum(), value + juce::jmax (interval, std::abs (next - value)) * (notches > 0 ? 1.0 : -1.0));

        setValue (next, juce::sendNotificationSync);
    }
}
