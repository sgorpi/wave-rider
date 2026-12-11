/*  Wave Rider — tests for the knobs' mouse input and value entry
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/EditorHelpers.h"
#include "helpers/ParameterHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <ui/Controls.h>
#include <ui/MainPanel.h>
#include <ui/RandomControls.h>

// Drag, fine drag, click to type a value, and the value entry itself.

using Catch::Approx;

namespace
{
    using Mods = juce::ModifierKeys;

    const Mods left { Mods::leftButtonModifier };
    const Mods leftShift { Mods::leftButtonModifier | Mods::shiftModifier };
    const Mods leftCommand { Mods::leftButtonModifier | Mods::commandModifier };

    /** Counts the host's gestures and changes for one parameter. */
    struct Recorder : juce::AudioProcessorListener
    {
        explicit Recorder (int index) : parameterIndex (index) {}

        void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float) override { changes += i == parameterIndex ? 1 : 0; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int i) override { begins += i == parameterIndex ? 1 : 0; }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int i) override { ends += i == parameterIndex ? 1 : 0; }

        int parameterIndex;
        int changes = 0, begins = 0, ends = 0;
    };

    struct RecordGestures
    {
        RecordGestures (PluginProcessor& p, const juce::String& paramId)
            : plugin (p), recorder (p.apvts.getParameter (paramId)->getParameterIndex())
        {
            plugin.addListener (&recorder);
        }

        ~RecordGestures() { plugin.removeListener (&recorder); }

        PluginProcessor& plugin;
        Recorder recorder;
    };

    ui::KnobSlider& sliderOf (PluginEditor& editor, const juce::String& paramId)
    {
        auto* knob = dynamic_cast<ui::Knob*> (findById (editor, paramId));
        REQUIRE (knob != nullptr);
        return knob->getSlider();
    }

    /** A mouse event on `c` at `position`, as JUCE sends it. */
    juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> position, Mods mods, juce::Point<float> downAt, bool dragged)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), position, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, downAt, now, 1, dragged);
    }

    /** Presses, moves through `moves` (each with its own modifiers) and
        releases. Positions are relative to `start`. */
    void drag (ui::KnobSlider& slider, juce::Point<float> start, std::initializer_list<std::pair<juce::Point<float>, Mods>> moves)
    {
        const auto firstMods = moves.size() > 0 ? moves.begin()->second : left;
        slider.mouseDown (mouseAt (slider, start, firstMods, start, false));

        auto last = start;
        auto lastMods = firstMods;

        for (const auto& [offset, mods] : moves)
        {
            last = start + offset;
            lastMods = mods;
            slider.mouseDrag (mouseAt (slider, last, mods, start, true));
        }

        slider.mouseUp (mouseAt (slider, last, lastMods.withoutMouseButtons(), start, moves.size() != 0));
    }

    void click (ui::KnobSlider& slider, juce::Point<float> at, Mods mods)
    {
        slider.mouseDown (mouseAt (slider, at, mods, at, false));
        slider.mouseUp (mouseAt (slider, at, mods.withoutMouseButtons(), at, false));
    }

    juce::Point<float> onDial (ui::KnobSlider& slider)
    {
        REQUIRE (slider.getValueBox() != nullptr);
        return { (float) slider.getWidth() / 2.0f, (float) slider.getValueBox()->getY() / 2.0f };
    }

    juce::Point<float> onValueLine (ui::KnobSlider& slider)
    {
        REQUIRE (slider.getValueBox() != nullptr);
        return slider.getValueBox()->getBounds().getCentre().toFloat();
    }

    double proportionOf (ui::KnobSlider& slider)
    {
        return slider.valueToProportionOfLength (slider.getValue());
    }

    /** Types `text` into the open entry and presses `key`. */
    void type (ui::ValueEntry& entry, const juce::String& text, int key = juce::KeyPress::returnKey)
    {
        REQUIRE (entry.isOpen());
        entry.setText (text, false);
        entry.keyPressed (juce::KeyPress (key));
    }
}

