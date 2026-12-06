/*  Wave Rider — tests for the slot ceiling (Hard / Log)
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/EvalSlot.h>

using Catch::Approx;

// The per-slot Ceiling (Hard / Log) before the ±16 limit and the level.
// See "Ceiling" in docs/parameters.md.

namespace
{
    constexpr double sampleRate = 48000.0;

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    EvalSlot::Frame frameWith (double ceiling, double logAmount)
    {
        EvalSlot::Frame frame;
        frame.gain = 1.0f;
        frame.ceiling = ceiling;
        frame.logAmount = logAmount;
        return frame;
    }

    // Values from tiny to astronomically large, both signs, as an extreme
    // extrapolation of the fit can give.
    std::vector<double> testValues()
    {
        std::vector<double> values { 0.0, 15.999, 16.0, 16.001, 1.0e300, std::numeric_limits<double>::max() };
        juce::Random random (61);

        for (int i = 0; i < 2000; ++i)
            values.push_back (std::pow (10.0, random.nextDouble() * 12.0 - 6.0));

        const auto n = values.size();

        for (size_t i = 0; i < n; ++i)
            values.push_back (-values[i]);

        return values;
    }

    EvalSlot settledSlot (float ceilingDb, bool log)
    {
        EvalSlot slot;
        slot.prepare (sampleRate);
        EvalSlot::Targets targets;
        targets.on = true;
        targets.ceilingDb = ceilingDb;
        targets.logCeiling = log;
        slot.setTargets (targets);
        slot.snapToTargets();
        return slot;
    }
}

TEST_CASE ("The ceiling gain spans the documented range", "[ceiling]")
{
    CHECK (EvalSlot::ceilingGain (24.0f) == EvalSlot::valueLimit); // exactly: the default is the limit itself
    CHECK (EvalSlot::ceilingGain (-24.0f) == Approx (16.0 / std::pow (10.0, 48.0 / 20.0)));
    CHECK (EvalSlot::ceilingGain (-24.0f) == Approx (0.0637).margin (1.0e-4));
    CHECK (EvalSlot::ceilingGain (0.0f) == Approx (16.0 / std::pow (10.0, 24.0 / 20.0)));
}

TEST_CASE ("At the default the ceiling is the old clamp to the last bit", "[ceiling]")
{
    auto slot = settledSlot (EvalSlot::ceilingTopDb, false);
    const auto frame = slot.advance ({});

    REQUIRE (frame.ceiling == EvalSlot::valueLimit);
    REQUIRE (frame.logAmount == 0.0);

    for (const auto gain : { 1.0f, 0.5f, -0.031622775f })
    {
        auto f = frame;
        f.gain = gain;

        for (const auto x : testValues())
        {
            // The plain clamp, as without a ceiling.
            const auto before = (float) juce::jlimit (-EvalSlot::valueLimit, EvalSlot::valueLimit, x) * gain;
            INFO (x);
            REQUIRE (EvalSlot::scale (x, f) == before);
        }
    }
}

TEST_CASE ("Hard never exceeds the ceiling and leaves values below it alone", "[ceiling]")
{
    for (const auto db : { -24.0f, -12.0f, 0.0f, 6.0f, 23.0f })
    {
        const auto t = EvalSlot::ceilingGain (db);
        const auto frame = frameWith (t, 0.0);
        INFO (db);

        for (const auto x : testValues())
        {
            const auto y = EvalSlot::scale (x, frame);
            REQUIRE (std::abs (y) <= (float) t);

            if (std::abs (x) < t)
                REQUIRE (y == (float) x);
        }
    }
}

TEST_CASE ("Log is T asinh (x / T) and transparent well below T", "[ceiling]")
{
    for (const auto db : { -24.0f, -12.0f, 0.0f, 12.0f, 24.0f })
    {
        const auto t = EvalSlot::ceilingGain (db);
        const auto frame = frameWith (t, 1.0);
        INFO (db);

        for (const auto x : testValues())
        {
            INFO (x);
            const auto expected = juce::jlimit (-EvalSlot::valueLimit, EvalSlot::valueLimit, t * std::asinh (x / t));
            REQUIRE (EvalSlot::scale (x, frame) == Approx (expected).epsilon (1.0e-6));

            // asinh (u) / u is about 1 - u^2 / 6: 0.17 % below u = 0.1.
            if (std::abs (x) < t / 10.0 && x != 0.0)
                REQUIRE (std::abs (EvalSlot::scale (x, frame) / x - 1.0) < 0.002);
        }
    }

    // parameters.md: a swing of 40 000 x full scale comes out at about 11 T.
    CHECK (EvalSlot::scale (40000.0, frameWith (1.0, 1.0)) == Approx (11.29).margin (0.01));
}

TEST_CASE ("The ceiling glides in dB and the shape crossfades over 10 ms", "[ceiling]")
{
    auto slot = settledSlot (24.0f, false);

    EvalSlot::Targets targets;
    targets.on = true;
    targets.ceilingDb = 0.0f;
    targets.logCeiling = true;
    slot.setTargets (targets);

    const auto fadeSamples = juce::roundToInt (sampleRate * EvalSlot::switchFadeSeconds);
    const auto glideSamples = juce::roundToInt (sampleRate * EvalSlot::ceilingSmoothingSeconds);
    EvalSlot::Frame frame;

    for (int i = 1; i <= glideSamples; ++i)
    {
        frame = slot.advance ({});

        if (i == fadeSamples / 2)
            CHECK (frame.logAmount == Approx (0.5).margin (0.01));

        if (i == fadeSamples)
            CHECK (frame.logAmount == 1.0);

        // Halfway through the glide, halfway in dB.
        if (i == glideSamples / 2)
            CHECK (juce::Decibels::gainToDecibels (frame.ceiling / EvalSlot::valueLimit) == Approx (-12.0).margin (0.05));
    }

    CHECK (frame.ceiling == EvalSlot::ceilingGain (0.0f));
}

TEST_CASE ("Sweeping the ceiling and switching its shape make no steps", "[ceiling][processor]")
{
    // Slot 1 at position 0 follows a 200 Hz sine closely. The ceiling sweeps
    // from +24 to -24 dB, which brings it well into the sine, then the shape
    // switches Hard -> Log -> Hard at -12 dB, where the two differ by about
    // 0.1. Without smoothing or the crossfade, either is a step far above
    // the sine's own slope.
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, 64);

    constexpr double frequency = 200.0;
    constexpr double amplitude = 0.5;
    const auto maxSlope = juce::MathConstants<double>::twoPi * frequency * amplitude / sampleRate;

    constexpr int blockSize = 64;
    constexpr int settleBlocks = 100;
    constexpr int sweepBlocks = 750; // 1 s
    constexpr int holdBlocks = 300;
    constexpr int totalBlocks = settleBlocks + sweepBlocks + 4 * holdBlocks;

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    double phase = 0.0;
    float previous = 0.0f;
    double largestStep = 0.0;
    float peakAtBottom = 0.0f;

    for (int b = 0; b < totalBlocks; ++b)
    {
        if (b >= settleBlocks && b < settleBlocks + sweepBlocks)
            setParam (plugin, "slot1CeilingDb", 24.0f - 48.0f * (float) (b - settleBlocks + 1) / (float) sweepBlocks);

        const auto hold = (b - settleBlocks - sweepBlocks) / holdBlocks;

        if (b == settleBlocks + sweepBlocks + holdBlocks)
            setParam (plugin, "slot1CeilingDb", -12.0f); // a 20 ms glide up
        if (b == settleBlocks + sweepBlocks + 2 * holdBlocks)
            setParam (plugin, "slot1CeilingShape", 1.0f);
        if (b == settleBlocks + sweepBlocks + 3 * holdBlocks)
            setParam (plugin, "slot1CeilingShape", 0.0f);

        for (int i = 0; i < blockSize; ++i)
        {
            const auto x = (float) (amplitude * std::sin (phase));
            phase += juce::MathConstants<double>::twoPi * frequency / sampleRate;
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
        }

        plugin.processBlock (buffer, midi);

        for (int i = 0; i < blockSize; ++i)
        {
            const auto y = buffer.getSample (0, i);

            if (b >= settleBlocks)
                largestStep = juce::jmax (largestStep, (double) std::abs (y - previous));

            if (hold == 0 && b > settleBlocks + sweepBlocks + 20)
                peakAtBottom = juce::jmax (peakAtBottom, std::abs (y));

            previous = y;
        }
    }

    INFO ("largest step " << largestStep << ", sine slope " << maxSlope);
    CHECK (largestStep < 1.5 * maxSlope);

    // The sweep really reached the bottom of the range, Hard at -24 dB.
    CHECK (peakAtBottom <= (float) EvalSlot::ceilingGain (-24.0f) + 1.0e-6f);
    CHECK (peakAtBottom > 0.9f * (float) EvalSlot::ceilingGain (-24.0f));
}

TEST_CASE ("Extreme positions stay finite and under the safety ceiling with either shape", "[ceiling][processor]")
{
    const auto shape = GENERATE (0.0f, 1.0f);
    const auto ceilingDb = GENERATE (-24.0f, 0.0f, 24.0f);
    INFO ("shape " << shape << ", ceiling " << ceilingDb << " dB");

    PluginProcessor plugin;
    setParam (plugin, "polyDegree", 8.0f);
    setParam (plugin, "polyWindowMs", 0.1f);

    for (int n = 1; n <= 4; ++n)
    {
        const auto id = "slot" + juce::String (n);
        setParam (plugin, id + "On", 1.0f);
        setParam (plugin, id + "PosMs", n % 2 == 0 ? -25.0f : 25.0f);
        setParam (plugin, id + "GainDb", 12.0f);
        setParam (plugin, id + "CeilingDb", ceilingDb);
        setParam (plugin, id + "CeilingShape", shape);
    }

    plugin.prepareToPlay (sampleRate, 256);

    juce::AudioBuffer<float> output (2, 256 * 188); // whole blocks, about 1 s
    juce::Random random (99);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            output.setSample (ch, i, random.nextFloat() * 2.0f - 1.0f);

    juce::MidiBuffer midi;

    for (int done = 0; done < output.getNumSamples(); done += 256)
    {
        juce::AudioBuffer<float> block (output.getArrayOfWritePointers(), 2, done, 256);
        plugin.processBlock (block, midi);
    }

    bool finite = true;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            finite = finite && std::isfinite (output.getSample (ch, i));

    CHECK (finite);
    CHECK (output.getMagnitude (0, output.getNumSamples()) <= PluginProcessor::safetyCeiling);
}
