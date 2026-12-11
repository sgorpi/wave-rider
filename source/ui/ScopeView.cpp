/*  Wave Rider — the scope: input and fit around the newest sample, and the
    fit of a step
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ScopeView.h"

#include "EditorState.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    namespace
    {
        // How fast the Live view's vertical scale narrows again: a time
        // constant, so it behaves the same at every redraw rate.
        constexpr double peakShrinkSeconds = 0.25;

        // The Step view shows the fit up to this far beyond the step's 0 and 1;
        // further out the markers point off the scale.
        constexpr double stepOvershootLimit = 1.5;

        // A grid step in ms that gives at most about ten lines.
        double gridStepMs (double spanMs)
        {
            for (const auto step : { 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0 })
                if (spanMs / step <= 10.0)
                    return step;

            return 100.0;
        }

        juce::String formatMs (double ms)
        {
            if (std::abs (ms) < 1.0e-9)
                return "0";

            const auto decimals = std::abs (ms - std::round (ms)) > 1.0e-6 ? (std::abs (ms * 10.0 - std::round (ms * 10.0)) > 1.0e-6 ? 2 : 1) : 0;
            return (ms > 0.0 ? "+" : "") + juce::String (ms, decimals) + " ms";
        }

        void drawDiamond (juce::Graphics& g, juce::Point<float> centre, float size)
        {
            juce::Path p;
            p.addQuadrilateral (centre.x, centre.y - size, centre.x + size, centre.y, centre.x, centre.y + size, centre.x - size, centre.y);
            g.fillPath (p);
        }

        /** A curve over t0 .. t1 (in samples), one point per pixel, inside the plot. */
        void strokeCurve (juce::Graphics& g,
            juce::Rectangle<float> plot,
            const std::function<float (double)>& xOf,
            const std::function<double (float)>& tOf,
            const std::function<float (double)>& yOf,
            const std::function<double (double)>& valueAt,
            double t0,
            double t1,
            float thickness,
            juce::Colour colour)
        {
            if (t1 <= t0)
                return;

            const auto x0 = juce::jmax (plot.getX(), xOf (t0));
            const auto x1 = juce::jmin (plot.getRight(), xOf (t1));

            if (x1 <= x0)
                return;

            juce::Path curve;
            curve.startNewSubPath (x0, yOf (valueAt (juce::jlimit (t0, t1, tOf (x0)))));

            for (auto x = juce::jmin (x0 + 1.0f, x1);; x = juce::jmin (x + 1.0f, x1))
            {
                curve.lineTo (x, yOf (valueAt (juce::jlimit (t0, t1, tOf (x)))));

                if (x >= x1)
                    break;
            }

            g.setColour (colour);
            g.strokePath (curve, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        /** The range of read positions the fit is drawn over: the window and
            every active slot's reach and position. */
        juce::Range<double> fitSpan (const ScopeSnapshot& s, int windowSamples)
        {
            double from = -(windowSamples - 1.0), to = 0.0;

            for (const auto& slot : s.slots)
            {
                if (!slot.on)
                    continue;

                for (const auto t : { slot.reachLow, slot.reachHigh, slot.positionSamples })
                {
                    if (std::isfinite (t))
                    {
                        from = juce::jmin (from, t);
                        to = juce::jmax (to, t);
                    }
                }
            }

            return { from, to };
        }
    }

    //==============================================================================
    double HeldScale::update (double target, bool canShrink, double elapsedSeconds) noexcept
    {
        if (!started || target > value)
        {
            started = true;
            value = target;
            below = 0.0;
        }
        else if (!canShrink || target >= value)
        {
            below = 0.0;
        }
        else if ((below += elapsedSeconds) >= holdSeconds)
        {
            value = target;
            below = 0.0;
        }

        return value;
    }

    //==============================================================================
    ScopeFeed::ScopeFeed (ScopeCapture& s)
        : scope (s),
          wave (std::make_unique<ScopeSnapshot>())
    {
        scope.addViewer();
        rateHz = editorState::defaultScopeRateHz;
        startTimerHz (markerRateHz);
    }

    ScopeFeed::~ScopeFeed()
    {
        jassert (views.empty()); // the views go first
        stopTimer();

        if (mode != ScopeMode::off)
            scope.removeViewer();
    }

    void ScopeFeed::setFrozen (bool shouldFreeze)
    {
        frozen = shouldFreeze;

        for (auto* view : views)
            view->repaint();
    }

    void ScopeFeed::setRateHz (double hz)
    {
        rateHz = juce::jmax (0.1, hz);
    }

    void ScopeFeed::setMode (ScopeMode newMode)
    {
        if (newMode == mode)
            return;

        const auto wasOff = std::exchange (mode, newMode) == ScopeMode::off;

        if (mode == ScopeMode::off)
        {
            stopTimer();
            scope.removeViewer();
        }
        else if (wasOff)
        {
            // The capture starts afresh at its next block; the time spent
            // Off does not count as time on the scales.
            scope.addViewer();
            lastTickMs = 0.0;
            pendingSeconds = 0.0;
            startTimerHz (markerRateHz);
        }

        // Fill in the new mode at once, also while frozen.
        if (latest != nullptr && mode == ScopeMode::step)
            updateStep();

        for (auto* view : views)
            view->repaint();
    }

    void ScopeFeed::timerCallback()
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto elapsed = lastTickMs > 0.0 ? (now - lastTickMs) / 1000.0 : 1.0 / markerRateHz;
        lastTickMs = now;

        if (!update (elapsed))
            return;

        for (auto* view : views)
            if (view->isShowing())
                view->repaint();
    }

    bool ScopeFeed::update (double elapsedSeconds)
    {
        if (frozen || mode == ScopeMode::off)
            return false;

        pendingSeconds += elapsedSeconds;
        sinceWave += elapsedSeconds;

        auto& exchange = scope.getExchange();

        if (!exchange.fetch())
            return false;

        latest = &exchange.getReadBuffer();
        samplesPerMs = latest->sampleRate / 1000.0;
        const auto elapsed = std::exchange (pendingSeconds, 0.0);

        updateTimeAxis (elapsed);

        // The wave at the chosen rate. Half a marker frame early, so that
        // jitter in the timer does not skip a copy.
        if (!hasWave || sinceWave >= 1.0 / rateHz - 0.5 / markerRateHz)
        {
            *wave = *latest;
            hasWave = true;
            updateWavePeak (std::exchange (sinceWave, 0.0));
        }

        if (mode == ScopeMode::step)
            updateStep();

        return true;
    }

    double ScopeFeed::neededHalfMs (const ScopeSnapshot& s) noexcept
    {
        // The window reaches back W - 1 samples. The markers get a little
        // more, so one at the end of its reach is not cut in half.
        double half = juce::jmax ((double) s.windowSamples, (double) s.lookbackSamples);

        for (const auto& slot : s.slots)
        {
            if (!slot.on)
                continue;

            for (const auto t : { slot.reachLow, slot.reachHigh, slot.injectReachLow, slot.injectReachHigh, slot.positionSamples, slot.injectSamples })
                if (std::isfinite (t))
                    half = juce::jmax (half, 1.05 * std::abs (t));
        }

        return half / (s.sampleRate / 1000.0);
    }

    double ScopeFeed::roundUpTo125 (double value) noexcept
    {
        if (!(value > 0.0))
            return 0.0;

        const auto decade = std::pow (10.0, std::floor (std::log10 (value)));

        for (const auto step : { 1.0, 2.0, 5.0, 10.0 })
            if (step * decade >= value * (1.0 - 1.0e-9))
                return step * decade;

        return 10.0 * decade;
    }

    void ScopeFeed::updateTimeAxis (double elapsedSeconds)
    {
        const auto& s = *latest;
        const auto needed = neededHalfMs (s);

        // The Live view has no input beyond what the snapshot holds.
        const auto limit = juce::jmax (shortestHalfMs, (double) juce::jmin (s.getPastSamples(), s.getFutureSamples()) / samplesPerMs);
        const auto target = juce::jlimit (shortestHalfMs, limit, roundUpTo125 (needed));

        halfSpanMs.update (target, needed < 0.5 * halfSpanMs.get(), elapsedSeconds);
    }

    void ScopeFeed::updateWavePeak (double elapsedSeconds)
    {
        double peak = 0.0;
        const auto reach = (int) std::ceil (getHalfSpanSamples());

        for (int offset = -reach; offset <= reach; ++offset)
            peak = juce::jmax (peak, (double) std::abs (wave->inputAt (offset)));

        const auto target = juce::jmax (peak, 0.01);

        if (target > wavePeak)
            wavePeak = target;
        else
            wavePeak += (1.0 - std::exp (-elapsedSeconds / peakShrinkSeconds)) * (target - wavePeak);
    }

    void ScopeFeed::updateStep()
    {
        const auto& s = *latest;
        const auto w = juce::jmax (1, s.windowSamples);

        // A still unit step at stepAt of the window: 0 before, 1 after, and
        // one half on a sample that falls exactly on the jump.
        if (w != stepWindow)
        {
            if (stepFit.getMaxWindowSamples() < w)
                stepFit.prepare (w);

            stepFit.configure (w);
            const auto edge = (w - 1) * stepAt;

            for (int j = 0; j < w; ++j)
                stepFit.update (j > edge ? 1.0 : (juce::exactlyEqual ((double) j, edge) ? 0.5 : 0.0));

            stepWindow = w;
        }

        // The vertical scale: the step and the fit over the window and the
        // slots' reach, which do not move with the modulation.
        const auto span = fitSpan (s, w);
        double low = 0.0, high = 1.0;
        constexpr int points = 200;

        for (int i = 0; i <= points; ++i)
        {
            const auto value = evaluateStep (span.getStart() + span.getLength() * i / points);

            if (std::isfinite (value))
            {
                low = juce::jmin (low, value);
                high = juce::jmax (high, value);
            }
        }

        low = juce::jmax (low, -stepOvershootLimit);
        high = juce::jmin (high, 1.0 + stepOvershootLimit);
        const auto pad = 0.1 * (high - low);
        stepLow = low - pad;
        stepHigh = high + pad;
    }

    double ScopeFeed::evaluateStep (double positionSamples) const noexcept
    {
        const auto degree = latest != nullptr ? latest->degree : 0;
        return stepFit.evaluate ((stepWindow - 1) + positionSamples, degree);
    }

    //==============================================================================
    ScopeView::ScopeView (ScopeFeed& f)
        : feed (f)
    {
        setOpaque (true);
        feed.views.push_back (this);
    }

    ScopeView::~ScopeView()
    {
        std::erase (feed.views, this);
    }

    float ScopeView::xOfTime (juce::Rectangle<float> plot, double samples) const
    {
        const auto half = feed.getHalfSpanSamples();
        return plot.getX() + (float) ((samples + half) / (2.0 * half)) * plot.getWidth();
    }

    double ScopeView::timeOfX (juce::Rectangle<float> plot, float x) const
    {
        const auto half = feed.getHalfSpanSamples();
        return (double) (x - plot.getX()) / plot.getWidth() * 2.0 * half - half;
    }

    void ScopeView::paint (juce::Graphics& g)
    {
        g.fillAll (colours::scopeBackground);

        const auto plot = getLocalBounds().toFloat().reduced (6.0f, 4.0f).withTrimmedBottom (14.0f);

        if (feed.getMode() == ScopeMode::off)
        {
            g.setColour (colours::dimText.withAlpha (0.6f));
            g.setFont (juce::FontOptions (13.0f));
            g.drawText ("Scope off", plot, juce::Justification::centred);
            return;
        }

        if (feed.getSnapshot() == nullptr || feed.getHalfSpanSamples() <= 0.0)
        {
            g.setColour (colours::dimText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText ("Waiting for audio", plot, juce::Justification::centred);
            return;
        }

        switch (feed.getMode())
        {
            case ScopeMode::live:
                paintLive (g, plot);
                break;
            case ScopeMode::step:
                paintStep (g, plot);
                break;
            case ScopeMode::off:
                break;
        }

        if (feed.isFrozen())
        {
            g.setColour (colours::slot (2));
            g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
            g.drawText ("FROZEN", plot.reduced (6.0f, 4.0f).withTrimmedRight ((float) topRightInset), juce::Justification::topRight, false);
        }
    }

    void ScopeView::paintTimeAxis (juce::Graphics& g, juce::Rectangle<float> plot, const ScopeSnapshot& fit, int lookbackSamples)
    {
        const auto xOf = [this, plot] (double t) { return xOfTime (plot, t); };

        // After the fit, the window and the lookback.
        const auto afterFit = juce::Rectangle<float>::leftTopRightBottom (xOf (0.0), plot.getY(), plot.getRight(), plot.getBottom());
        g.setColour (colours::pearl.withAlpha (0.025f));
        g.fillRect (afterFit);
        g.setFont (juce::FontOptions (10.5f));
        g.setColour (colours::dimText.withAlpha (0.8f));

        if (regionNamesShown)
            g.drawText ("after the fit", afterFit.withHeight (14.0f).withTrimmedRight ((float) topRightInset).reduced (4.0f, 0.0f), juce::Justification::centredRight, false);

        const auto window = (double) fit.windowSamples;
        const auto windowArea = juce::Rectangle<float>::leftTopRightBottom (juce::jmax (plot.getX(), xOf (-(window - 1.0))), plot.getY(), xOf (0.0), plot.getBottom());
        g.setColour (colours::foam.withAlpha (0.06f));
        g.fillRect (windowArea);
        g.setColour (colours::dimText.withAlpha (0.8f));

        if (regionNamesShown)
        {
            const auto label = windowArea.withHeight (14.0f).reduced (4.0f, 0.0f);
            g.drawText ("window", label.withLeft (juce::jmax (label.getX(), leftOfLabels (label.getY()) + 4.0f)), juce::Justification::centredLeft, false);
        }

        if (lookbackSamples > 0)
        {
            const auto lookback = juce::Rectangle<float>::leftTopRightBottom (juce::jmax (plot.getX(), xOf (-(double) lookbackSamples)), plot.getBottom() - 6.0f, xOf (0.0), plot.getBottom());
            g.setColour (colours::pearlShade.withAlpha (0.3f));
            g.fillRect (lookback);
            g.setColour (colours::dimText.withAlpha (0.8f));

            if (regionNamesShown)
                g.drawText ("lookback", lookback.translated (0.0f, -14.0f).withHeight (14.0f).reduced (4.0f, 0.0f), juce::Justification::centredLeft, false);
        }

        // Grid.
        const auto halfMs = feed.getHalfSpanMs();
        const auto stepMs = gridStepMs (2.0 * halfMs);
        const auto samplesPerMs = fit.sampleRate / 1000.0;
        g.setFont (juce::FontOptions (10.0f));

        for (auto k = std::ceil (-halfMs / stepMs - 1.0e-9); k * stepMs <= halfMs * (1.0 + 1.0e-9); k += 1.0)
        {
            const auto ms = k * stepMs;
            const auto x = xOf (ms * samplesPerMs);
            g.setColour (std::abs (k) < 0.5 ? colours::text.withAlpha (0.5f) : colours::scopeGrid);
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());

            // A label that would be cut at the edge is left out.
            const auto text = formatMs (ms);
            const auto textWidth = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 2.0f;
            const auto label = juce::Rectangle<float> (x - textWidth / 2.0f, plot.getBottom() + 1.0f, textWidth, 13.0f);

            if (label.getX() >= 0.0f && label.getRight() <= (float) getWidth())
            {
                g.setColour (colours::dimText);
                g.drawText (text, label, juce::Justification::centred, false);
            }
        }
    }

    void ScopeView::paintMarkers (juce::Graphics& g,
        juce::Rectangle<float> plot,
        const std::function<float (double)>& yOf,
        const std::function<double (double)>& valueAt)
    {
        const auto& s = *feed.getSnapshot();
        g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));

        // A dot where the slot reads, a diamond where its value lands.
        for (size_t n = 0; n < s.slots.size(); ++n)
        {
            const auto& slot = s.slots[n];

            if (!slot.on)
                continue;

            const auto colour = colours::slot ((int) n);
            const auto unclamped = yOf (valueAt (slot.positionSamples));
            const auto y = juce::jlimit (plot.getY() + 7.0f, plot.getBottom() - 7.0f, unclamped);
            const auto offScale = !std::isfinite (unclamped) || std::abs (y - unclamped) > 0.5f;
            const auto read = juce::Point<float> (juce::jlimit (plot.getX(), plot.getRight(), xOfTime (plot, slot.positionSamples)), y);
            const auto lands = juce::Point<float> (juce::jlimit (plot.getX(), plot.getRight(), xOfTime (plot, slot.injectSamples)), y);

            if (read.getDistanceFrom (lands) > 1.0f)
            {
                juce::Path connector;
                connector.startNewSubPath (read);
                connector.lineTo (lands);
                juce::Path dashed;
                const float dashes[] { 4.0f, 3.0f };
                juce::PathStrokeType (1.2f).createDashedStroke (dashed, connector, dashes, 2);
                g.setColour (colour.withAlpha (0.8f));
                g.fillPath (dashed);
            }

            g.setColour (colour);
            g.drawVerticalLine (juce::roundToInt (read.x), plot.getBottom() - 8.0f, plot.getBottom());
            drawDiamond (g, lands, 5.0f);

            if (offScale)
            {
                // The value is beyond the scale: an arrow pointing to it.
                const auto up = !(unclamped > plot.getCentreY());
                juce::Path arrow;
                arrow.addTriangle (read.x - 6.0f, read.y + (up ? 4.0f : -4.0f), read.x + 6.0f, read.y + (up ? 4.0f : -4.0f), read.x, read.y + (up ? -6.0f : 6.0f));
                g.fillPath (arrow);
            }
            else
            {
                g.setColour (colours::scopeBackground);
                g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (read));
                g.setColour (colour);
                g.drawEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (read), 2.0f);
            }

            g.drawText (juce::String ((int) n + 1), juce::Rectangle<float> (14.0f, 14.0f).withCentre (read.translated (0.0f, y < plot.getCentreY() ? 13.0f : -13.0f)), juce::Justification::centred, false);
        }
    }

    void ScopeView::paintLive (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        // The input and the fit come from the wave, copied at the chosen
        // rate; the markers from the newest snapshot, along the wave's fit.
        const auto& s = *feed.getWaveSnapshot();
        const auto& latest = *feed.getSnapshot();

        paintTimeAxis (g, plot, s, latest.lookbackSamples);

        const auto half = feed.getHalfSpanSamples();
        const auto span = 2.0 * half;
        const auto xOf = [this, plot] (double t) { return xOfTime (plot, t); };
        const auto tOf = [this, plot] (float x) { return timeOfX (plot, x); };
        const auto range = feed.getWavePeak() * 1.25;
        const auto yOf = [plot, range] (double v) {
            const auto limited = std::isfinite (v) ? juce::jlimit (-range * 4.0, range * 4.0, v) : range * 4.0;
            return plot.getCentreY() - (float) (limited / range) * plot.getHeight() / 2.0f;
        };

        g.setColour (colours::scopeGrid);
        g.drawHorizontalLine (juce::roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());

        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());

        // Input: a line through the samples, or one min/max line per pixel
        // once there are more than three samples to a pixel. What came after
        // the fit is drawn in a lighter tint.
        const auto pixelsPerSample = plot.getWidth() / span;
        const auto reach = juce::jmin ((int) std::ceil (half) + 1, s.getPastSamples(), s.getFutureSamples());

        const auto drawInput = [&] (int fromOffset, int toOffset, juce::Colour colour) {
            g.setColour (colour);

            if (pixelsPerSample < 0.34)
            {
                for (auto x = std::floor (xOf (fromOffset)); x < xOf (toOffset); x += 1.0f)
                {
                    const auto first = juce::jmax (fromOffset, (int) std::floor (tOf (x)));
                    const auto last = juce::jmin (toOffset, (int) std::ceil (tOf (x + 1.0f)));

                    if (last < first)
                        continue;

                    auto lo = s.inputAt (first), hi = lo;

                    for (int offset = first + 1; offset <= last; ++offset)
                    {
                        lo = juce::jmin (lo, s.inputAt (offset));
                        hi = juce::jmax (hi, s.inputAt (offset));
                    }

                    g.drawLine (x, yOf (hi) - 0.5f, x, yOf (lo) + 0.5f, 1.2f);
                }
            }
            else
            {
                juce::Path wave;
                wave.startNewSubPath (xOf (fromOffset), yOf (s.inputAt (fromOffset)));

                for (int offset = fromOffset + 1; offset <= toOffset; ++offset)
                    wave.lineTo (xOf (offset), yOf (s.inputAt (offset)));

                g.strokePath (wave, juce::PathStrokeType (1.4f));
            }
        };

        drawInput (-reach, 0, colours::scopeWave.withAlpha (0.85f));
        drawInput (0, reach, colours::scopeAhead.withAlpha (0.6f));

        // The fit: solid over the window, thinner where it extrapolates or
        // reaches back beyond the window to a slot.
        const auto window = (double) s.windowSamples;
        const auto valueAt = [&s] (double t) { return s.evaluate (t); };
        double from = -(window - 1.0), to = 0.0;

        for (const auto& slot : latest.slots)
        {
            if (slot.on && std::isfinite (slot.positionSamples))
            {
                from = juce::jmin (from, slot.positionSamples);
                to = juce::jmax (to, slot.positionSamples);
            }
        }

        strokeCurve (g, plot, xOf, tOf, yOf, valueAt, from, -(window - 1.0), 1.4f, colours::scopeFit.withAlpha (0.55f));
        strokeCurve (g, plot, xOf, tOf, yOf, valueAt, -(window - 1.0), 0.0, 2.2f, colours::scopeFit);
        strokeCurve (g, plot, xOf, tOf, yOf, valueAt, 0.0, to, 1.4f, colours::scopeFit.withAlpha (0.55f));

        paintMarkers (g, plot, yOf, valueAt);

        g.restoreState();
    }

    void ScopeView::paintStep (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        const auto& s = *feed.getSnapshot();
        paintTimeAxis (g, plot, s, s.lookbackSamples);

        const auto xOf = [this, plot] (double t) { return xOfTime (plot, t); };
        const auto tOf = [this, plot] (float x) { return timeOfX (plot, x); };
        const auto low = feed.getStepLow(), high = feed.getStepHigh();
        const auto yOf = [plot, low, high] (double v) {
            const auto range = high - low;
            const auto limited = std::isfinite (v) ? juce::jlimit (low - range, high + range, v) : high + range;
            return plot.getBottom() - (float) ((limited - low) / range) * plot.getHeight();
        };

        // The levels of the step.
        g.setFont (juce::FontOptions (10.0f));

        for (const auto level : { 0.0, 1.0 })
        {
            const auto y = yOf (level);
            g.setColour (colours::scopeGrid);
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (colours::dimText);
            const auto top = y - 13.0f;
            g.drawText (juce::String ((int) level), juce::Rectangle<float> (juce::jmax (plot.getX(), leftOfLabels (top)) + 3.0f, top, 20.0f, 12.0f), juce::Justification::centredLeft, false);
        }

        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());

        // The step itself, held on both sides.
        const auto window = (double) feed.getStepWindowSamples();
        const auto edge = xOf (feed.getStepEdgeSamples());
        juce::Path step;
        step.startNewSubPath (plot.getX(), yOf (0.0));
        step.lineTo (edge, yOf (0.0));
        step.lineTo (edge, yOf (1.0));
        step.lineTo (plot.getRight(), yOf (1.0));
        g.setColour (colours::scopeWave.withAlpha (0.85f));
        g.strokePath (step, juce::PathStrokeType (1.4f));

        // The fit: solid over the window, thinner out to the slots' reach.
        const auto valueAt = [this] (double t) { return feed.evaluateStep (t); };
        const auto span = fitSpan (s, (int) window);

        strokeCurve (g, plot, xOf, tOf, yOf, valueAt, span.getStart(), -(window - 1.0), 1.4f, colours::scopeFit.withAlpha (0.55f));
        strokeCurve (g, plot, xOf, tOf, yOf, valueAt, -(window - 1.0), 0.0, 2.2f, colours::scopeFit);
        strokeCurve (g, plot, xOf, tOf, yOf, valueAt, 0.0, span.getEnd(), 1.4f, colours::scopeFit.withAlpha (0.55f));

        paintMarkers (g, plot, yOf, valueAt);

        g.restoreState();
    }
}
