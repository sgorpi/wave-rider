/*  Wave Rider — tests for the mouse wheel: steps, notches and gestures
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/EditorHelpers.h"
#include "helpers/GestureRecorder.h"
#include "helpers/ParameterHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <ui/Controls.h>
#include <ui/EditorState.h>
#include <ui/MainPanel.h>
#include <ui/RoutingHint.h>
#include <ui/WheelSteps.h>

using Catch::Approx;
using ui::wheel::Kind;

namespace
{
    using Mods = juce::ModifierKeys;

    const juce::Range<double> dbRange { -24.0, 24.0 };
    const juce::Range<double> phaseRange { 0.0, 360.0 };
    const juce::Range<double> glideRange { 0.0, 2000.0 };
    const juce::Range<double> hzRange { 20.0, 20000.0 };

    double step (Kind kind, double value, int notches, juce::Range<double> range, bool fine = false)
    {
        return ui::wheel::step (kind, value, notches, fine, range);
    }

    /** A wheel event on `c`, each one at a new time (a repeated time is
        taken as a duplicate). */
    juce::MouseEvent wheelEventOn (juce::Component& c, Mods mods = {})
    {
        static auto ms = juce::Time::currentTimeMillis();
        const auto time = juce::Time (++ms);
        const auto at = c.getLocalBounds().getCentre().toFloat();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, time, at, time, 0, false);
    }

    juce::MouseWheelDetails wheelOf (float deltaX, float deltaY, bool smooth = false, bool inertial = false)
    {
        juce::MouseWheelDetails wheel {};
        wheel.deltaX = deltaX;
        wheel.deltaY = deltaY;
        wheel.isReversed = false;
        wheel.isSmooth = smooth;
        wheel.isInertial = inertial;
        return wheel;
    }

    /** `notches` notches of a mouse wheel; up is positive. */
    juce::MouseWheelDetails notches (double n)
    {
        return wheelOf (0.0f, (float) (n * ui::wheel::current().notchDelta));
    }

    void scroll (juce::Component& c, double n, Mods mods = {})
    {
        c.mouseWheelMove (wheelEventOn (c, mods), notches (n));
    }

    /** Waits until a wheel run has ended by itself. */
    void waitForRunEnd()
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (ui::wheel::WheelRun::idleMs + 200);
    }

    ui::Knob& knobOf (PluginEditor& editor, const juce::String& paramId)
    {
        auto* knob = dynamic_cast<ui::Knob*> (findById (editor, paramId));
        REQUIRE (knob != nullptr);
        return *knob;
    }

    ui::WheelBox& boxOf (PluginEditor& editor, const juce::String& paramId)
    {
        auto* choice = dynamic_cast<ui::Choice*> (findById (editor, paramId));
        REQUIRE (choice != nullptr);
        return choice->getBox();
    }
}

TEST_CASE ("Every parameter but the toggles and Lookback has a wheel kind", "[wheel]")
{
    PluginProcessor plugin;
    int count = 0;

    for (auto* p : plugin.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        REQUIRE (ranged != nullptr);
        const auto id = ranged->getParameterID();
        const auto kind = ui::wheel::kindOf (*ranged);
        const auto unit = ranged->getLabel();
        INFO (id);
        ++count;

        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr || id == params::id::lookback)
        {
            CHECK_FALSE (kind.has_value());
            continue;
        }

        REQUIRE (kind.has_value());

        if (dynamic_cast<juce::AudioParameterChoice*> (p) != nullptr)
        {
            CHECK (*kind == Kind::choice);
            continue;
        }

        if (dynamic_cast<juce::AudioParameterInt*> (p) != nullptr)
        {
            CHECK (*kind == Kind::integer);
            continue;
        }

        // The unit agrees with the kind.
        switch (*kind)
        {
            case Kind::decibel:
                CHECK ((unit == "dB" || unit == "dBFS"));
                break;
            case Kind::percent:
                CHECK (unit == "%");
                break;
            case Kind::position:
            case Kind::inject:
            case Kind::glide:
                CHECK (unit == "ms");
                break;
            case Kind::cycles:
                CHECK (unit == "cycles");
                break;
            case Kind::phase:
                CHECK (unit == juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")));
                break;
            case Kind::ratio:
                CHECK ((unit == "Hz" || unit == "ms"));
                CHECK (ranged->getNormalisableRange().start > 0.0f); // a ratio needs a start above 0
                break;
            case Kind::integer:
            case Kind::choice:
                FAIL ("a float parameter with a whole-number kind");
                break;
        }
    }

    CHECK (count == numParameters);
}