TEST_CASE ("A knob drag moves 250 px for the full range, a fine drag 2500 px", "[editor][knobinput]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& slider = sliderOf (*open.editor, params::id::inputGainDb);
    const auto start = onDial (slider);

    REQUIRE (proportionOf (slider) == Approx (0.5));

    SECTION ("right and up both increase")
    {
        drag (slider, start, { { { 25.0f, 0.0f }, left } });
        CHECK (proportionOf (slider) == Approx (0.6));

        drag (slider, start, { { { 0.0f, -25.0f }, left } });
        CHECK (proportionOf (slider) == Approx (0.7));

        drag (slider, start, { { { -50.0f, 0.0f }, left } });
        CHECK (proportionOf (slider) == Approx (0.5));
    }

    SECTION ("Shift and Cmd/Ctrl are ten times finer")
    {
        drag (slider, start, { { { 25.0f, 0.0f }, leftShift } });
        CHECK (proportionOf (slider) == Approx (0.51));

        drag (slider, start, { { { 25.0f, 0.0f }, leftCommand } });
        CHECK (proportionOf (slider) == Approx (0.52));
    }

    SECTION ("a modifier pressed or released mid-drag does not jump")
    {
        drag (slider, start, { { { 25.0f, 0.0f }, left }, // +0.1
                                 { { 25.0f, 0.0f }, leftShift }, // the key alone: no change
                                 { { 50.0f, 0.0f }, leftShift }, // +0.01
                                 { { 50.0f, 0.0f }, left }, // released: no change
                                 { { 75.0f, 0.0f }, left } }); // +0.1
        CHECK (proportionOf (slider) == Approx (0.71));
    }

    SECTION ("it stops at the ends")
    {
        drag (slider, start, { { { 400.0f, 0.0f }, left }, { { 375.0f, 0.0f }, left } });
        CHECK (proportionOf (slider) == Approx (0.9));
    }

    SECTION ("small moves add up on a stepped range")
    {
        auto& degree = sliderOf (*open.editor, params::id::polyDegree);
        REQUIRE (degree.getValue() == Approx (3.0));
        const auto at = onDial (degree);

        // 8 steps over 250 px: 31.25 px a step, here in 10 moves of 5 px.
        drag (degree, at, { { { 5.0f, 0.0f }, left }, { { 10.0f, 0.0f }, left }, { { 15.0f, 0.0f }, left }, { { 20.0f, 0.0f }, left }, { { 25.0f, 0.0f }, left }, { { 30.0f, 0.0f }, left }, { { 35.0f, 0.0f }, left }, { { 40.0f, 0.0f }, left }, { { 45.0f, 0.0f }, left }, { { 50.0f, 0.0f }, left } });
        CHECK (degree.getValue() == Approx (5.0));
    }
}

TEST_CASE ("A knob drag is one gesture for the host", "[editor][knobinput]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& slider = sliderOf (*open.editor, params::id::mix);
    RecordGestures record (plugin, params::id::mix);
    const auto start = onDial (slider);

    drag (slider, start, { { { 0.0f, 10.0f }, left }, { { 0.0f, 20.0f }, left }, { { 0.0f, 30.0f }, leftShift } });

    CHECK (record.recorder.begins == 1);
    CHECK (record.recorder.ends == 1);
    CHECK (record.recorder.changes == 3);
    CHECK (realValue (plugin, params::id::mix) == Approx (100.0f - 100.0f * (20.0f / 250.0f + 10.0f / 2500.0f)));

    SECTION ("a click without a move is no gesture")
    {
        click (slider, start, left);
        CHECK (record.recorder.begins == 1);
        CHECK_FALSE (slider.getValueEntry().isOpen());
    }
}

TEST_CASE ("A click opens the value entry on the value line, or on the dial with Cmd/Ctrl or Shift", "[editor][knobinput]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& panel = open.editor->getPanel();
    auto& slider = sliderOf (*open.editor, params::id::inputGainDb);
    auto& entry = slider.getValueEntry();

    SECTION ("a plain click on the dial does not")
    {
        click (slider, onDial (slider), left);
        CHECK_FALSE (entry.isOpen());
    }

    SECTION ("a plain click on the value line does")
    {
        click (slider, onValueLine (slider), left);
        CHECK (entry.isOpen());
    }

    SECTION ("Shift or Cmd/Ctrl and a click on the dial does")
    {
        click (slider, onDial (slider), leftShift);
        CHECK (entry.isOpen());
        entry.cancel();

        click (slider, onDial (slider), leftCommand);
        CHECK (entry.isOpen());
    }

    SECTION ("a drag with the modifier does not")
    {
        drag (slider, onDial (slider), { { { 10.0f, 0.0f }, leftShift } });
        CHECK_FALSE (entry.isOpen());
    }

    SECTION ("a drag that starts on the value line moves the knob")
    {
        drag (slider, onValueLine (slider), { { { 25.0f, 0.0f }, left } });
        CHECK_FALSE (entry.isOpen());
        CHECK (proportionOf (slider) == Approx (0.6));
    }

    SECTION ("a right click does not")
    {
        click (slider, onValueLine (slider), Mods (Mods::rightButtonModifier));
        CHECK_FALSE (entry.isOpen());
    }

    SECTION ("a disabled knob does not")
    {
        setParam (plugin, params::slotId (1, params::slot::injectLink), 1.0f);
        auto& inject = sliderOf (*open.editor, params::slotId (1, params::slot::injectMs));
        REQUIRE_FALSE (inject.isEnabled());
        click (inject, onValueLine (inject), left);
        CHECK_FALSE (inject.getValueEntry().isOpen());
    }

    if (entry.isOpen())
    {
        // Over the value line, in the panel, with the value without its unit, all selected.
        CHECK (entry.getParentComponent() == &panel);
        CHECK (entry.getBounds().getCentre().getY() == panel.getLocalArea (&slider, slider.getValueBox()->getBounds()).getCentreY());
        CHECK (entry.getText() == "0.00");
        CHECK (entry.getHighlightedRegion().getLength() == 4);
    }

    SECTION ("double-click still returns to the default")
    {
        setParam (plugin, params::id::inputGainDb, 6.0f);
        slider.mouseDoubleClick (mouseAt (slider, onDial (slider), left, onDial (slider), false));
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (0.0f));
    }
}

