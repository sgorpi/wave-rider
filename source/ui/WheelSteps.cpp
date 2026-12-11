/*  Wave Rider — mouse wheel steps per kind of parameter
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "WheelSteps.h"

#include "../Parameters.h"

namespace ui::wheel
{
    namespace
    {
        // In steps: a value this close to a grid line is on it. Float
        // parameters hold -3.0 as -2.99999...
        constexpr double gridTolerance = 1.0e-3;

        // One linear step in direction `dir`, to the next line of the grid.
        double snapStep (double value, double size, int dir)
        {
            const auto g = value / size;
            const auto n = dir > 0 ? std::floor (g + gridTolerance) + 1.0 : std::ceil (g - gridTolerance) - 1.0;
            return n * size;
        }

        double ratioStep (double value, double semitones, int dir)
        {
            return value * std::pow (2.0, dir * semitones / 12.0);
        }

        double glideStep (double value, int dir, bool fine, const Steps& steps)
        {
            const auto divisor = fine ? steps.fine : 1.0;
            const auto knee = steps.glideKnee();
            constexpr double near = 1.0e-6;

            // A step that crosses the knee stops on it, so the two rules meet
            // without a jump.
            if (dir > 0)
                return value < knee * (1.0 - near) ? juce::jmin (knee, snapStep (value, steps.glide / divisor, dir))
                                                   : ratioStep (value, steps.semitones / divisor, dir);

            return value > knee * (1.0 + near) ? juce::jmax (knee, ratioStep (value, steps.semitones / divisor, dir))
                                               : snapStep (value, steps.glide / divisor, dir);
        }

        double wrap (double value, juce::Range<double> range)
        {
            const auto period = range.getLength();
            auto v = std::fmod (value - range.getStart(), period);

            if (v < 0.0)
                v += period;

            // The end is the start again (360° is 0°).
            if (v > period - 1.0e-9)
                v = 0.0;

            return range.getStart() + v;
        }

        double oneNotch (Kind kind, double value, int dir, bool fine, juce::Range<double> range, const Steps& steps)
        {
            const auto divisor = fine ? steps.fine : 1.0;

            switch (kind)
            {
                case Kind::decibel:
                    return snapStep (value, steps.decibel / divisor, dir);
                case Kind::position:
                    return snapStep (value, steps.position / divisor, dir);
                case Kind::inject:
                    return snapStep (value, steps.inject / divisor, dir);
                case Kind::cycles:
                    return snapStep (value, steps.cycles / divisor, dir);
                case Kind::percent:
                    return snapStep (value, steps.percent / divisor, dir);
                case Kind::ratio:
                    return ratioStep (value, steps.semitones / divisor, dir);
                case Kind::glide:
                    return glideStep (value, dir, fine, steps);
                case Kind::phase:
                    return wrap (snapStep (value, steps.phase / divisor, dir), range);
                case Kind::integer:
                case Kind::choice:
                    return std::round (value) + dir;
            }

            return value;
        }

        // Shared with the routing hint's settings file.
        juce::File stepsFile()
        {
            juce::PropertiesFile::Options options;
            options.applicationName = "Wave Rider";
            options.filenameSuffix = "settings";
            options.folderName = "Wave Rider";
            options.osxLibrarySubFolder = "Application Support";
            return options.getDefaultFile().getSiblingFile ("wheel-steps.txt");
        }

        Steps& mutableCurrent()
        {
            static Steps steps;
            return steps;
        }
    }

    std::optional<Kind> kindOf (const juce::RangedAudioParameter& parameter)
    {
        const auto& id = parameter.getParameterID();

        if (dynamic_cast<const juce::AudioParameterBool*> (&parameter) != nullptr || id == params::id::lookback)
            return std::nullopt;

        if (dynamic_cast<const juce::AudioParameterChoice*> (&parameter) != nullptr)
            return Kind::choice;

        if (dynamic_cast<const juce::AudioParameterInt*> (&parameter) != nullptr)
            return Kind::integer;

        if (id == params::id::glideMs)
            return Kind::glide;

        if (id == params::id::mix)
            return Kind::percent;

        const std::pair<const char*, Kind> endings[] = {
            { "Phase", Kind::phase },
            { "PosMs", Kind::position },
            { "InjectMs", Kind::inject },
            { "PosCycles", Kind::cycles },
            { "Db", Kind::decibel },
            { "Depth", Kind::percent },
            { "Sustain", Kind::percent },
            { "Curve", Kind::percent },
            { "Grit", Kind::percent },
            { "Hz", Kind::ratio },
            { "WindowMs", Kind::ratio },
            { "AttackMs", Kind::ratio },
            { "DecayMs", Kind::ratio },
            { "ReleaseMs", Kind::ratio },
        };

        for (const auto& [ending, kind] : endings)
            if (id.endsWith (ending))
                return kind;

        jassertfalse; // a new float parameter: give it a kind above
        return std::nullopt;
    }

    double Steps::glideKnee() const
    {
        const auto ratioStepAtOne = std::pow (2.0, semitones / 12.0) - 1.0;
        return juce::jmax (1.0, std::round (glide / ratioStepAtOne / glide)) * glide;
    }

    double step (Kind kind, double value, int notches, bool fine, juce::Range<double> range, const Steps& steps)
    {
        const auto dir = notches > 0 ? 1 : -1;

        for (int i = 0; i < std::abs (notches); ++i)
        {
            value = oneNotch (kind, value, dir, fine, range, steps);

            if (kind != Kind::phase)
                value = range.clipValue (value);
        }

        return value;
    }

    const Steps& current()
    {
        return mutableCurrent();
    }

    Steps parseSteps (const juce::String& text)
    {
        Steps steps;
        const std::pair<const char*, double Steps::*> keys[] = {
            { "dB", &Steps::decibel },
            { "position", &Steps::position },
            { "inject", &Steps::inject },
            { "cycles", &Steps::cycles },
            { "percent", &Steps::percent },
            { "semitones", &Steps::semitones },
            { "ratio", &Steps::semitones },
            { "glide", &Steps::glide },
            { "phase", &Steps::phase },
            { "fine", &Steps::fine },
            { "notchDelta", &Steps::notchDelta },
            { "trackpadDelta", &Steps::trackpadDelta },
        };

        for (const auto& line : juce::StringArray::fromLines (text))
        {
            juce::StringArray words;
            words.addTokens (line.upToFirstOccurrenceOf ("#", false, false), " \t", "");
            words.removeEmptyStrings();

            if (words.size() < 2)
                continue;

            const auto value = words[1].getDoubleValue();

            if (!(value > 0.0) || !std::isfinite (value))
                continue;

            for (const auto& [key, member] : keys)
                if (words[0].equalsIgnoreCase (key))
                    steps.*member = value;
        }

        return steps;
    }

    void loadStepsFile()
    {
        if (!stepsFileEnabled)
            return;

        const auto file = stepsFile();
        mutableCurrent() = file.existsAsFile() ? parseSteps (file.loadFileAsString()) : Steps {};
    }

    double notchesOf (const juce::MouseWheelDetails& wheel, const juce::ModifierKeys& mods, const Steps& steps)
    {
        if (wheel.isInertial)
            return 0.0;

        // Sideways: right is up. macOS turns Shift+wheel into a sideways
        // scroll with the wheel's own sign.
        auto delta = (double) wheel.deltaY;

        if (std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
            delta = mods.isShiftDown() ? (double) wheel.deltaX : -(double) wheel.deltaX;

        if (wheel.isReversed)
            delta = -delta;

        return delta / (wheel.isSmooth ? steps.trackpadDelta : steps.notchDelta);
    }

    //==============================================================================
    WheelRun::~WheelRun()
    {
        end();
    }

    int WheelRun::add (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
    {
        // Some systems send a wheel event twice.
        if (e.eventTime == lastEventTime)
            return 0;

        lastEventTime = e.eventTime;

        const auto notches = notchesOf (wheel, e.mods);

        if (std::abs (notches) < 1.0e-9)
            return 0;

        // A turn the other way starts afresh.
        if (notches * sum < 0.0)
            sum = 0.0;

        sum += notches;

        // A small tolerance, so that ten trackpad tenths make a notch.
        const auto whole = (int) (sum + (sum > 0.0 ? 1.0e-3 : -1.0e-3));
        sum -= whole;

        startTimer (idleMs);

        if (whole != 0 && !active)
        {
            active = true;

            if (onBegin)
                onBegin();
        }

        return whole;
    }

    void WheelRun::end()
    {
        stopTimer();
        sum = 0.0;

        if (!active)
            return;

        active = false;

        if (onEnd)
            onEnd();
    }
}
