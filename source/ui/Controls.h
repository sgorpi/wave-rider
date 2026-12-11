/*  Wave Rider — editor building blocks: knobs, choices, toggles, sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "KnobSlider.h"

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

    /** Sizes shared by every section, so knobs of one kind line up. */
    namespace knobSize
    {
        inline constexpr int mainWidth = 64; // a cell for every knob outside the modulation depths
        inline constexpr int depthWidth = 50; // a cell for a modulation depth
        inline constexpr int height = 70; // name, dial and value
        inline constexpr int mainDial = 42;
        inline constexpr int depthDial = 34;
    }

    /** A rotary knob with its name above and its value below. The mouse
        handling is KnobSlider's. */
    class Knob : public juce::Component
    {
      public:
        /** Main for every knob outside the modulation depths. A depth dial is
            smaller; its name and value stay on the same lines as a main
            knob's, so a row of mixed knobs reads straight across. */
        enum class Size {
            main,
            depth
        };

        Knob (Apvts& apvts, const juce::String& paramId, const juce::String& name, Size size = Size::main);
        ~Knob() override;

        KnobSlider& getSlider() noexcept { return slider; }
        Size getKnobSize() const noexcept { return size; }
        void resized() override;

        /** The wheel over the name turns the knob too. */
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

      private:
        Size size;
        juce::Label label;
        KnobSlider slider;
        Apvts::SliderAttachment attachment;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
    };

    /*  A drop-down that the mouse wheel moves by one item per notch: up is
        the item above. It stops at the ends. JUCE's own wheel handling
        needs several notches per item on some systems.
    */
    class WheelBox : public juce::ComboBox
    {
      public:
        WheelBox();

        /** Off: the wheel passes on to the parent. */
        void setWheelEnabled (bool enabled) noexcept { wheelEnabled = enabled; }

        /** Selects an item for the wheel. Unset: selects it with a change
            notification. */
        std::function<void (int itemIndex)> onWheelSelect;

        wheel::WheelRun& getWheelRun() noexcept { return wheelRun; }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

      private:
        bool wheelEnabled = true;
        wheel::WheelRun wheelRun;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WheelBox)
    };

    /** A choice parameter as a drop-down, with its name above. A scroll over
        it is one gesture; Lookback ignores the wheel. */
    class Choice : public juce::Component
    {
      public:
        Choice (Apvts& apvts, const juce::String& paramId, const juce::String& name);

        WheelBox& getBox() noexcept { return box; }
        void resized() override;

        /** The wheel over the name moves the box too. */
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        /** Height of the name above the box; 0 hides it. */
        void setLabelHeight (int height);

        /** Puts the name on the left of the box, in `width`, instead of above it. */
        void setLabelOnLeft (int width);

      private:
        juce::Label label;
        WheelBox box;
        int labelHeight = 14;
        int labelLeftWidth = 0;
        Apvts::ComboBoxAttachment attachment;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Choice)
    };

    /** Draws an icon in `area`, in the colour already set. */
    using Glyph = std::function<void (juce::Graphics&, juce::Rectangle<float> area)>;

    /** Icons for the editor's small buttons. */
    namespace glyphs
    {
        void expand (juce::Graphics&, juce::Rectangle<float> area); // four arrows to the corners
        void close (juce::Graphics&, juce::Rectangle<float> area); // a cross
        void chevronDown (juce::Graphics&, juce::Rectangle<float> area);
        void link (juce::Graphics&, juce::Rectangle<float> area); // two chain links
    }

    /** A button that draws an icon instead of text, filled in its accent
        while toggled on, like a toggle. */
    class GlyphButton : public juce::Button
    {
      public:
        GlyphButton (const juce::String& name, Glyph glyph);
        void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

      private:
        Glyph glyph;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlyphButton)
    };

    /** A bool parameter as a button that lights up while on. */
    class Toggle : public juce::TextButton
    {
      public:
        Toggle (Apvts& apvts, const juce::String& paramId, const juce::String& buttonText);

        /** Draws an icon instead of the text; the text stays as the button's name. */
        void setGlyph (Glyph newGlyph);

        void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

      private:
        Glyph glyph;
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
