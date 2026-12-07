/*  Wave Rider — the scope: input and fit around the newest sample, the wet
    response, and the fit of a step
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "../dsp/PolyFit.h"
#include "../dsp/ScopeSnapshot.h"
#include "../dsp/WetResponse.h"
#include <juce_gui_basics/juce_gui_basics.h>

class PluginProcessor;

namespace ui
{
    class ScopeView;

    /** What the scope shows. The names are saved in the `Editor` child. */
    enum class ScopeMode {
        live, // the input around the fit, the fit, the slots
        response, // the wet path's magnitude response
        step // the fit of a still unit step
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

    /*  The one reader of the processor's scope snapshots, and what the views
        draw from it. The exchange has a single reader, so the strip and the
        large view share one feed.

        The feed fetches markerRateHz times per second, so the slot markers
        move smoothly in every mode. In Live it copies the input and the fit
        only at the chosen rate, which keeps the wave readable. The feed also
        keeps the time axis, the Response curves and the Step fit, so both
        views agree. Frozen, it fetches nothing and everything stands still.
    */
    class ScopeFeed : private juce::Timer
    {
      public:
        static constexpr int markerRateHz = 30;

        /** The Response view's range below its top. */
        static constexpr double responseRangeDb = 48.0;

        /** The time axis never gets shorter than this on either side. */
        static constexpr double shortestHalfMs = 0.1;

        explicit ScopeFeed (PluginProcessor& processor);
        ~ScopeFeed() override;

        void setFrozen (bool shouldFreeze);
        bool isFrozen() const noexcept { return frozen; }

        /** How often the Live wave is copied; one of editorState::scopeRatesHz. */
        void setRateHz (int hz);
        int getRateHz() const noexcept { return rateHz; }

        void setMode (ScopeMode newMode);
        ScopeMode getMode() const noexcept { return mode; }

        /** Fetches a new snapshot if there is one and not frozen, and updates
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

        /** The Response view's curves and the top of its scale in dB. */
        const WetResponse& getResponse() const noexcept { return *response; }
        double getResponseTopDb() const noexcept { return responseTop.get(); }

        /** The Step view: the fit of a unit step at the window's centre. */
        double evaluateStep (double positionSamples) const noexcept;
        int getStepWindowSamples() const noexcept { return stepWindow; }
        double getStepLow() const noexcept { return stepLow; }
        double getStepHigh() const noexcept { return stepHigh; }

        /** The time the axis needs either side, in ms, before it is rounded:
            the window, the Lookback, and every active slot's reach plus a
            small margin. */
        static double neededHalfMs (const ScopeSnapshot& snapshot) noexcept;

        /** The next value up in 1, 2, 5, 10, 20, ... */
        static double roundUpTo125 (double value) noexcept;

        /** Rounded up to whole 6 dB up to +48 dB, 12 dB up to +96 dB, and
            24 dB above that, so a growing curve rarely moves the scale. */
        static double roundUpDb (double db) noexcept;

      private:
        friend class ScopeView;

        void timerCallback() override;
        void updateTimeAxis (double elapsedSeconds);
        void updateWavePeak (double elapsedSeconds);
        void updateResponse (double elapsedSeconds);
        void updateStep();

        PluginProcessor& processor;
        const ScopeSnapshot* latest = nullptr;
        std::unique_ptr<ScopeSnapshot> wave;
        bool hasWave = false;
        bool frozen = false;
        int rateHz = 0;
        ScopeMode mode = ScopeMode::live;
        std::vector<ScopeView*> views;

        double lastTickMs = 0.0;
        double pendingSeconds = 0.0; // since the last fetched snapshot
        double sinceWave = 0.0; // since the wave was last copied
        double samplesPerMs = 48.0;

        HeldScale halfSpanMs;
        double wavePeak = 0.1;

        std::unique_ptr<WetResponse> response;
        HeldScale responseTop;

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

        Response: the magnitude of the wet path over frequency, bold for the
        sum of the slots, faint for each slot.

        Step: the fit of a still unit step at the centre of the window, out
        to the slots' reach, with the slot markers on it.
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
        void setRateHz (int hz) { feed.setRateHz (hz); }
        int getRateHz() const noexcept { return feed.getRateHz(); }
        bool update() { return feed.update(); }
        const ScopeSnapshot* getSnapshot() const noexcept { return feed.getSnapshot(); }

        /** Keeps the top right corner free of labels, for controls laid over it. */
        void setTopRightInset (int width) { topRightInset = width; }

        /** Leaves out the names of the regions (window, after the fit,
            lookback), for a view too small to hold them. */
        void setRegionNamesShown (bool shouldShow) { regionNamesShown = shouldShow; }

        void paint (juce::Graphics&) override;

      private:
        void paintLive (juce::Graphics&, juce::Rectangle<float> plot);
        void paintStep (juce::Graphics&, juce::Rectangle<float> plot);
        void paintResponse (juce::Graphics&, juce::Rectangle<float> plot);

        /** The regions and the time grid of Live and Step. */
        void paintTimeAxis (juce::Graphics&, juce::Rectangle<float> plot, const ScopeSnapshot& fit, int lookbackSamples);

        /** The read and inject markers of every active slot; `valueAt` gives
            the height of a read position. */
        void paintMarkers (juce::Graphics&,
            juce::Rectangle<float> plot,
            const std::function<float (double)>& yOf,
            const std::function<double (double)>& valueAt);

        float xOfTime (juce::Rectangle<float> plot, double samples) const;
        double timeOfX (juce::Rectangle<float> plot, float x) const;

        ScopeFeed& feed;
        int topRightInset = 0;
        bool regionNamesShown = true;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeView)
    };
}