TEST_CASE ("The value entry applies on Return and closes on Escape", "[editor][knobinput]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& slider = sliderOf (*open.editor, params::id::inputGainDb);
    auto& entry = slider.getValueEntry();
    slider.openValueEntry();

    SECTION ("Return applies, in one gesture")
    {
        RecordGestures record (plugin, params::id::inputGainDb);
        type (entry, "-3.5");
        CHECK_FALSE (entry.isOpen());
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (-3.5f));
        CHECK (record.recorder.begins == 1);
        CHECK (record.recorder.ends == 1);
    }

    SECTION ("the unit and a decimal comma are fine")
    {
        type (entry, "  +2,25 dB ");
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (2.25f));
    }

    SECTION ("Escape changes nothing")
    {
        type (entry, "5", juce::KeyPress::escapeKey);
        CHECK_FALSE (entry.isOpen());
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (0.0f));
    }

    SECTION ("text that is not a number changes nothing")
    {
        for (const auto* text : { "abc", "", "-", "dB 5", "." })
        {
            INFO (text);
            slider.openValueEntry();
            RecordGestures record (plugin, params::id::inputGainDb);
            type (entry, text);
            CHECK_FALSE (entry.isOpen());
            CHECK (realValue (plugin, params::id::inputGainDb) == Approx (0.0f));
            CHECK (record.recorder.begins == 0);
        }
    }

    SECTION ("a value out of range is clamped")
    {
        type (entry, "100");
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (24.0f));

        slider.openValueEntry();
        type (entry, "-inf");
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (-24.0f));
    }
}

TEST_CASE ("The value entry reads each kind of knob", "[editor][knobinput]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);

    const auto enter = [&open] (const juce::String& paramId, const juce::String& text) {
        auto& slider = sliderOf (*open.editor, paramId);
        slider.openValueEntry();
        type (slider.getValueEntry(), text);
    };

    SECTION ("kHz on the pre-filter")
    {
        enter (params::id::preFilterHz, "1.5k");
        CHECK (realValue (plugin, params::id::preFilterHz) == Approx (1500.0f).epsilon (1.0e-4));

        enter (params::id::preFilterHz, "2,5 kHz");
        CHECK (realValue (plugin, params::id::preFilterHz) == Approx (2500.0f).epsilon (1.0e-4));

        enter (params::id::preFilterHz, "-5");
        CHECK (realValue (plugin, params::id::preFilterHz) == Approx (20.0f));
    }

    SECTION ("-inf on a slot level, and back")
    {
        const auto level = params::slotId (1, params::slot::gainDb);
        enter (level, "-inf");
        CHECK (realValue (plugin, level) == Approx (-60.0f));

        auto& slider = sliderOf (*open.editor, level);
        CHECK (ui::ValueEntry::valueText (slider) == "-inf");

        enter (level, "-6");
        CHECK (realValue (plugin, level) == Approx (-6.0f));
    }

    SECTION ("a whole number on Degree")
    {
        enter (params::id::polyDegree, "6");
        CHECK (getParam (plugin, params::id::polyDegree) == Approx (6.0f));
    }

    SECTION ("a symmetric range")
    {
        const auto position = params::slotId (2, params::slot::posMs);
        enter (position, "-0.125");
        CHECK (realValue (plugin, position) == Approx (-0.125f));
    }
}

TEST_CASE ("The randomiser amount opens its value entry inside the call-out", "[editor][knobinput][random]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& random = open.editor->getPanel().getRandomControls();
    random.openOptions();
    settle();
    REQUIRE (random.isOptionsOpen());

    auto& slider = random.getAmountSlider();
    click (slider, onValueLine (slider), left);

    auto& entry = slider.getValueEntry();
    REQUIRE (entry.isOpen());
    CHECK (entry.getParentComponent() == &random.getOptions());
    CHECK (entry.getText() == "25");

    type (entry, "60");
    CHECK (slider.getValue() == Approx (60.0));
    CHECK (plugin.randomiser.getSettings().amountPercent == Approx (60.0f));

    random.closeOptions();
    settle();
}
