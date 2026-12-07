/*  Wave Rider — the scope: input and fit around the newest sample
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ScopeView.h"

#include "../PluginProcessor.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    namespace
    {
        // How fast the view narrows again: a time constant, so it behaves
        // the same at every redraw rate.
        constexpr double shrinkSeconds = 0.25;

        double approach (double current, double target, double frameSeconds)
        {
            if (target > current)
                return target;

            return current + (1.0 - std::exp (-frameSeconds / shrinkSeconds)) * (target - current);
        }

        // A grid step in ms that gives at most about ten lines.
        double gridStepMs (double spanMs)
        {
            for (const auto step : { 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0 })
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
    }

    ScopeFeed::ScopeFeed (PluginProcessor& p)
        : processor (p)
    {
        processor.addScopeViewer();
        setRateHz (15);
    }

    ScopeFeed::~ScopeFeed()
    {
        jassert (views.empty()); // the views go first
        stopTimer();
        processor.removeScopeViewer();
    }

    void ScopeFeed::setFrozen (bool shouldFreeze)
    {
        frozen = shouldFreeze;

        for (auto* view : views)
            view->repaint();
    }

    void ScopeFeed::setRateHz (int hz)
    {
        if (hz == rateHz)
            return;

        rateHz = juce::jmax (1, hz);
        startTimerHz (rateHz);
    }

    void ScopeFeed::timerCallback()
    {
        update();

        for (auto* view : views)
            if (view->isShowing())
                view->repaint();
    }

    bool ScopeFeed::update()
    {
        if (frozen)
            return false;

        auto& exchange = processor.getScopeExchange();

        if (! exchange.fetch())
            return false;

        shown = &exchange.getReadBuffer();

        for (auto* view : views)
            view->updateView (*shown);

        return true;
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

    void ScopeView::updateView (const ScopeSnapshot& s)
    {
        // Wide enough for the window, the Lookback and every marker, the
        // same on both sides of the fit.
        const double window = s.windowSamples;
        double half = juce::jmax (window * 1.2, (double) s.lookbackSamples * 1.1);

        for (const auto& slot : s.slots)
            if (slot.on)
                half = juce::jmax (half, std::abs (slot.positionSamples) * 1.1, std::abs (slot.injectSamples) * 1.1);

        half = juce::jlimit (2.0, (double) juce::jmax (2, juce::jmin (s.getPastSamples(), s.getFutureSamples())), half);

        const auto frameSeconds = 1.0 / juce::jmax (1, feed.getRateHz());
        viewHalf = approach (viewHalf, half, frameSeconds);

        // Vertical scale from the input in view.
        double peak = 0.0;
        const auto reach = (int) std::ceil (viewHalf);

        for (int offset = -reach; offset <= reach; ++offset)
            peak = juce::jmax (peak, (double) std::abs (s.inputAt (offset)));

        viewPeak = approach (viewPeak, juce::jmax (peak, 0.01), frameSeconds);
    }

    void ScopeView::paint (juce::Graphics& g)
    {
        g.fillAll (colours::scopeBackground);

        const auto plot = getLocalBounds().toFloat().reduced (6.0f, 4.0f).withTrimmedBottom (14.0f);

        const auto* shown = feed.getSnapshot();

        if (shown == nullptr || viewHalf <= 0.0)
        {
            g.setColour (colours::dimText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText ("Waiting for audio", plot, juce::Justification::centred);
            return;
        }

        const auto& s = *shown;
        const auto samplesPerMs = s.sampleRate / 1000.0;
        const auto span = 2.0 * viewHalf;
        const auto xOf = [&] (double t) { return plot.getX() + (float) ((t + viewHalf) / span) * plot.getWidth(); };
        const auto tOf = [&] (float x) { return (double) (x - plot.getX()) / plot.getWidth() * span - viewHalf; };
        const auto range = viewPeak * 1.25;
        const auto yOf = [&] (double v) {
            const auto limited = std::isfinite (v) ? juce::jlimit (-range * 4.0, range * 4.0, v) : range * 4.0;
            return plot.getCentreY() - (float) (limited / range) * plot.getHeight() / 2.0f;
        };

        // After the fit, the window and the lookback.
        const auto afterFit = juce::Rectangle<float>::leftTopRightBottom (xOf (0.0), plot.getY(), plot.getRight(), plot.getBottom());
        g.setColour (colours::pearl.withAlpha (0.025f));
        g.fillRect (afterFit);
        g.setFont (juce::FontOptions (10.5f));
        g.setColour (colours::dimText.withAlpha (0.8f));

        if (regionNamesShown)
            g.drawText ("after the fit", afterFit.withHeight (14.0f).withTrimmedRight ((float) topRightInset).reduced (4.0f, 0.0f), juce::Justification::centredRight, false);

        const auto window = (double) s.windowSamples;
        const auto windowArea = juce::Rectangle<float>::leftTopRightBottom (xOf (-(window - 1.0)), plot.getY(), xOf (0.0), plot.getBottom());
        g.setColour (colours::foam.withAlpha (0.06f));
        g.fillRect (windowArea);

        if (regionNamesShown)
            g.drawText ("window", windowArea.withHeight (14.0f).reduced (4.0f, 0.0f), juce::Justification::centredLeft, false);

        if (s.lookbackSamples > 0)
        {
            const auto lookback = juce::Rectangle<float>::leftTopRightBottom (xOf (-(double) s.lookbackSamples), plot.getBottom() - 6.0f, xOf (0.0), plot.getBottom());
            g.setColour (colours::pearlShade.withAlpha (0.3f));
            g.fillRect (lookback);
            g.setColour (colours::dimText.withAlpha (0.8f));

            if (regionNamesShown)
                g.drawText ("lookback", lookback.translated (0.0f, -14.0f).withHeight (14.0f).reduced (4.0f, 0.0f), juce::Justification::centredLeft, false);
        }

        // Grid.
        const auto spanMs = span / samplesPerMs;
        const auto stepMs = gridStepMs (spanMs);
        g.setFont (juce::FontOptions (10.0f));

        for (auto k = std::ceil (-viewHalf / samplesPerMs / stepMs); k * stepMs <= viewHalf / samplesPerMs; k += 1.0)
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

        g.setColour (colours::scopeGrid);
        g.drawHorizontalLine (juce::roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());

        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());

        // Input: a line through the samples, or one min/max line per pixel
        // once there are more than three samples to a pixel. What came after
        // the fit is drawn in a lighter tint.
        const auto pixelsPerSample = plot.getWidth() / span;
        const auto reach = juce::jmin ((int) std::ceil (viewHalf) + 1, s.getPastSamples(), s.getFutureSamples());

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
        double from = -(window - 1.0), to = 0.0;

        for (const auto& slot : s.slots)
        {
            if (slot.on)
            {
                from = juce::jmin (from, slot.positionSamples);
                to = juce::jmax (to, slot.positionSamples);
            }
        }

        const auto drawFit = [&] (double t0, double t1, float thickness, float alpha) {
            if (t1 <= t0)
                return;

            juce::Path curve;
            const auto x0 = juce::jmax (plot.getX(), xOf (t0));
            const auto x1 = juce::jmin (plot.getRight(), xOf (t1));

            if (x1 <= x0)
                return;

            curve.startNewSubPath (x0, yOf (s.evaluate (juce::jlimit (t0, t1, tOf (x0)))));

            for (auto x = juce::jmin (x0 + 1.0f, x1);; x = juce::jmin (x + 1.0f, x1))
            {
                curve.lineTo (x, yOf (s.evaluate (juce::jlimit (t0, t1, tOf (x)))));

                if (x >= x1)
                    break;
            }

            g.setColour (colours::scopeFit.withAlpha (alpha));
            g.strokePath (curve, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };

        drawFit (from, -(window - 1.0), 1.4f, 0.55f);
        drawFit (-(window - 1.0), 0.0, 2.2f, 1.0f);
        drawFit (0.0, to, 1.4f, 0.55f);

        // Slot markers: a dot where the slot reads, a diamond where its value lands.
        g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));

        for (size_t n = 0; n < s.slots.size(); ++n)
        {
            const auto& slot = s.slots[n];

            if (! slot.on)
                continue;

            const auto colour = colours::slot ((int) n);
            const auto value = s.evaluate (slot.positionSamples);
            const auto unclamped = yOf (value);
            const auto y = juce::jlimit (plot.getY() + 7.0f, plot.getBottom() - 7.0f, unclamped);
            const auto offScale = std::abs (y - unclamped) > 0.5f; // or not finite
            const auto read = juce::Point<float> (juce::jlimit (plot.getX(), plot.getRight(), xOf (slot.positionSamples)), y);
            const auto lands = juce::Point<float> (juce::jlimit (plot.getX(), plot.getRight(), xOf (slot.injectSamples)), y);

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

            if (offScale || ! std::isfinite (unclamped))
            {
                // The value is beyond the scale: an arrow pointing to it.
                const auto up = ! (unclamped > plot.getCentreY());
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

        g.restoreState();

        if (feed.isFrozen())
        {
            g.setColour (colours::slot (2));
            g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
            g.drawText ("FROZEN", plot.reduced (6.0f, 4.0f).withTrimmedRight ((float) topRightInset), juce::Justification::topRight, false);
        }
    }
}
