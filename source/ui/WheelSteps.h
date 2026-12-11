/*  Wave Rider — mouse wheel steps per kind of parameter
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

/*  The mouse wheel moves a parameter by a clean step in its own unit, not
    by a fraction of the knob's travel. Each kind of parameter has its step.

    Linear kinds snap to their step grid: one notch up from -3.17 dB is
    -3.0 dB. Log knobs step by a ratio and do not snap. Glide steps in ms
    below the knee and by a ratio above it. Phase wraps; every other kind
    stops at its ends. Cmd/Ctrl or Shift gives a fine step, the step divided
    by the fine factor; whole numbers and choices keep their step.
*/
namespace ui::wheel
{
    enum class Kind {
        decibel,
        position, // slot position, ms
        inject, // slot inject offset, ms
        cycles,
        percent,
        ratio, // log knobs: Hz and log ms
        glide,
        phase,
        integer,
        choice
    };

    /** The kind of a parameter, by its ID. Nothing for toggles and for
        Lookback (a change of latency is not for a casual scroll). */
    std::optional<Kind> kindOf (const juce::RangedAudioParameter& parameter);

    /** The wheel delta of one notch of a mouse wheel, as JUCE gives it. */
#if JUCE_WINDOWS
    inline constexpr double platformNotchDelta = 60.0 / 256.0;
#elif JUCE_MAC
    inline constexpr double platformNotchDelta = 10.0 / 256.0;
#else
    inline constexpr double platformNotchDelta = 50.0 / 256.0;
#endif

    /** The step of each kind per notch. The defaults are the table in
        docs/architecture.md. */
    struct Steps
    {
        double decibel = 0.5;
        double position = 0.01;
        double inject = 0.1;
        double cycles = 0.01;
        double percent = 0.5;
        double semitones = 1.0; // ratio kinds: 2^(semitones / 12)
        double glide = 1.0; // ms, below the knee
        double phase = 22.5;
        double fine = 10.0; // the fine wheel's divisor, and the fine drag's
        double notchDelta = platformNotchDelta; // a mouse wheel's delta per step
        double trackpadDelta = 50.0 / 256.0; // a trackpad's (smooth) delta per step

        /** Where Glide changes from ms steps to ratio steps: where a ratio
            step is about one ms step, on the ms grid (17 ms). */
        double glideKnee() const;
    };

    /** The value `notches` steps on from `value` (negative: down), inside
        `range`. */
    double step (Kind kind, double value, int notches, bool fine, juce::Range<double> range, const Steps& steps = {});

    /** The steps in use: the defaults, or what the steps file sets. */
    const Steps& current();

    /*  Temporary, to tune the steps in a host: reads `wheel-steps.txt` from
        the folder of the plugin's settings file. One line per value, e.g.
        "dB 0.5"; the keys are the names of the Steps members, with "dB" for
        decibel. A missing file or line keeps the default. */
    void loadStepsFile();
    juce::File getStepsFile();
    inline bool stepsFileEnabled = true; // the tests switch it off

    /** Parses the steps file's text over the defaults. */
    Steps parseSteps (const juce::String& text);

    /** The wheel movement in notches: deltaY, or deltaX when it is larger
        (macOS turns Shift+wheel into a sideways scroll). Up and right are
        positive. Inertial (momentum) events give nothing. */
    double notchesOf (const juce::MouseWheelDetails& wheel, const juce::ModifierKeys& mods, const Steps& steps = current());

    /*  Adds up wheel events into whole notches, and keeps one change gesture
        open while they come: a scroll is one undo step in the host. The run
        ends after `idleMs` without an event, or with end().
    */
    class WheelRun : private juce::Timer
    {
      public:
        static constexpr int idleMs = 300;

        ~WheelRun() override;

        std::function<void()> onBegin, onEnd; // the gesture; both optional

        /** The whole notches to step now, often 0 for a trackpad. Begins the
            gesture when it returns a step. */
        int add (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel);

        /** Ends the gesture and drops a part notch. */
        void end();

        bool isActive() const noexcept { return active; }

      private:
        void timerCallback() override { end(); }

        double sum = 0.0;
        juce::Time lastEventTime;
        bool active = false;
    };
}