TEST_CASE ("A linear wheel step snaps to its grid", "[wheel]")
{
    CHECK (step (Kind::decibel, -3.17, 1, dbRange) == Approx (-3.0));
    CHECK (step (Kind::decibel, -3.17, -1, dbRange) == Approx (-3.5));
    CHECK (step (Kind::decibel, -3.0, 1, dbRange) == Approx (-2.5));
    CHECK (step (Kind::decibel, -3.0, -2, dbRange) == Approx (-4.0));

    // A float parameter holds -3.0 a little off; it is still on the grid.
    CHECK (step (Kind::decibel, (double) -2.9999998f, 1, dbRange) == Approx (-2.5));
    CHECK (step (Kind::position, (double) 0.03f, 1, { -25.0, 25.0 }) == Approx (0.04));
    CHECK (step (Kind::inject, 0.0, -1, { -20.0, 50.0 }) == Approx (-0.1));
    CHECK (step (Kind::cycles, -1.0, 1, { -2.0, 2.0 }) == Approx (-0.99));
    CHECK (step (Kind::percent, 33.3, 1, { -100.0, 100.0 }) == Approx (33.5));

    SECTION ("fine is a tenth")
    {
        CHECK (step (Kind::decibel, -3.17, 1, dbRange, true) == Approx (-3.15));
        CHECK (step (Kind::percent, 50.0, -1, { 0.0, 100.0 }, true) == Approx (49.95));
        CHECK (step (Kind::position, 0.0, 1, { -25.0, 25.0 }, true) == Approx (0.001));
    }

    SECTION ("it stops at the ends")
    {
        CHECK (step (Kind::decibel, 23.8, 1, dbRange) == Approx (24.0));
        CHECK (step (Kind::decibel, 24.0, 1, dbRange) == Approx (24.0));
        CHECK (step (Kind::decibel, -24.0, -3, dbRange) == Approx (-24.0));
        CHECK (step (Kind::decibel, -60.0, -1, { -60.0, 12.0 }) == Approx (-60.0)); // slot level at -inf
        CHECK (step (Kind::decibel, -60.0, 1, { -60.0, 12.0 }) == Approx (-59.5));
    }
}

TEST_CASE ("Phase steps by 22.5 degrees and wraps", "[wheel]")
{
    CHECK (step (Kind::phase, 100.0, 1, phaseRange) == Approx (112.5));
    CHECK (step (Kind::phase, 100.0, -1, phaseRange) == Approx (90.0));
    CHECK (step (Kind::phase, 337.5, 1, phaseRange) == Approx (0.0));
    CHECK (step (Kind::phase, 337.5, 2, phaseRange) == Approx (22.5));
    CHECK (step (Kind::phase, 0.0, -1, phaseRange) == Approx (337.5));
    CHECK (step (Kind::phase, 360.0, 1, phaseRange) == Approx (22.5));

    // Fine is a tenth: 2.25 degrees, on its own grid, and wraps too.
    CHECK (step (Kind::phase, 0.0, 1, phaseRange, true) == Approx (2.25));
    CHECK (step (Kind::phase, 100.0, 1, phaseRange, true) == Approx (101.25));
    CHECK (step (Kind::phase, 0.0, -1, phaseRange, true) == Approx (357.75));
}

TEST_CASE ("A ratio step is a semitone and does not snap", "[wheel]")
{
    const auto semitone = std::pow (2.0, 1.0 / 12.0);

    CHECK (step (Kind::ratio, 1000.0, 1, hzRange) == Approx (1000.0 * semitone));
    CHECK (step (Kind::ratio, 1000.0, 12, hzRange) == Approx (2000.0));
    CHECK (step (Kind::ratio, 1000.0, 1, hzRange, true) == Approx (1000.0 * std::pow (2.0, 1.0 / 120.0)));

    // Up and down return to the start.
    for (const auto start : { 20.0, 123.4, 1000.0, 10000.0 })
    {
        INFO (start);
        CHECK (step (Kind::ratio, step (Kind::ratio, start, 5, hzRange), -5, hzRange) == Approx (start));
        CHECK (step (Kind::ratio, step (Kind::ratio, start, 3, hzRange, true), -3, hzRange, true) == Approx (start));
    }

    // It stops at the ends.
    CHECK (step (Kind::ratio, 19500.0, 1, hzRange) == Approx (20000.0));
    CHECK (step (Kind::ratio, 20.5, -1, hzRange) == Approx (20.0));
}

