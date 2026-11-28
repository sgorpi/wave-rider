/*  Wave Rider — tests for the scope data path
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <dsp/ScopeSnapshot.h>

// The scope data, docs/architecture.md "Scope data".

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;

    void processNoise (PluginProcessor& plugin, int numBlocks, juce::Random& random, std::vector<float>* lastInput = nullptr)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int b = 0; b < numBlocks; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (ch, i, 0.5f * (random.nextFloat() * 2.0f - 1.0f));

            if (lastInput != nullptr)
                lastInput->assign (buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);

            plugin.processBlock (buffer, midi);
        }
    }
}

TEST_CASE ("The scope evaluates the polynomial from its coefficients", "[scope]")
{
    juce::Random random (11);

    for (const auto window : { 3, 10, 96, 441 })
    {
        PolyFit fit;
        fit.prepare (window);
        fit.configure (window);

        for (int i = 0; i < 3 * window; ++i)
            fit.update (random.nextDouble() * 2.0 - 1.0);

        std::array<double, PolyFit::numCoefficients> coefficients {};
        fit.getNormalisedCoefficients (coefficients);

        for (int degree = 0; degree <= PolyFit::maxDegree; ++degree)
        {
            for (const auto x : { -10.0, 0.0, 0.5 * (window - 1), (double) window - 1.0, window + 20.5 })
            {
                const auto expected = fit.evaluate (x, degree);
                const auto actual = PolyFit::evaluateNormalised (coefficients, window, x, degree);
                CHECK (actual == Catch::Approx (expected).epsilon (1.0e-9).margin (1.0e-12));
            }
        }
    }
}

TEST_CASE ("The latest-value exchange hands over the newest value", "[scope]")
{
    LatestValueExchange<int> exchange;

    CHECK_FALSE (exchange.fetch());

    exchange.getWriteBuffer() = 1;
    exchange.publish();
    exchange.getWriteBuffer() = 2;
    exchange.publish();

    REQUIRE (exchange.fetch());
    CHECK (exchange.getReadBuffer() == 2);
    CHECK_FALSE (exchange.fetch());
    CHECK (exchange.getReadBuffer() == 2);

    exchange.getWriteBuffer() = 3;
    exchange.publish();
    REQUIRE (exchange.fetch());
    CHECK (exchange.getReadBuffer() == 3);
}

TEST_CASE ("The processor publishes scope snapshots only while someone watches", "[scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);
    juce::Random random (3);
    auto& exchange = plugin.getScopeExchange();

    processNoise (plugin, 20, random);
    CHECK_FALSE (exchange.fetch());

    plugin.addScopeViewer();
    processNoise (plugin, 20, random);
    REQUIRE (exchange.fetch());

    const auto& snapshot = exchange.getReadBuffer();

    SECTION ("the snapshot holds the fit with 50 ms of input after it")
    {
        CHECK (snapshot.sampleRate == sampleRate);
        CHECK (snapshot.numSamples == 7200); // 150 ms
        CHECK (snapshot.getFutureSamples() == 2400); // 50 ms
        CHECK (snapshot.getPastSamples() == 4799);
        CHECK (snapshot.windowSamples == 96); // 2 ms
        CHECK (snapshot.degree == 3);
        CHECK (snapshot.lookbackSamples == 0);

        CHECK (snapshot.slots[0].on);
        CHECK (snapshot.slots[0].positionSamples == plugin.getSlotFrame (0).positionSamples);

        for (size_t n = 1; n < snapshot.slots.size(); ++n)
            CHECK_FALSE (snapshot.slots[n].on);
    }
    SECTION ("no more than the maximum rate")
    {
        int fetched = 0;

        for (int b = 0; b < (int) sampleRate / blockSize; ++b)
        {
            processNoise (plugin, 1, random);

            if (exchange.fetch())
                ++fetched;
        }

        CHECK (fetched >= 25);
        CHECK (fetched <= (int) PluginProcessor::maxScopeRateHz + 1);
    }

    SECTION ("the inject positions are limited as the audio path limits them")
    {
        plugin.apvts.getParameter ("slot2On")->setValueNotifyingHost (1.0f);
        auto* inject = plugin.apvts.getParameter ("slot2InjectMs");
        inject->setValueNotifyingHost (inject->convertTo0to1 (-10.0f)); // Lookback is 0

        processNoise (plugin, 20, random);
        REQUIRE (exchange.fetch());
        CHECK (exchange.getReadBuffer().slots[1].on);
        CHECK (exchange.getReadBuffer().slots[1].injectSamples == 0.0);
    }

    SECTION ("nothing after the last viewer left")
    {
        plugin.removeScopeViewer();
        processNoise (plugin, 20, random);
        CHECK_FALSE (exchange.fetch());
    }
}

TEST_CASE ("The scope's fit lines up with its input on both sides", "[scope]")
{
    // A ramp: the fit reproduces it exactly, inside the window and when it
    // extrapolates, so the fit and the input only agree if they line up.
    // At default settings the pre-filter is out of the path and the input
    // gain is 0 dB, so the history is the input itself.
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);
    plugin.addScopeViewer();

    constexpr double slope = 1.0e-5;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    int n = 0;

    for (int b = 0; b < 20; ++b)
    {
        for (int i = 0; i < blockSize; ++i, ++n)
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, (float) (slope * n));

        plugin.processBlock (buffer, midi);
    }

    auto& exchange = plugin.getScopeExchange();
    REQUIRE (exchange.fetch());
    const auto& snapshot = exchange.getReadBuffer();

    // Consecutive input samples are one step apart on both sides of the fit.
    for (const auto offset : { -4000, -95, -1, 0, 1, 50, 2400 })
        CHECK (snapshot.inputAt (offset) - snapshot.inputAt (offset - 1) == Catch::Approx (slope).margin (1.0e-7));

    // Off by one sample would be off by the slope, ten times the margin. Far
    // beyond the window the extrapolation magnifies the input's float
    // rounding, so only nearby positions are checked.
    for (const auto offset : { -95, -40, 0, 1, 30 })
    {
        INFO (offset);
        CHECK (snapshot.evaluate (offset) == Catch::Approx (snapshot.inputAt (offset)).margin (1.0e-6));
    }
}

TEST_CASE ("Publishing the scope does not allocate", "[scope]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);
    plugin.addScopeViewer();

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    juce::Random random (5);
    int allocations = 0;

    for (int b = 0; b < 200; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, random.nextFloat() - 0.5f);

        AllocationCounter counter;
        plugin.processBlock (buffer, midi);
        allocations += counter.count();
    }

    CHECK (allocations == 0);
    CHECK (plugin.getScopeExchange().fetch());
}
