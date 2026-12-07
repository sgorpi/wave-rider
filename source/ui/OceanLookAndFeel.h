/*  Wave Rider — colours and look and feel of the editor
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/*  Wave Rider's look: the deep blue of the ocean behind light, pearl-like
    knobs. Each slot has its own accent colour, which its scope markers use
    as well.
*/
namespace ui::colours
{
    inline const juce::Colour depthTop { 0xff0d3253 }; // background, top of the window
    inline const juce::Colour depthBottom { 0xff03101e }; // background, bottom of the window
    inline const juce::Colour panel { 0xcc082440 };
    inline const juce::Colour panelOutline { 0xff1c4b70 };
    inline const juce::Colour text { 0xffd6ecf5 };
    inline const juce::Colour dimText { 0xff7fa6c0 };
    inline const juce::Colour pearl { 0xffe4f1f5 }; // knob body
    inline const juce::Colour pearlShade { 0xffa9c6d3 };
    inline const juce::Colour knobTrack { 0xff17405f };
    inline const juce::Colour foam { 0xff6fe3e0 }; // default accent
    inline const juce::Colour controlFill { 0xff0f3354 };
    inline const juce::Colour controlOutline { 0xff2b5f86 };

    inline const juce::Colour scopeBackground { 0xff020d18 };
    inline const juce::Colour scopeGrid { 0xff11314c };
    inline const juce::Colour scopeWave { 0xff7fb8d4 };
    inline const juce::Colour scopeAhead { 0xffc9dbe4 }; // input that came after the fit
    inline const juce::Colour scopeFit { 0xfff2fdff };

    /** Turquoise, coral, sand and jellyfish violet. */
    inline juce::Colour slot (int index) // 0-based
    {
        static const juce::Colour accents[] { juce::Colour (0xff35d0cf), juce::Colour (0xffff7d68), juce::Colour (0xfff1c56b), juce::Colour (0xffb59afc) };
        return accents[juce::jlimit (0, 3, index)];
    }
}

namespace ui
{
    class OceanLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        /** Component property that sets the accent of a control and its children. */
        static inline const juce::Identifier accentProperty { "accent" };

        /** The accent of a component: its own `accent` property or its nearest
            parent's, else foam. */
        static juce::Colour accentOf (const juce::Component& component);

        /** Component property that draws a button filled in its accent, like a
            toggle that is on: the default action of a dialog. */
        static inline const juce::Identifier primaryProperty { "primary" };
        static bool isPrimary (const juce::Component& component) { return component.getProperties()[primaryProperty]; }

        OceanLookAndFeel();

        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float startAngle, float endAngle, juce::Slider&) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour, bool isHighlighted, bool isDown) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool isHighlighted, bool isDown) override;
        void drawTickBox (juce::Graphics&, juce::Component&, float x, float y, float w, float h, bool ticked, bool isEnabled, bool isHighlighted, bool isDown) override;

        void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        juce::Label* createSliderTextBox (juce::Slider&) override;

        void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;

        void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
        int getCallOutBoxBorderSize (const juce::CallOutBox&) override { return 16; }
    };
}