TEST_CASE ("Glide steps in ms below 17 ms and by a semitone above, without a jump", "[wheel]")
{
    const auto semitone = std::pow (2.0, 1.0 / 12.0);
    REQUIRE (ui::wheel::Steps().glideKnee() == Approx (17.0));

    CHECK (step (Kind::glide, 0.0, 1, glideRange) == Approx (1.0));
    CHECK (step (Kind::glide, 0.0, -1, glideRange) == Approx (0.0));
    CHECK (step (Kind::glide, 15.4, 1, glideRange) == Approx (16.0));
    CHECK (step (Kind::glide, 16.0, 1, glideRange) == Approx (17.0));
    CHECK (step (Kind::glide, 17.0, 1, glideRange) == Approx (17.0 * semitone));
    CHECK (step (Kind::glide, 17.0 * semitone, -1, glideRange) == Approx (17.0));
    CHECK (step (Kind::glide, 17.0, -1, glideRange) == Approx (16.0));

    // A ratio step that crosses the knee stops on it.
    CHECK (step (Kind::glide, 17.5, -1, glideRange) == Approx (17.0));

    // Both rules move about 1 ms at the knee.
    const auto below = 17.0 - step (Kind::glide, 17.0, -1, glideRange);
    const auto above = step (Kind::glide, 17.0, 1, glideRange) - 17.0;
    CHECK (above == Approx (below).epsilon (0.02));

    SECTION ("fine is a tenth on both sides")
    {
        CHECK (step (Kind::glide, 16.0, 1, glideRange, true) == Approx (16.1));
        CHECK (step (Kind::glide, 17.0, -1, glideRange, true) == Approx (16.9));
        CHECK (step (Kind::glide, 17.0, 1, glideRange, true) == Approx (17.0 * std::pow (2.0, 1.0 / 120.0)));
    }

    CHECK (step (Kind::glide, 1990.0, 1, glideRange) == Approx (2000.0));
}

TEST_CASE ("Whole numbers and choices step by one", "[wheel]")
{
    CHECK (step (Kind::integer, 3.0, 1, { 0.0, 8.0 }) == Approx (4.0));
    CHECK (step (Kind::integer, 3.0, -1, { 0.0, 8.0 }, true) == Approx (2.0));
    CHECK (step (Kind::integer, 8.0, 1, { 0.0, 8.0 }) == Approx (8.0));
    CHECK (step (Kind::choice, 0.0, -1, { 0.0, 5.0 }) == Approx (0.0));
    CHECK (step (Kind::choice, 2.0, 2, { 0.0, 5.0 }) == Approx (4.0));
}

TEST_CASE ("The steps file sets steps over the defaults", "[wheel]")
{
    const auto steps = ui::wheel::parseSteps ("dB 1\n"
                                              "  fine 5   # a comment\n"
                                              "ratio 2\n"
                                              "percent\n"
                                              "phase -3\n"
                                              "nonsense 4\n"
                                              "# glide 9\n");
    const ui::wheel::Steps defaults;

    CHECK (steps.decibel == Approx (1.0));
    CHECK (steps.fine == Approx (5.0));
    CHECK (steps.semitones == Approx (2.0));
    CHECK (steps.percent == Approx (defaults.percent));
    CHECK (steps.phase == Approx (defaults.phase));
    CHECK (steps.glide == Approx (defaults.glide));
}

TEST_CASE ("The steps file sits in the plugin's settings folder", "[wheel]")
{
    CHECK (ui::wheel::getStepsFile().getParentDirectory() == ui::routingHint::getSettingsFolder());

#if JUCE_LINUX
    // Not JUCE's PropertiesFile default, which is ~/Wave Rider.
    if (juce::SystemStats::getEnvironmentVariable ("XDG_CONFIG_HOME", {}).isEmpty())
        CHECK (ui::routingHint::getSettingsFolder() == juce::File ("~/.config/Wave Rider"));
#endif
}

