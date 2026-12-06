/*  Wave Rider — tests for inject offset modulation
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/EvalSlot.h>
#include <dsp/ModSources.h>

using Catch::Approx;

// LFO 1, LFO 2 and the envelope move the inject offset.

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr double samplesPerMs = sampleRate / 1000.0;
    constexpr double injectFullScale = EvalSlot::injectDepthMs * samplesPerMs; // 960 samples

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    // The value the parameter actually holds, after the round trip through 0 .. 1.
    double valueOf (const PluginProcessor& plugin, const juce::String& paramId)
    {
        auto* value = plugin.apvts.getRawParameterValue (paramId);
        REQUIRE (value != nullptr);
        return (double) value->load();
    }

    // Runs silence through the plugin. `midi` goes into the first block.
    void run (PluginProcessor& plugin, int numSamples, juce::MidiBuffer midi = {}, int blockSize = 64)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);

        for (int done = 0; done < numSamples; done += blockSize)
        {
            const auto n = juce::jmin (blockSize, numSamples - done);
            juce::AudioBuffer<float> block (buffer.getArrayOfWritePointers(), 2, n);
            block.clear();
            plugin.processBlock (block, midi);
            midi.clear();
        }
    }

    juce::MidiBuffer noteOn (int note)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
        return midi;
    }

    juce::AudioBuffer<float> processInBlocks (PluginProcessor& plugin, const juce::AudioBuffer<float>& input, int blockSize)
    {
        juce::AudioBuffer<float> output;
        output.makeCopyOf (input);
        juce::MidiBuffer midi;

        for (int done = 0; done < input.getNumSamples(); done += blockSize)
        {
            const auto n = juce::jmin (blockSize, input.getNumSamples() - done);
            juce::AudioBuffer<float> block (output.getArrayOfWritePointers(), output.getNumChannels(), done, n);
            plugin.processBlock (block, midi);
        }

        return output;
    }

    double lfo (const PluginProcessor& plugin, int index)
    {
        return (double) plugin.getModSources().getValues().lfo[(size_t) index];
    }

    double env (const PluginProcessor& plugin)
    {
        return (double) plugin.getModSources().getValues().env[0];
    }
}

TEST_CASE ("Inject depth with Link off: base + source x depth x 20 ms", "[injectmod][processor]")
{
    PluginProcessor plugin;

    // Slot 1: LFO 1 (sine, 1 Hz) at 50 %.
    setParam (plugin, "slot1InjectMs", 10.0f);
    setParam (plugin, "slot1InjectLfo1Depth", 50.0f);

    // Slot 2: LFO 2 (triangle, 3 Hz) at -30 %, in Note mode: the unit stays 20 ms.
    setParam (plugin, "lfo2Shape", 1.0f);
    setParam (plugin, "lfo2RateHz", 3.0f);
    setParam (plugin, "slot2On", 1.0f);
    setParam (plugin, "slot2Mode", 1.0f);
    setParam (plugin, "slot2InjectMs", 5.0f);
    setParam (plugin, "slot2InjectLfo2Depth", -30.0f);

    // Slot 3: the envelope at 50 %.
    setParam (plugin, "envAttackMs", 1.0f);
    setParam (plugin, "envDecayMs", 10.0f);
    setParam (plugin, "envSustain", 60.0f);
    setParam (plugin, "slot3On", 1.0f);
    setParam (plugin, "slot3InjectMs", -3.0f);
    setParam (plugin, "slot3InjectEnvDepth", 50.0f);

    plugin.prepareToPlay (sampleRate, 64);

    // Hold a note into sustain; by then every smoother has settled.
    run (plugin, 64 * 200 + 17, noteOn (60));
    REQUIRE (env (plugin) == Approx (0.6).margin (1e-4));
    REQUIRE (std::abs (lfo (plugin, 0)) > 0.1);
    REQUIRE (std::abs (lfo (plugin, 1)) > 0.1);

    const auto base = [&plugin] (int slot) {
        return valueOf (plugin, "slot" + juce::String (slot) + "InjectMs") * samplesPerMs;
    };
    const auto depth = [&plugin] (int slot, const char* suffix) {
        return valueOf (plugin, "slot" + juce::String (slot) + suffix) / 100.0;
    };

    CHECK (plugin.getSlotFrame (0).injectSamples - base (1)
           == Approx (lfo (plugin, 0) * depth (1, "InjectLfo1Depth") * injectFullScale).margin (1e-6));
    CHECK (plugin.getSlotFrame (1).injectSamples - base (2)
           == Approx (lfo (plugin, 1) * depth (2, "InjectLfo2Depth") * injectFullScale).margin (1e-6));
    CHECK (plugin.getSlotFrame (2).injectSamples - base (3)
           == Approx (env (plugin) * depth (3, "InjectEnvDepth") * injectFullScale).margin (1e-6));

    // The read positions do not move: the inject depths act on the offset only.
    CHECK (plugin.getSlotFrame (0).positionSamples == 0.0);
    CHECK (plugin.getSlotFrame (2).positionSamples == 0.0);

    // A slot without inject depths keeps its offset to the last bit.
    CHECK (plugin.getSlotFrame (3).injectSamples == 0.0);
}

TEST_CASE ("Inject depth with Link on adds to the linked position", "[injectmod][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "lfo2Shape", 1.0f);
    setParam (plugin, "lfo2RateHz", 3.0f);
    setParam (plugin, "envAttackMs", 1.0f);
    setParam (plugin, "envDecayMs", 10.0f);
    setParam (plugin, "envSustain", 80.0f);

    setParam (plugin, "slot1PosMs", 2.0f);
    setParam (plugin, "slot1Lfo1Depth", 30.0f);
    setParam (plugin, "slot1InjectLink", 1.0f);
    setParam (plugin, "slot1InjectMs", 7.0f); // ignored with Link on
    setParam (plugin, "slot1InjectLfo2Depth", -40.0f);
    setParam (plugin, "slot1InjectEnvDepth", 25.0f);

    plugin.prepareToPlay (sampleRate, 64);
    run (plugin, 64 * 200 + 5, noteOn (64));
    REQUIRE (env (plugin) == Approx (0.8).margin (1e-4));

    const auto& frame = plugin.getSlotFrame (0);
    const auto position = valueOf (plugin, "slot1PosMs") * samplesPerMs
                          + lfo (plugin, 0) * valueOf (plugin, "slot1Lfo1Depth") / 100.0 * EvalSlot::freeDepthMs * samplesPerMs;
    const auto injectModulation = (lfo (plugin, 1) * valueOf (plugin, "slot1InjectLfo2Depth")
                                   + env (plugin) * valueOf (plugin, "slot1InjectEnvDepth"))
                                  / 100.0 * injectFullScale;

    CHECK (frame.positionSamples == Approx (position).margin (1e-6));
    CHECK (frame.injectSamples - frame.positionSamples == Approx (injectModulation).margin (1e-6));
    CHECK (std::abs (injectModulation) > 10.0);
}

TEST_CASE ("An LFO on the inject offset gives the expected vibrato", "[injectmod][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1InjectMs", 10.0f);
    setParam (plugin, "lfo1Shape", 0.0f); // sine
    setParam (plugin, "lfo1RateHz", 5.0f);
    setParam (plugin, "slot1InjectLfo1Depth", 5.0f); // 5 % of 20 ms = 1 ms
    plugin.prepareToPlay (sampleRate, 64);

    const auto rate = valueOf (plugin, "lfo1RateHz");
    const auto depthSamples = valueOf (plugin, "slot1InjectLfo1Depth") / 100.0 * injectFullScale;
    REQUIRE (rate == Approx (5.0).margin (0.01));
    REQUIRE (depthSamples == Approx (48.0).margin (0.01));

    constexpr int numSamples = 96000;
    juce::AudioBuffer<float> input (2, numSamples);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < numSamples; ++i)
            input.setSample (ch, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / sampleRate));

    const auto output = processInBlocks (plugin, input, 64);

    // Instantaneous frequency from the rising zero crossings, after 100 ms.
    std::vector<double> crossings;

    for (int i = 4800; i < numSamples; ++i)
    {
        const auto a = (double) output.getSample (0, i - 1);
        const auto b = (double) output.getSample (0, i);

        if (a < 0.0 && b >= 0.0)
            crossings.push_back (i - 1 + a / (a - b));
    }

    REQUIRE (crossings.size() > 1000);

    double lowest = 1.0e9, highest = 0.0;

    for (size_t k = 1; k < crossings.size(); ++k)
    {
        const auto frequency = sampleRate / (crossings[k] - crossings[k - 1]);
        lowest = juce::jmin (lowest, frequency);
        highest = juce::jmax (highest, frequency);
    }

    // A delay moving by d sin (2 pi f t) scales the frequency by 1 / (1 + 2 pi f d cos (...)).
    const auto expectedSwing = juce::MathConstants<double>::twoPi * rate * depthSamples / sampleRate; // ~ 0.0314
    const auto swing = (highest - lowest) / 2.0 / 1000.0;
    INFO ("lowest " << lowest << " Hz, highest " << highest << " Hz");

    CHECK (swing == Approx (expectedSwing).epsilon (0.1));
    CHECK ((highest + lowest) / 2.0 == Approx (1000.0).epsilon (0.01));

    // The right channel matches the left.
    CHECK (output.getMagnitude (0, 0, numSamples) == Approx (output.getMagnitude (1, 0, numSamples)));
}

TEST_CASE ("Deep and fast inject modulation stays finite and under the ceiling", "[injectmod][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "lfo1Shape", 4.0f); // square
    setParam (plugin, "lfo1RateHz", 50.0f);

    for (int n = 1; n <= 4; ++n)
    {
        const auto id = "slot" + juce::String (n);
        setParam (plugin, id + "On", 1.0f);
        setParam (plugin, id + "InjectMs", 0.0f);
        setParam (plugin, id + "InjectLfo1Depth", -100.0f);
    }

    plugin.prepareToPlay (sampleRate, 256);

    juce::AudioBuffer<float> input (2, 48000);
    juce::Random random (4242);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < input.getNumSamples(); ++i)
            input.setSample (ch, i, random.nextFloat() * 2.0f - 1.0f);

    double lowestOffset = 0.0, highestOffset = 0.0;
    auto output = input;
    juce::MidiBuffer midi;

    for (int done = 0; done < input.getNumSamples(); done += 256)
    {
        const auto n = juce::jmin (256, input.getNumSamples() - done);
        juce::AudioBuffer<float> block (output.getArrayOfWritePointers(), 2, done, n);
        plugin.processBlock (block, midi);
        lowestOffset = juce::jmin (lowestOffset, plugin.getSlotFrame (0).injectSamples);
        highestOffset = juce::jmax (highestOffset, plugin.getSlotFrame (0).injectSamples);
    }

    // The frame swings the full ±20 ms; the processor limits it to 0 .. +50 ms at Lookback 0.
    CHECK (lowestOffset < -0.9 * injectFullScale);
    CHECK (highestOffset > 0.9 * injectFullScale);

    bool finite = true;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            finite = finite && std::isfinite (output.getSample (ch, i));

    CHECK (finite);
    CHECK (output.getMagnitude (0, output.getNumSamples()) <= PluginProcessor::safetyCeiling);
}

namespace
{
    // Energy outside the band a clean vibrato of `f` occupies, relative to
    // the energy inside it, in dB. `slope` is the largest |dq/dn|; a moving
    // delay scales the frequency by 1 - slope .. 1 + slope.
    double outOfBandDb (const juce::AudioBuffer<float>& output, int start, double f, double slope)
    {
        constexpr int order = 16;
        constexpr int size = 1 << order;
        REQUIRE (start + size <= output.getNumSamples());

        std::vector<float> data (2 * size, 0.0f);
        std::copy (output.getReadPointer (0, start), output.getReadPointer (0, start) + size, data.begin());

        juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::blackmanHarris, false);
        window.multiplyWithWindowingTable (data.data(), (size_t) size);

        juce::dsp::FFT fft (order);
        fft.performFrequencyOnlyForwardTransform (data.data(), true);

        const double low = f * std::min (1.0 - slope, 1.0 / (1.0 + slope)) - 60.0;
        const double high = f * std::max (1.0 + slope, 1.0 / (1.0 - slope)) + 60.0;
        double inside = 0.0, outside = 0.0;

        for (int k = 1; k <= size / 2; ++k)
        {
            const double power = (double) data[(size_t) k] * (double) data[(size_t) k];
            const double frequency = k * sampleRate / size;
            (frequency >= low && frequency <= high ? inside : outside) += power;
        }

        return 10.0 * std::log10 (outside / inside);
    }
}

TEST_CASE ("Inject vibrato on a 10 kHz sine stays free of aliases", "[injectmod][processor]")
{
    struct Case
    {
        float rateHz;
        float depthPercent;
    };

    // 5 Hz at 15 % and 2 Hz at 30 % are where linear interpolation became audible.
    const auto c = GENERATE (Case { 5.0f, 15.0f }, Case { 5.0f, 30.0f }, Case { 2.0f, 30.0f }, Case { 2.0f, 60.0f });
    CAPTURE (c.rateHz, c.depthPercent);

    PluginProcessor plugin;
    setParam (plugin, "slot1InjectMs", 25.0f); // stays positive at Lookback 0
    setParam (plugin, "lfo1Shape", 0.0f); // sine
    setParam (plugin, "lfo1RateHz", c.rateHz);
    setParam (plugin, "slot1InjectLfo1Depth", c.depthPercent);

    constexpr int numSamples = 76800;
    juce::AudioBuffer<float> input (1, numSamples);

    for (int i = 0; i < numSamples; ++i)
        input.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 10000.0 * i / sampleRate));

    REQUIRE (plugin.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::mono() } }));
    plugin.prepareToPlay (sampleRate, 64);
    const auto output = processInBlocks (plugin, input, 64);

    const auto rate = valueOf (plugin, "lfo1RateHz");
    const auto depthSamples = valueOf (plugin, "slot1InjectLfo1Depth") / 100.0 * injectFullScale;
    const auto slope = juce::MathConstants<double>::twoPi * rate * depthSamples / sampleRate;

    const auto aliases = outOfBandDb (output, 4800, 10000.0, slope);
    INFO ("out of band: " << aliases << " dB");

    // Linear interpolation gave -19 to -22 dB here.
    CHECK (aliases < -38.0);
}
