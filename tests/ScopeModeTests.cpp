/*  Wave Rider — tests for the scope's modes: time axis, Response and Step
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <dsp/WetResponse.h>
#include <ui/ScopeView.h>

#include <complex>
#include <numbers>
#include <set>

// The scope's modes, docs/architecture.md "Scope views".

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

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

    double dtftDb (const std::vector<float>& signal, double cyclesPerSample, double scale)
    {
        std::complex<double> sum;

        for (size_t n = 0; n < signal.size(); ++n)
            sum += (double) signal[n] * std::polar (1.0, -2.0 * std::numbers::pi * cyclesPerSample * (double) n);

        return 20.0 * std::log10 (std::abs (sum) / scale);
    }
}

TEST_CASE ("The orthonormal basis gives the fit's own filter", "[scope][response]")
{
    juce::Random random (17);

    for (const auto window : { 3, 12, 96, 500 })
    {
        PolyFit fit;
        fit.prepare (window);
        fit.configure (window);
        std::vector<double> samples;

        for (int i = 0; i < window; ++i)
        {
            samples.push_back (random.nextDouble() * 2.0 - 1.0);
            fit.update (samples.back());
        }

        std::array<double, PolyFit::numCoefficients> at {}, phi {};

        for (const auto x : { -5.0, 0.0, 0.5 * (window - 1), (double) window - 1.0, 2.0 * window + 0.3 })
        {
            PolyFit::orthonormalBasis (window, x, at);

            for (int degree = 0; degree <= juce::jmin (PolyFit::maxDegree, window - 1); ++degree)
            {
                // h (j) = Σ_k φ_k (x) φ_k (j) applied to the window.
                double value = 0.0;

                for (int j = 0; j < window; ++j)
                {
                    PolyFit::orthonormalBasis (window, j, phi);
                    double tap = 0.0;

                    for (int k = 0; k <= degree; ++k)
                        tap += at[(size_t) k] * phi[(size_t) k];

                    value += tap * samples[(size_t) j];
                }

                const auto expected = fit.evaluate (x, degree);
                CHECK (value == Catch::Approx (expected).epsilon (1.0e-8).margin (1.0e-9 * (1.0 + std::abs (expected))));
            }
        }
    }
}

TEST_CASE ("A slot's response is the spectrum of the fit's taps", "[scope][response]")
{
    WetResponse response;

    for (const auto& [window, degree, position] : { std::tuple { 96, 3, 48.0 }, std::tuple { 20, 8, 20.0 }, std::tuple { 480, 1, -100.0 }, std::tuple { 33, 5, 0.0 } })
    {
        response.prepare (sampleRate, window);

        // The taps, newest first: an impulse pushed through the fit.
        PolyFit fit;
        fit.prepare (window);
        fit.configure (window);
        std::vector<double> taps;

        for (int m = 0; m < window; ++m)
        {
            fit.update (m == 0 ? 1.0 : 0.0);
            taps.push_back (fit.evaluate ((window - 1) + position, degree));
        }

        double largest = 0.0;

        for (int p = 0; p < WetResponse::numPoints; ++p)
            largest = std::max (largest, std::abs (response.slotResponse (p, position, degree)));

        for (int p = 0; p < WetResponse::numPoints; p += 15)
        {
            std::complex<double> expected;
            const auto f = response.getFrequencyHz (p) / sampleRate;

            for (size_t m = 0; m < taps.size(); ++m)
                expected += taps[m] * std::polar (1.0, -2.0 * std::numbers::pi * f * (double) m);

            const auto actual = response.slotResponse (p, position, degree);
            INFO ("window " << window << ", degree " << degree << ", " << response.getFrequencyHz (p) << " Hz");
            CHECK (std::abs (actual - expected) < 1.0e-9 * largest);
        }
    }
}

TEST_CASE ("The Response view matches the plugin's own impulse response", "[scope][response]")
{
    struct Setting
    {
        const char* name;
        std::vector<std::pair<const char*, float>> values;
    };

    const std::vector<Setting> settings {
        { "two slots, pre-filter and Peak Cut",
            { { "polyDegree", 3.0f },
                { "polyWindowMs", 2.0f },
                { "slot1PosMs", 1.0f },
                { "slot2On", 1.0f },
                { "slot2PosMs", -0.5f },
                { "slot2InjectMs", 0.5f },
                { "slot2GainDb", -6.0f },
                { "slot2Invert", 1.0f },
                { "peakCutDb", -6.0f },
                { "preFilterHz", 4000.0f } } },
        { "far beyond the window, with Tame",
            { { "polyDegree", 6.0f },
                { "polyWindowMs", 1.0f },
                { "slot1PosMs", 0.0f },
                { "slot3On", 1.0f },
                { "slot3PosMs", 2.0f },
                { "slot3Tame", 1.0f },
                { "slot3InjectMs", 1.0f },
                { "slot3GainDb", -12.0f },
                { "peakCutDb", -12.0f } } },
        { "degree 1, a long window",
            { { "polyDegree", 1.0f },
                { "polyWindowMs", 20.0f },
                { "slot1PosMs", 5.0f },
                { "slot4On", 1.0f },
                { "slot4PosMs", -12.0f },
                { "slot4InjectMs", 3.0f } } },
    };

    for (const auto& setting : settings)
    {
        INFO (setting.name);

        PluginProcessor plugin;
        plugin.prepareToPlay (sampleRate, blockSize);
        plugin.addScopeViewer();

        for (const auto& [id, value] : setting.values)
            setParam (plugin, id, value);

        // Silence until every glide has settled.
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int b = 0; b < 50; ++b)
        {
            buffer.clear();
            plugin.processBlock (buffer, midi);
        }

        auto& exchange = plugin.getScopeExchange();
        REQUIRE (exchange.fetch());
        const auto snapshot = std::make_unique<ScopeSnapshot> (exchange.getReadBuffer());

        // A small impulse, so no ceiling or limit is reached.
        constexpr float amplitude = 1.0e-5f;
        std::vector<float> output;

        for (int b = 0; b < 32; ++b)
        {
            buffer.clear();

            if (b == 0)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, 0, amplitude);

            plugin.processBlock (buffer, midi);
            output.insert (output.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
        }

        WetResponse response;
        response.prepare (sampleRate, snapshot->windowSamples);
        response.compute (*snapshot);
        REQUIRE (response.hasCurves());

        // Away from deep notches, where a dB comparison means little.
        int compared = 0;

        for (int p = 0; p < WetResponse::numPoints; p += 3)
        {
            const auto expected = (double) response.getSumDb (p);

            if (expected < response.getHighestDb() - 40.0f)
                continue;

            ++compared;
            const auto measured = dtftDb (output, response.getFrequencyHz (p) / sampleRate, amplitude);
            INFO (response.getFrequencyHz (p) << " Hz");
            CHECK (measured == Catch::Approx (expected).margin (0.1));
        }

        CHECK (compared > 40);
    }
}

TEST_CASE ("Computing the Response does not allocate", "[scope][response]")
{
    WetResponse response;
    ScopeMoment moment;
    moment.windowSamples = 96;
    moment.degree = 3;
    moment.slots[0] = { true, 48.0, 10.0, 1.0, 0.0, 48.0, 10.0, 10.0 };
    moment.preFilterAmount = 1.0;
    moment.preFilterHz = 3000.0;
    moment.peakCutDb = -6.0;

    AllocationCounter counter;
    response.prepare (sampleRate, 96);
    response.compute (moment);
    response.prepare (sampleRate, 200);
    response.compute (moment);
    CHECK (counter.count() == 0);
    CHECK (response.hasCurves());
}

TEST_CASE ("Scope scales round to steady values", "[scope]")
{
    using Feed = ui::ScopeFeed;

    CHECK (Feed::roundUpTo125 (0.3) == Catch::Approx (0.5));
    CHECK (Feed::roundUpTo125 (1.0) == Catch::Approx (1.0));
    CHECK (Feed::roundUpTo125 (1.01) == Catch::Approx (2.0));
    CHECK (Feed::roundUpTo125 (4.9) == Catch::Approx (5.0));
    CHECK (Feed::roundUpTo125 (7.0) == Catch::Approx (10.0));
    CHECK (Feed::roundUpTo125 (12.6) == Catch::Approx (20.0));
    CHECK (Feed::roundUpTo125 (50.0) == Catch::Approx (50.0));

    CHECK (Feed::roundUpDb (-7.0) == Catch::Approx (-6.0));
    CHECK (Feed::roundUpDb (0.0) == Catch::Approx (0.0));
    CHECK (Feed::roundUpDb (3.0) == Catch::Approx (6.0));
    CHECK (Feed::roundUpDb (25.0) == Catch::Approx (30.0));
    CHECK (Feed::roundUpDb (50.0) == Catch::Approx (60.0));
    CHECK (Feed::roundUpDb (100.0) == Catch::Approx (120.0));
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
    ui::ScopeFeed feed (plugin);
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
    ui::ScopeFeed feed (plugin);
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

TEST_CASE ("The Step view draws the fit of a step at the window's centre", "[scope]")
{
    for (const auto& [degree, windowMs] : { std::pair { 3.0f, 2.0f }, std::pair { 8.0f, 0.5f }, std::pair { 1.0f, 10.0f }, std::pair { 5.0f, 0.1f } })
    {
        PluginProcessor plugin;
        plugin.prepareToPlay (sampleRate, blockSize);
        setParam (plugin, "polyDegree", degree);
        setParam (plugin, "polyWindowMs", windowMs);

        ui::ScopeFeed feed (plugin);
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
            fit.update (2 * j > window - 1 ? 1.0 : (2 * j == window - 1 ? 0.5 : 0.0));

        for (const auto p : { -(window - 1.0), -window / 2.0, 0.0, window / 2.0, (double) window, 3.0 * window })
            CHECK (feed.evaluateStep (p) == Catch::Approx (fit.evaluate ((window - 1) + p, (int) degree)).epsilon (1.0e-9).margin (1.0e-12));

        // Symmetric around the centre: half way up there.
        CHECK (feed.evaluateStep (-(window - 1.0) / 2.0) == Catch::Approx (0.5).margin (1.0e-9));

        // The scale covers the step and the fit over the window.
        CHECK (feed.getStepLow() < 0.0);
        CHECK (feed.getStepHigh() > 1.0);
    }
}