TEST_CASE ("Wheel events add up to whole notches", "[wheel]")
{
    juce::Component c;
    c.setSize (10, 10);
    ui::wheel::WheelRun run;
    const auto& steps = ui::wheel::current();

    SECTION ("a mouse notch is one step")
    {
        CHECK (run.add (wheelEventOn (c), notches (1.0)) == 1);
        CHECK (run.add (wheelEventOn (c), notches (-1.0)) == -1);
        CHECK (run.add (wheelEventOn (c), notches (3.0)) == 3);
    }

    SECTION ("ten trackpad fractions are one step")
    {
        const auto tenth = wheelOf (0.0f, (float) (steps.trackpadDelta / 10.0), true);
        int total = 0;

        for (int i = 0; i < 9; ++i)
            total += run.add (wheelEventOn (c), tenth);

        CHECK (total == 0);
        CHECK (run.add (wheelEventOn (c), tenth) == 1);
    }

    SECTION ("a turn the other way starts afresh")
    {
        CHECK (run.add (wheelEventOn (c), notches (0.6)) == 0);
        CHECK (run.add (wheelEventOn (c), notches (-0.6)) == 0);
        CHECK (run.add (wheelEventOn (c), notches (-0.6)) == -1);
    }

    SECTION ("inertial events do nothing")
    {
        const auto flick = wheelOf (0.0f, (float) (steps.trackpadDelta * 5.0), true, true);
        CHECK (run.add (wheelEventOn (c), flick) == 0);
        CHECK_FALSE (run.isActive());
    }

    SECTION ("the same event twice counts once")
    {
        const auto e = wheelEventOn (c);
        CHECK (run.add (e, notches (1.0)) == 1);
        CHECK (run.add (e, notches (1.0)) == 0);
    }

    SECTION ("sideways: right is up; with Shift, the wheel's own sign")
    {
        const auto right = wheelOf ((float) -steps.notchDelta, 0.0f);
        CHECK (run.add (wheelEventOn (c), right) == 1);
        run.end();

        // macOS: Shift+wheel up comes as a positive deltaX.
        const auto shiftUp = wheelOf ((float) steps.notchDelta, 0.0f);
        CHECK (run.add (wheelEventOn (c, Mods::shiftModifier), shiftUp) == 1);
    }

    SECTION ("a run begins with its first step and ends when idle")
    {
        int begins = 0, ends = 0;
        run.onBegin = [&] { ++begins; };
        run.onEnd = [&] { ++ends; };

        run.add (wheelEventOn (c), notches (0.5));
        CHECK (begins == 0);
        run.add (wheelEventOn (c), notches (0.5));
        run.add (wheelEventOn (c), notches (1.0));
        CHECK (begins == 1);
        CHECK (ends == 0);

        waitForRunEnd();
        CHECK (ends == 1);
        CHECK_FALSE (run.isActive());
    }
}

TEST_CASE ("The wheel on a knob steps its parameter in one gesture", "[wheel][editor]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& knob = knobOf (*open.editor, params::id::inputGainDb);
    auto& slider = knob.getSlider();

    SECTION ("a notch, a fine notch, and a whole scroll as one gesture")
    {
        RecordGestures record (plugin, params::id::inputGainDb);

        scroll (slider, 1.0);
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (0.5f));

        scroll (slider, 1.0, Mods::shiftModifier);
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (0.55f));

        scroll (slider, -1.0, Mods::commandModifier);
        scroll (slider, -2.0);
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (-0.5f));
        CHECK (record.recorder.begins == 1);
        CHECK (record.recorder.ends == 0);

        waitForRunEnd();
        CHECK (record.recorder.ends == 1);
    }

    SECTION ("over the knob's name too")
    {
        scroll (knob, 1.0);
        CHECK (realValue (plugin, params::id::inputGainDb) == Approx (0.5f));
    }

    SECTION ("a drag ends the scroll's gesture first")
    {
        RecordGestures record (plugin, params::id::inputGainDb);
        scroll (slider, 1.0);

        const auto at = slider.getLocalBounds().getCentre().toFloat();
        const auto now = juce::Time::getCurrentTime();
        const Mods left { Mods::leftButtonModifier };
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        slider.mouseDown (juce::MouseEvent (source, at, left, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &slider, &slider, now, at, now, 1, false));
        CHECK (record.recorder.begins == 1);
        CHECK (record.recorder.ends == 1);
        slider.mouseUp (juce::MouseEvent (source, at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &slider, &slider, now, at, now, 1, false));
    }

    SECTION ("each kind of knob")
    {
        scroll (knobOf (*open.editor, params::id::lfo1Phase), -1.0);
        CHECK (realValue (plugin, params::id::lfo1Phase) == Approx (337.5f));
        scroll (knobOf (*open.editor, params::id::lfo1Phase), 1.0, Mods::shiftModifier);
        CHECK (realValue (plugin, params::id::lfo1Phase) == Approx (339.75f));

        scroll (knobOf (*open.editor, params::id::preFilterHz), -12.0);
        CHECK (realValue (plugin, params::id::preFilterHz) == Approx (10000.0f).epsilon (1.0e-4));

        scroll (knobOf (*open.editor, params::id::polyDegree), 2.0);
        CHECK (getParam (plugin, params::id::polyDegree) == Approx (5.0f));

        scroll (knobOf (*open.editor, params::id::glideMs), -3.0);
        CHECK (realValue (plugin, params::id::glideMs) == Approx (17.0f));

        const auto level = params::slotId (1, params::slot::gainDb);
        setParam (plugin, level, -60.0f);
        scroll (knobOf (*open.editor, level), 1.0);
        CHECK (realValue (plugin, level) == Approx (-59.5f));
    }

    SECTION ("not on a disabled knob")
    {
        setParam (plugin, params::slotId (1, params::slot::injectLink), 1.0f);
        auto& inject = knobOf (*open.editor, params::slotId (1, params::slot::injectMs));
        REQUIRE_FALSE (inject.getSlider().isEnabled());
        scroll (inject.getSlider(), 1.0);
        scroll (inject, 1.0);
        CHECK (realValue (plugin, params::slotId (1, params::slot::injectMs)) == Approx (0.0f));
    }

    SECTION ("closing the editor ends the gesture")
    {
        PluginProcessor other;
        RecordGestures record (other, params::id::mix);

        {
            OpenEditor second (other);
            scroll (knobOf (*second.editor, params::id::mix), -1.0);
            CHECK (record.recorder.begins == 1);
        }

        CHECK (record.recorder.ends == 1);
        CHECK (realValue (other, params::id::mix) == Approx (99.5f));
    }
}

