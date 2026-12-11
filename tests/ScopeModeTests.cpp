/*  Wave Rider — tests for the scope's views: time axis, live markers, Step
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/ParameterHelpers.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <ui/ScopeView.h>

#include <set>

// The scope's views, docs/architecture.md "Scope views".

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;

    void processNoise (PluginProcessor& plugin, int numBlocks, juce::Random& random)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int b = 0; b < numBlocks; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (ch, i, 0.5f * (random.nextFloat() * 2.0f - 1.0f));

            plugin.processBlock (buffer, midi);
        }
    }

    /** Enough audio for a fresh snapshot (one per 1600 samples), then one
        feed update. */
    bool step (PluginProcessor& plugin, ui::ScopeFeed& feed, juce::Random& random, double elapsedSeconds = 1.0 / 30.0)
    {
        processNoise (plugin, 4, random);
        return feed.update (elapsedSeconds);
    }
}

TEST_CASE ("The scope's time axis rounds to 1-2-5 steps", "[scope]")
{
    using Feed = ui::ScopeFeed;

    CHECK (Feed::roundUpTo125 (0.3) == Catch::Approx (0.5));
    CHECK (Feed::roundUpTo125 (1.0) == Catch::Approx (1.0));
    CHECK (Feed::roundUpTo125 (1.01) == Catch::Approx (2.0));
    CHECK (Feed::roundUpTo125 (4.9) == Catch::Approx (5.0));
    CHECK (Feed::roundUpTo125 (7.0) == Catch::Approx (10.0));
    CHECK (Feed::roundUpTo125 (12.6) == Catch::Approx (20.0));
    CHECK (Feed::roundUpTo125 (50.0) == Catch::Approx (50.0));
}

TEST_CASE ("A held scale grows at once and shrinks only after a hold", "[scope]")
{
    ui::HeldScale scale;
    constexpr double frame = 0.1;

    CHECK (scale.update (5.0, false, frame) == Catch::Approx (5.0));
    CHECK (scale.update (20.0, false, frame) == Catch::Approx (20.0));

    // Low enough to shrink, but not for long enough.
    for (int i = 0; i < 15; ++i)
        CHECK (scale.update (5.0, true, frame) == Catch::Approx (20.0));

    // A break starts the hold again.
    CHECK (scale.update (20.0, false, frame) == Catch::Approx (20.0));

    for (int i = 0; i < 19; ++i)
        CHECK (scale.update (5.0, true, frame) == Catch::Approx (20.0));

    CHECK (scale.update (5.0, true, frame) == Catch::Approx (5.0));
}

TEST_CASE ("The scope's time axis follows the reach, not the modulation", "[scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);
    ui::ScopeFeed feed (plugin.getScope());
    juce::Random random (23);

    // Slot 1 at +2 ms, swept ±12.5 ms by LFO 1 at 5 Hz.
    setParam (plugin, "slot1PosMs", 2.0f);
    setParam (plugin, "slot1Lfo1Depth", 50.0f);
    setParam (plugin, "lfo1RateHz", 5.0f);
    processNoise (plugin, 10, random);

    const std::set<double> steps { 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0 };
    double lowest = 1.0e9, highest = -1.0e9;
    int updates = 0;

    // 70 updates of 43 ms of audio: three seconds, 15 LFO cycles.
    for (int i = 0; i < 70; ++i)
    {
        if (!step (plugin, feed, random))
            continue;

        ++updates;
        const auto position = feed.getSnapshot()->slots[0].positionSamples / 48.0;
        lowest = std::min (lowest, position);
        highest = std::max (highest, position);

        // 1.05 × (2 + 12.5) ms, rounded up.
        CHECK (feed.getHalfSpanMs() == Catch::Approx (20.0));
    }

    CHECK (updates > 60);
    CHECK (highest - lowest > 20.0); // the LFO really moves the slot

    SECTION ("shrinks only after two seconds well below")
    {
        setParam (plugin, "slot1Lfo1Depth", 0.0f);
        int frames = 0;

        while (frames < 200 && !juce::exactlyEqual (feed.getHalfSpanMs(), 5.0))
        {
            if (step (plugin, feed, random, 0.05))
            {
                ++frames;
                CHECK (steps.count (feed.getHalfSpanMs()) == 1);
            }
        }

        // Two seconds of 50 ms frames, plus a few while the depth glides
        // and the snapshots catch up.
        CHECK (frames >= 38);
        CHECK (frames <= 46);
        CHECK (feed.getHalfSpanMs() == Catch::Approx (5.0)); // 1.05 × the slot at 2 ms

        SECTION ("and grows at once")
        {
            setParam (plugin, "slot1Lfo1Depth", 50.0f);

            for (int i = 0; i < 3; ++i)
                step (plugin, feed, random);

            CHECK (feed.getHalfSpanMs() == Catch::Approx (20.0));
        }
    }

    SECTION ("a small change does not move it")
    {
        setParam (plugin, "slot1PosMs", 3.0f);

        for (int i = 0; i < 80; ++i)
            step (plugin, feed, random);

        CHECK (feed.getHalfSpanMs() == Catch::Approx (20.0));
    }
}

