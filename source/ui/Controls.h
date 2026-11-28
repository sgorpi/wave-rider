/*  Wave Rider — editor building blocks: knobs, choices, toggles, sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

/*  The building blocks of the editor. Each control owns its attachment and
    carries the parameter ID as its component ID, so the tests can find the
    control of every parameter.
*/
namespace ui
{
    using Apvts = juce::AudioProcessorValueTreeState;

    /** Sets a component's accent colour (read by OceanLookAndFeel), for it and its children. */
    void setAccent (juce::Component& component, juce::Colour accent);

    /** A rotary knob with its name above and its value below. */
    class Knob : public juce::Component
    {
    public:
        Knob (Apvts& apvts, const juce::String& paramId, const juce::String& name);

        juce::Slider& getSlider() noexcept { return slider; }
        void resized() override;

    private:
        juce::Label label;
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        Apvts::SliderAttachment attachment;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
    };

    /** A choice parameter as a drop-down, with its name above. */
    class Choice : public juce::Component
    {
    public:
        Choice (Apvts& apvts, const juce::String& paramId, const juce::String& name);

        juce::ComboBox& getBox() noexcept { return box; }
        void resized() override;

        /** Height of the name above the box; 0 hides it. */
        void setLabelHeight (int height);

    private:
        juce::Label label;
        juce::ComboBox box;
        int labelHeight = 14;
        Apvts::ComboBoxAttachment attachment;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Choice)
    };

    /** A bool parameter as a button that lights up while on. */
    class Toggle : public juce::TextButton
    {
    public:
        Toggle (Apvts& apvts, const juce::String& paramId, const juce::String& buttonText);

    private:
        Apvts::ButtonAttachment attachment;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Toggle)
    };

    /** Calls back on the message thread whenever a parameter changes, and
        once straight away. For showing and hiding controls; the controls
        themselves follow their parameters through their attachments. */
    class ParameterWatcher
    {
    public:
        ParameterWatcher (Apvts& apvts, const juce::String& paramId, std::function<void (float)> onChange);

    private:
        juce::ParameterAttachment attachment;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterWatcher)
    };

    /** A rounded panel with a title. Lay the children out in getContentBounds(). */
    class Section : public juce::Component
    {
    public:
        static constexpr int titleHeight = 22;

        explicit Section (const juce::String& title);

        void paint (juce::Graphics&) override;
        juce::Rectangle<int> getContentBounds() const;

        /** Space on the right of the title bar, for small controls. */
        juce::Rectangle<int> getTitleBarRight (int width) const;

    private:
        juce::String title;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Section)
    };

    /** Draws a small caption, as used above groups of knobs inside a section. */
    void drawCaption (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text, juce::Colour colour);
}