TEST_CASE ("The randomiser amount steps by whole percent", "[wheel][editor][random]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& slider = open.editor->getPanel().getRandomControls().getAmountSlider();
    const auto start = slider.getValue();

    scroll (slider, 1.0);
    CHECK (slider.getValue() == Approx (start + 1.0));
    scroll (slider, -1.0, Mods::shiftModifier);
    CHECK (slider.getValue() == Approx (start));
}

TEST_CASE ("The wheel on a choice box moves one item per notch", "[wheel][editor]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    const auto shape = params::id::lfo1Shape;
    auto& box = boxOf (*open.editor, shape);
    REQUIRE (getParam (plugin, shape) == Approx (0.0f)); // Sine

    SECTION ("down is the next item, up the one before; it stops at the ends")
    {
        scroll (box, -1.0);
        CHECK (getParam (plugin, shape) == Approx (1.0f));
        CHECK (box.getSelectedItemIndex() == 1);

        scroll (box, 2.0);
        CHECK (getParam (plugin, shape) == Approx (0.0f));

        scroll (box, -10.0);
        CHECK (getParam (plugin, shape) == Approx ((float) params::lfoShapeChoices().size() - 1.0f));
    }

    SECTION ("a scroll is one gesture")
    {
        RecordGestures record (plugin, shape);
        scroll (box, -1.0);
        scroll (box, -1.0, Mods::shiftModifier); // fine keeps one item
        CHECK (getParam (plugin, shape) == Approx (2.0f));
        CHECK (record.recorder.begins == 1);
        CHECK (record.recorder.changes == 2);

        waitForRunEnd();
        CHECK (record.recorder.ends == 1);
    }

    SECTION ("over the box's name too")
    {
        auto* choice = dynamic_cast<ui::Choice*> (findById (*open.editor, shape));
        scroll (*choice, -1.0);
        CHECK (getParam (plugin, shape) == Approx (1.0f));
    }

    SECTION ("not on Lookback")
    {
        RecordGestures record (plugin, params::id::lookback);
        auto& lookback = boxOf (*open.editor, params::id::lookback);
        scroll (lookback, -1.0);
        scroll (*findById (*open.editor, params::id::lookback), -1.0);
        CHECK (getParam (plugin, params::id::lookback) == Approx (0.0f));
        CHECK (record.recorder.begins == 0);
    }
}

TEST_CASE ("The wheel moves the scope's mode and rate boxes", "[wheel][editor][scope]")
{
    PluginProcessor plugin;
    OpenEditor open (plugin);
    auto& panel = open.editor->getPanel();
    auto& modeBox = panel.getGlobalSection().getScopeStrip().getModeBox();
    REQUIRE (modeBox.getSelectedItemIndex() == 0); // Live

    scroll (modeBox, -1.0);
    CHECK (modeBox.getSelectedItemIndex() == 1);
    CHECK (ui::editorState::get (plugin.apvts.state).getProperty (ui::editorState::scopeMode).toString() == "Step");

    scroll (modeBox, -5.0);
    CHECK (modeBox.getSelectedItemIndex() == 2); // Off, the last

    auto& rateBox = panel.getScopeSection().getRateBox();
    const auto rate = rateBox.getSelectedItemIndex();
    scroll (rateBox, rate > 0 ? 1.0 : -1.0);
    CHECK (rateBox.getSelectedItemIndex() == (rate > 0 ? rate - 1 : rate + 1));
}