TEST_CASE ("The scope moves the markers every frame and the wave at its rate", "[scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);
    ui::ScopeFeed feed (plugin.getScope());
    juce::Random random (29);
    feed.setRateHz (5); // every sixth frame at 30 per second
    processNoise (plugin, 10, random); // until the first snapshot is out

    const auto waveIsLatest = [&feed] {
        const auto& wave = *feed.getWaveSnapshot();
        const auto& latest = *feed.getSnapshot();
        return std::equal (wave.samples.begin(), wave.samples.begin() + wave.numSamples, latest.samples.begin());
    };

    std::vector<int> copies;

    for (int frame = 0; frame < 13; ++frame)
    {
        // A new snapshot, so new marker positions, every frame.
        REQUIRE (step (plugin, feed, random));

        if (waveIsLatest())
            copies.push_back (frame);
    }

    CHECK (copies == std::vector<int> { 0, 6, 12 });

    SECTION ("frozen, nothing moves")
    {
        feed.setFrozen (true);
        processNoise (plugin, 4, random);
        CHECK_FALSE (feed.update());
    }
}

TEST_CASE ("The Step view draws the fit of a step two thirds into the window", "[scope]")
{
    for (const auto& [degree, windowMs] : { std::pair { 3.0f, 2.0f }, std::pair { 8.0f, 0.5f }, std::pair { 1.0f, 10.0f }, std::pair { 5.0f, 0.1f } })
    {
        PluginProcessor plugin;
        plugin.prepareToPlay (sampleRate, blockSize);
        setParam (plugin, "polyDegree", degree);
        setParam (plugin, "polyWindowMs", windowMs);

        ui::ScopeFeed feed (plugin.getScope());
        feed.setMode (ui::ScopeMode::step);
        juce::Random random (31);
        processNoise (plugin, 20, random);
        REQUIRE (feed.update());

        const auto window = feed.getSnapshot()->windowSamples;
        INFO ("degree " << degree << ", window " << window);
        CHECK (feed.getStepWindowSamples() == window);

        // The same input through a fit of its own.
        PolyFit fit;
        fit.prepare (window);
        fit.configure (window);

        for (int j = 0; j < window; ++j)
            fit.update (3 * j > 2 * (window - 1) ? 1.0 : (3 * j == 2 * (window - 1) ? 0.5 : 0.0));

        for (const auto p : { -(window - 1.0), -window / 2.0, 0.0, window / 2.0, (double) window, 3.0 * window })
            CHECK (feed.evaluateStep (p) == Catch::Approx (fit.evaluate ((window - 1) + p, (int) degree)).epsilon (1.0e-9).margin (1.0e-12));

        CHECK (feed.getStepEdgeSamples() == Catch::Approx (-(window - 1.0) / 3.0));

        // The scale covers the step and the fit over the window.
        CHECK (feed.getStepLow() < 0.0);
        CHECK (feed.getStepHigh() > 1.0);
    }
}

TEST_CASE ("Every degree changes the Step view's curve", "[scope]")
{
    // A step at the window's centre is symmetric, so degree 2 would draw the
    // same curve as 1, 4 the same as 3, and so on. Off the centre, each
    // degree adds something.
    std::vector<std::vector<double>> curves;

    for (int degree = 1; degree <= PolyFit::maxDegree; ++degree)
    {
        PluginProcessor plugin;
        plugin.prepareToPlay (sampleRate, blockSize);
        setParam (plugin, "polyDegree", (float) degree);

        ui::ScopeFeed feed (plugin.getScope());
        feed.setMode (ui::ScopeMode::step);
        juce::Random random (37);
        processNoise (plugin, 20, random);
        REQUIRE (feed.update());

        const auto window = feed.getStepWindowSamples();
        auto& curve = curves.emplace_back();

        for (int i = 0; i <= 100; ++i)
            curve.push_back (feed.evaluateStep (-(window - 1.0) + 1.5 * window * i / 100.0));
    }

    for (size_t d = 1; d < curves.size(); ++d)
    {
        double largest = 0.0;

        for (size_t i = 0; i < curves[d].size(); ++i)
            largest = std::max (largest, std::abs (curves[d][i] - curves[d - 1][i]));

        INFO ("degree " << d << " to " << d + 1);
        CHECK (largest > 0.5);
    }
}

TEST_CASE ("Off takes the feed off the capture, and back on", "[scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);
    juce::Random random (41);

    {
        ui::ScopeFeed feed (plugin.getScope());
        processNoise (plugin, 1, random);
        CHECK (plugin.getScope().isActive());
        REQUIRE (step (plugin, feed, random));

        for (const auto back : { ui::ScopeMode::live, ui::ScopeMode::step, ui::ScopeMode::live })
        {
            feed.setMode (ui::ScopeMode::off);
            feed.setMode (ui::ScopeMode::off); // twice: still one viewer less
            processNoise (plugin, 1, random);
            CHECK_FALSE (plugin.getScope().isActive());
            CHECK_FALSE (step (plugin, feed, random));

            // Back on: the capture starts afresh, and snapshots come again.
            feed.setMode (back);
            processNoise (plugin, 1, random);
            CHECK (plugin.getScope().isActive());
            CHECK (step (plugin, feed, random));
        }

        // Closed while Off.
        feed.setMode (ui::ScopeMode::off);
    }

    processNoise (plugin, 1, random);
    CHECK_FALSE (plugin.getScope().isActive());

    // The viewer count is still right: a new feed opens the capture.
    ui::ScopeFeed feed (plugin.getScope());
    processNoise (plugin, 1, random);
    CHECK (plugin.getScope().isActive());
}
