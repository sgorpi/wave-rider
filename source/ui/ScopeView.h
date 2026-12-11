/*  Wave Rider — the scope: input and fit around the newest sample, and the
    fit of a step
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "../dsp/PolyFit.h"
#include "../dsp/ScopeCapture.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
    class ScopeView;

    /** What the scope shows. The names are saved in the `Editor` child. */
    enum class ScopeMode {
        live, // the input around the fit, the fit, the slots
        step, // the fit of a still unit step
        off // nothing: no captures, no redraws
    };

    /*  A scale that grows at once and shrinks only after it could have
        shrunk for holdSeconds without a break, so a scale that moves with
        the sound stays put.
    */
    class HeldScale
    {
      public:
        static constexpr double holdSeconds = 2.0;

        /** `target` is the wanted value; `canShrink` says whether it is far
            enough below the current value to shrink to. Returns the value. */
        double update (double target, bool canShrink, double elapsedSeconds) noexcept;

        double get() const noexcept { return value; }
        void reset() noexcept
        {
            value = 0.0;
            below = 0.0;
            started = false;
        }

      private:
        double value = 0.0;
        double below = 0.0; // seconds the target has been low enough to shrink to
        bool started = false;
    };

    /*  The one reader of the scope's snapshots, and what the views
        draw from it. The exchange has a single reader, so the strip and the
        large view share one feed.

        The feed fetches markerRateHz times per second, so the slot markers
        move smoothly in every mode. In Live it copies the input and the fit
        only at the chosen rate, which keeps the wave readable. The feed also
        keeps the time axis and the Step fit, so both views agree. Frozen, it
        fetches nothing and everything stands still.

        Off, it is no viewer of the capture, so the audio thread takes no
        moments, and its timer stops. The last picture is kept for when the
        scope comes back.
    */
    class ScopeFeed : private juce::Timer
    {
      public:
        static constexpr int markerRateHz = 30;

        /** The time axis never gets shorter than this on either side. */
        static constexpr double shortestHalfMs = 0.1;

        explicit ScopeFeed (ScopeCapture& scope);
        ~ScopeFeed() override;

        void setFrozen (bool shouldFreeze);
        bool isFrozen() const noexcept { return frozen; }

        /** How often the Live wave is copied, per second; one of
            editorState::scopeRatesHz. */
        void setRateHz (double hz);
        double getRateHz() const noexcept { return rateHz; }

        void setMode (ScopeMode newMode);
        ScopeMode getMode() const noexcept { return mode; }

        /** Fetches a new snapshot if there is one, not frozen and not Off, and updates
            what the views draw. `elapsedSeconds` is the time since the last
            call. Returns true if one was fetched. Called by the timer;
            public for the tests. */
        bool update (double elapsedSeconds = 1.0 / markerRateHz);

        /** The newest snapshot: the slots, their markers and the settings.
            nullptr before the first one. */
        const ScopeSnapshot* getSnapshot() const noexcept { return latest; }

        /** The input and the fit the Live view draws, copied at the chosen
            rate. nullptr before the first snapshot. */
        const ScopeSnapshot* getWaveSnapshot() const noexcept { return hasWave ? wave.get() : nullptr; }

        /** The time axis of Live and Step: the view runs this many samples
            either side of the fit's newest sample. A 1-2-5 step in ms. */
        double getHalfSpanSamples() const noexcept { return halfSpanMs.get() * samplesPerMs; }
        double getHalfSpanMs() const noexcept { return halfSpanMs.get(); }

        /** The Live view's vertical scale: the input's peak in view. */
        double getWavePeak() const noexcept { return wavePeak; }

        /** Where the Step view's step jumps, as a fraction of the window from
            its oldest sample. Off the centre: a step at the centre is
            symmetric, so the even-degree basis polynomials would add nothing
            and degree 2 would draw the same as 1, 4 the same as 3. */
        static constexpr double stepAt = 2.0 / 3.0;

        /** The Step view: the fit of a unit step at stepAt of the window. */
        double evaluateStep (double positionSamples) const noexcept;

        /** Where the step jumps, in samples from the fit's newest sample. */
        double getStepEdgeSamples() const noexcept { return -(stepWindow - 1.0) * (1.0 - stepAt); }
        int getStepWindowSamples() const noexcept { return stepWindow; }
        double getStepLow() const noexcept { return stepLow; }
        double getStepHigh() const noexcept { return stepHigh; }

        /** The time the axis needs either side, in ms, before it is rounded:
            the window, the Lookback, and every active slot's reach plus a
            small margin. */
        static double neededHalfMs (const ScopeSnapshot& snapshot) noexcept;

        /** The next value up in 1, 2, 5, 10, 20, ... */
        static double roundUpTo125 (double value) noexcept;


      private:
        friend class ScopeView;

        void timerCallback() override;
        void updateTimeAxis (double elapsedSeconds);
        void updateWavePeak (double elapsedSeconds);
        void updateStep();

        ScopeCapture& scope;
        const ScopeSnapshot* latest = nullptr;
        std::unique_ptr<ScopeSnapshot> wave;
        bool hasWave = false;
        bool frozen = false;
        double rateHz = 1.0;
        ScopeMode mode = ScopeMode::live;
        std::vector<ScopeView*> views;

        double lastTickMs = 0.0;
        double pendingSeconds = 0.0; // since the last fetched snapshot
        double sinceWave = 0.0; // since the wave was last copied
        double samplesPerMs = 48.0;

        HeldScale halfSpanMs;
        double wavePeak = 0.1;

        PolyFit stepFit;
        int stepWindow = 0;
        double stepLow = -0.25, stepHigh = 1.25;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeFeed)
    };

    /*  Draws what its feed holds, in the feed's mode.

        Live: the input of the first channel around the fit, the polynomial
        over its window and extended to each active slot's read position,
        and per slot a marker for the read position and one for the inject
        position. The fit's newest sample is in the middle; to the right is
        the input that came after it, so a positive inject offset shows which
        input sample its value lands on.

        Step: the fit of a still unit step in the window, out to the slots'
        reach, with the slot markers on it.
    */
    class ScopeView : public juce::Component
    {
      public:
        explicit ScopeView (ScopeFeed& feed);
        ~ScopeView() override;

        ScopeFeed& getFeed() noexcept { return feed; }

        // The feed's, for convenience.
        void setFrozen (bool shouldFreeze) { feed.setFrozen (shouldFreeze); }
        bool isFrozen() const noexcept { return feed.isFrozen(); }
        void setRateHz (double hz) { feed.setRateHz (hz); }
        double getRateHz() const noexcept { return feed.getRateHz(); }
        bool update() { return feed.update(); }
        const ScopeSnapshot* getSnapshot() const noexcept { return feed.getSnapshot(); }

        /** How far down controls laid over the top corners reach. */
        static constexpr int cornerHeight = 24;

        /** Keeps this much of the top right and top left corners free of
            labels, for controls laid over them. */
        void setTopRightInset (int width) { topRightInset = width; }
        void setTopLeftInset (int width) { topLeftInset = width; }

        /** Leaves out the names of the regions (window, after the fit,
            lookback), for a view too small to hold them. */
        void setRegionNamesShown (bool shouldShow) { regionNamesShown = shouldShow; }

        void paint (juce::Graphics&) override;

      private:
        void paintLive (juce::Graphics&, juce::Rectangle<float> plot);
        void paintStep (juce::Graphics&, juce::Rectangle<float> plot);

        /** The regions and the time grid of Live and Step. */
        void paintTimeAxis (juce::Graphics&, juce::Rectangle<float> plot, const ScopeSnapshot& fit, int lookbackSamples);

        /** The read and inject markers of every active slot; `valueAt` gives
            the height of a read position. */
        void paintMarkers (juce::Graphics&,
            juce::Rectangle<float> plot,
            const std::function<float (double)>& yOf,
            const std::function<double (double)>& valueAt);

        /** The leftmost x for a label whose top is at y. */
        float leftOfLabels (float y) const noexcept { return y < (float) cornerHeight ? (float) topLeftInset : 0.0f; }

        float xOfTime (juce::Rectangle<float> plot, double samples) const;
        double timeOfX (juce::Rectangle<float> plot, float x) const;

        ScopeFeed& feed;
        int topRightInset = 0;
        int topLeftInset = 0;
        bool regionNamesShown = true;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeView)
    };
}
