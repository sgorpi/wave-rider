/*  Wave Rider — tests for the processor: buses, state, gains, mix
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using Catch::Approx;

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

    float getParam (PluginProcessor& plugin, const juce::String& paramId)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        return p->convertFrom0to1 (p->getValue());
    }

    bool setLayout (PluginProcessor& plugin, const juce::AudioChannelSet& set)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (set);
        layout.outputBuses.add (set);
        return plugin.setBusesLayout (layout);
    }

    // Noise with a different sequence per channel, so swapped or summed
    // channels cannot pass for a passthrough.
    juce::AudioBuffer<float> makeNoise (int numChannels, int numSamples, juce::int64 seed = 1234)
    {
        juce::AudioBuffer<float> buffer (numChannels, numSamples);
        juce::Random random (seed);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                buffer.setSample (ch, i, random.nextFloat() * 1.6f - 0.8f);

        return buffer;
    }

    float maxDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        REQUIRE (a.getNumChannels() == b.getNumChannels());
        REQUIRE (a.getNumSamples() == b.getNumSamples());

        float worst = 0.0f;

        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            for (int i = 0; i < a.getNumSamples(); ++i)
                worst = juce::jmax (worst, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));

        return worst;
    }

    juce::AudioBuffer<float> process (PluginProcessor& plugin, const juce::AudioBuffer<float>& input)
    {
        juce::AudioBuffer<float> output;
        output.makeCopyOf (input);
        juce::MidiBuffer midi;
        plugin.processBlock (output, midi);
        return output;
    }
}

TEST_CASE ("Bus layouts: mono to mono and stereo to stereo only", "[processor]")
{
    PluginProcessor plugin;
    using Set = juce::AudioChannelSet;

    const auto supports = [&plugin] (const Set& in, const Set& out) {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (in);
        layout.outputBuses.add (out);
        return plugin.checkBusesLayoutSupported (layout);
    };

    CHECK (supports (Set::mono(), Set::mono()));
    CHECK (supports (Set::stereo(), Set::stereo()));
    CHECK_FALSE (supports (Set::mono(), Set::stereo()));
    CHECK_FALSE (supports (Set::stereo(), Set::mono()));
    CHECK_FALSE (supports (Set::createLCR(), Set::createLCR()));
}

TEST_CASE ("State round-trips through a fresh instance", "[state]")
{
    PluginProcessor source;

    setParam (source, "inputGainDb", 6.5f);
    setParam (source, "preFilterHz", 1234.0f);
    setParam (source, "polyDegree", 7.0f);
    setParam (source, "lookback", 2.0f);
    setParam (source, "lfo2Division", 13.0f);
    setParam (source, "slot1On", 0.0f);
    setParam (source, "slot3On", 1.0f);
    setParam (source, "slot3PosMs", -12.25f);
    setParam (source, "slot4InjectMs", -7.5f);
    setParam (source, "slot2Mode", 1.0f);
    setParam (source, "wetMode", 1.0f);
    setParam (source, "bypass", 1.0f);

    juce::MemoryBlock data;
    source.getStateInformation (data);

    PluginProcessor restored;
    restored.setStateInformation (data.getData(), (int) data.getSize());

    for (auto* p : source.getParameters())
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
        INFO (withId->paramID);
        CHECK (getParam (restored, withId->paramID) == Approx (getParam (source, withId->paramID)).margin (1.0e-4));
    }

    CHECK (getParam (restored, "slot3PosMs") == Approx (-12.25f).margin (1.0e-3));
    CHECK (getParam (restored, "polyDegree") == Approx (7.0f));
}

TEST_CASE ("Saved state carries the state version", "[state]")
{
    PluginProcessor plugin;
    juce::MemoryBlock data;
    plugin.getStateInformation (data);

    const auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
    REQUIRE (xml != nullptr);
    CHECK (xml->hasTagName (plugin.apvts.state.getType()));
    CHECK (xml->getIntAttribute ("stateVersion") == PluginProcessor::stateVersion);
}

TEST_CASE ("Foreign or broken state is ignored", "[state]")
{
    PluginProcessor plugin;
    setParam (plugin, "inputGainDb", 3.0f);

    SECTION ("XML with another root tag")
    {
        juce::XmlElement foreign ("SomeOtherPlugin");
        auto* child = foreign.createNewChildElement ("PARAM");
        child->setAttribute ("id", "inputGainDb");
        child->setAttribute ("value", -20.0);

        juce::MemoryBlock data;
        juce::AudioProcessor::copyXmlToBinary (foreign, data);
        plugin.setStateInformation (data.getData(), (int) data.getSize());
    }

    SECTION ("bytes that are not a state at all")
    {
        const char garbage[] = "definitely not a plugin state";
        plugin.setStateInformation (garbage, (int) sizeof (garbage));
    }

    SECTION ("nothing")
    {
        plugin.setStateInformation (nullptr, 0);
    }

    CHECK (getParam (plugin, "inputGainDb") == Approx (3.0f));
    CHECK (plugin.getParameters().size() == 125);
}

// The wet path is the fit. The tests below are about the
// gains and bypass around it, so they run with Mix at 0 % (dry only).
TEST_CASE ("With Mix at 0 % and unity gains the output equals the input", "[processor]")
{
    const auto numChannels = GENERATE_COPY (1, 2);
    CAPTURE (numChannels);

    PluginProcessor plugin;
    REQUIRE (setLayout (plugin, numChannels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo()));
    setParam (plugin, "mix", 0.0f);
    plugin.prepareToPlay (sampleRate, blockSize);

    for (int block = 0; block < 4; ++block)
    {
        const auto input = makeNoise (numChannels, blockSize, 100 + block);
        const auto output = process (plugin, input);
        CHECK (maxDifference (input, output) == 0.0f);
    }
}

TEST_CASE ("Input and output gain scale the signal", "[processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "mix", 0.0f);
    setParam (plugin, "hardClipOn", 0.0f); // the gains, not the clip at 0 dBFS
    setParam (plugin, "inputGainDb", 6.0f);
    setParam (plugin, "outputGainDb", -18.0f);
    plugin.prepareToPlay (sampleRate, blockSize);

    const auto input = makeNoise (2, blockSize);
    const auto output = process (plugin, input);

    auto expected = input;
    expected.applyGain (juce::Decibels::decibelsToGain (-12.0f));
    CHECK (maxDifference (expected, output) < 1.0e-6f);
}

TEST_CASE ("A gain change ramps over 20 ms without a step", "[processor]")
{
    PluginProcessor plugin;
    juce::AudioBuffer<float> dc (1, 2048);
    REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
    plugin.prepareToPlay (sampleRate, 2048);

    for (int i = 0; i < dc.getNumSamples(); ++i)
        dc.setSample (0, i, 0.25f);

    setParam (plugin, "mix", 0.0f);
    plugin.prepareToPlay (sampleRate, 2048);
    setParam (plugin, "outputGainDb", 12.0f);
    const auto output = process (plugin, dc);

    const auto target = 0.25f * juce::Decibels::decibelsToGain (12.0f);
    const auto rampSamples = juce::roundToInt (0.02 * sampleRate);

    CHECK (output.getSample (0, 0) < 0.26f);
    CHECK (output.getSample (0, rampSamples / 2) > 0.3f);
    CHECK (output.getSample (0, rampSamples / 2) < target - 0.1f);
    CHECK (output.getSample (0, rampSamples + 1) == Approx (target));

    for (int i = 1; i < output.getNumSamples(); ++i)
        CHECK (std::abs (output.getSample (0, i) - output.getSample (0, i - 1)) < 0.002f);
}

TEST_CASE ("Bypass crossfades to the untouched input", "[processor]")
{
    const auto numChannels = GENERATE_COPY (1, 2);
    CAPTURE (numChannels);

    PluginProcessor plugin;
    REQUIRE (setLayout (plugin, numChannels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo()));
    setParam (plugin, "mix", 0.0f);
    setParam (plugin, "hardClipOn", 0.0f); // the gain, not the clip at 0 dBFS
    setParam (plugin, "inputGainDb", 6.0f); // noise of +-0.8 stays under the +-2.0 ceiling
    plugin.prepareToPlay (sampleRate, blockSize);

    const auto gain = juce::Decibels::decibelsToGain (6.0f);

    SECTION ("switching it on during playback")
    {
        // Not bypassed yet: the gain is audible.
        auto input = makeNoise (numChannels, blockSize, 1);
        auto output = process (plugin, input);
        auto expected = input;
        expected.applyGain (gain);
        CHECK (maxDifference (expected, output) < 1.0e-5f);

        setParam (plugin, "bypass", 1.0f);

        // 10 ms at 48 kHz is 480 samples, so the fade ends inside this block.
        // During the fade every sample lies between the input and the processed signal.
        input = makeNoise (numChannels, blockSize, 2);
        output = process (plugin, input);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto dry = input.getSample (ch, i);
                const auto wet = dry * gain;
                const auto out = output.getSample (ch, i);
                CHECK (out >= juce::jmin (dry, wet) - 1.0e-5f);
                CHECK (out <= juce::jmax (dry, wet) + 1.0e-5f);
            }
        }

        // After the fade: bit-identical to the input.
        input = makeNoise (numChannels, blockSize, 3);
        output = process (plugin, input);
        CHECK (maxDifference (input, output) == 0.0f);

        // And back again.
        setParam (plugin, "bypass", 0.0f);
        process (plugin, makeNoise (numChannels, blockSize, 4));
        input = makeNoise (numChannels, blockSize, 5);
        output = process (plugin, input);
        expected = input;
        expected.applyGain (gain);
        CHECK (maxDifference (expected, output) < 1.0e-5f);
    }

    SECTION ("already on when playback starts")
    {
        setParam (plugin, "bypass", 1.0f);
        plugin.prepareToPlay (sampleRate, blockSize);

        const auto input = makeNoise (numChannels, blockSize, 6);
        const auto output = process (plugin, input);
        CHECK (maxDifference (input, output) == 0.0f);
    }
}

TEST_CASE ("Odd block sizes and sample rates produce finite output", "[processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "inputGainDb", 24.0f);
    setParam (plugin, "outputGainDb", 24.0f);

    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        for (const auto size : { 1, 16, 4096 })
        {
            plugin.prepareToPlay (rate, size);
            const auto output = process (plugin, makeNoise (2, size));

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < size; ++i)
                    REQUIRE (std::isfinite (output.getSample (ch, i)));
        }
    }

    juce::AudioBuffer<float> empty (2, 0);
    juce::MidiBuffer midi;
    plugin.processBlock (empty, midi);
}

//==============================================================================
// Pre-filter, fit, slot 1, wet mode and mix.

namespace
{
    // A sum of sines between 100 Hz and 1 kHz, peak below 0.8.
    juce::AudioBuffer<float> makeTones (int numChannels, int numSamples, double rate = sampleRate)
    {
        juce::AudioBuffer<float> buffer (numChannels, numSamples);
        const double frequencies[] = { 100.0, 230.0, 410.0, 640.0, 1000.0 };

        for (int ch = 0; ch < numChannels; ++ch)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                double v = 0.0;
                for (const auto f : frequencies)
                    v += 0.15 * std::sin (juce::MathConstants<double>::twoPi * f * i / rate + 0.7 * ch + f);

                buffer.setSample (ch, i, (float) v);
            }
        }

        return buffer;
    }

    juce::AudioBuffer<float> makeSine (int numSamples, double frequency, float amplitude)
    {
        juce::AudioBuffer<float> buffer (1, numSamples);

        for (int i = 0; i < numSamples; ++i)
            buffer.setSample (0, i, amplitude * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * i / sampleRate));

        return buffer;
    }

    // Runs the whole buffer through the plugin in blocks of `blockSize`.
    juce::AudioBuffer<float> processInBlocks (PluginProcessor& plugin, const juce::AudioBuffer<float>& input)
    {
        juce::AudioBuffer<float> output;
        output.makeCopyOf (input);
        juce::MidiBuffer midi;

        for (int start = 0; start < input.getNumSamples(); start += blockSize)
        {
            const auto length = juce::jmin (blockSize, input.getNumSamples() - start);
            juce::AudioBuffer<float> view (output.getArrayOfWritePointers(), output.getNumChannels(), start, length);
            plugin.processBlock (view, midi);
        }

        return output;
    }

    double rmsDb (const juce::AudioBuffer<float>& buffer, int channel, int start)
    {
        return juce::Decibels::gainToDecibels ((double) buffer.getRMSLevel (channel, start, buffer.getNumSamples() - start), -300.0);
    }

    float peak (const juce::AudioBuffer<float>& buffer, int start = 0)
    {
        return buffer.getMagnitude (start, buffer.getNumSamples() - start);
    }

    void requireFinite (const juce::AudioBuffer<float>& buffer)
    {
        bool finite = true;

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                finite = finite && std::isfinite (buffer.getSample (ch, i));

        REQUIRE (finite);
    }

    constexpr int settle = 4800; // 100 ms: longer than any window plus every fade
}

TEST_CASE ("Window size in samples follows the documented rule", "[processor][fit]")
{
    CHECK (PluginProcessor::windowSamplesFor (2.0f, 3, 48000.0) == 96);
    CHECK (PluginProcessor::windowSamplesFor (0.5f, 6, 48000.0) == 24);
    CHECK (PluginProcessor::windowSamplesFor (0.1f, 3, 48000.0) == 5); // at least degree + 2
    CHECK (PluginProcessor::windowSamplesFor (0.1f, 8, 48000.0) == 10);
    CHECK (PluginProcessor::windowSamplesFor (50.0f, 8, 48000.0) == 2400);
    CHECK (PluginProcessor::windowSamplesFor (50.0f, 8, 192000.0) == 9600);
    CHECK (PluginProcessor::windowSamplesFor (50.0f, 8, 44100.0) == 2205);
}

TEST_CASE ("The plugin starts with the fit at the current settings", "[processor][fit]")
{
    PluginProcessor plugin;
    setParam (plugin, "polyWindowMs", 10.0f);
    plugin.prepareToPlay (sampleRate, blockSize);

    CHECK (plugin.getFit (0).getWindowSamples() == 480);
    CHECK (plugin.getFit (1).getWindowSamples() == 480);
    CHECK_FALSE (plugin.getFit (0).isTransitioning());
    CHECK (plugin.getTailLengthSeconds() == Approx (0.06));
}

TEST_CASE ("Residual of slot 1 at the newest sample is 40 dB below a band-limited input", "[processor][fit]")
{
    const auto numChannels = GENERATE_COPY (1, 2);
    const auto lookbackChoice = GENERATE (0, 1, 2); // dry and wet stay aligned at every Lookback
    CAPTURE (numChannels, lookbackChoice);

    PluginProcessor plugin;
    REQUIRE (setLayout (plugin, numChannels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo()));
    setParam (plugin, "lookback", (float) lookbackChoice);
    setParam (plugin, "polyWindowMs", 0.5f);
    setParam (plugin, "polyDegree", 6.0f);
    setParam (plugin, "slot1PosMs", 0.0f);
    setParam (plugin, "wetMode", 1.0f);
    plugin.prepareToPlay (sampleRate, blockSize);

    const auto input = makeTones (numChannels, 48000);
    const auto output = processInBlocks (plugin, input);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto reduction = rmsDb (input, ch, settle) - rmsDb (output, ch, settle);
        CAPTURE (ch, reduction);
        CHECK (reduction >= 40.0);
    }
}

TEST_CASE ("At defaults a low tone passes almost unchanged", "[processor][fit]")
{
    PluginProcessor plugin;
    REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
    plugin.prepareToPlay (sampleRate, blockSize);

    const auto input = makeSine (24000, 100.0, 0.5f);
    const auto output = processInBlocks (plugin, input);

    float worst = 0.0f;
    for (int i = settle; i < input.getNumSamples(); ++i)
        worst = juce::jmax (worst, std::abs (output.getSample (0, i) - input.getSample (0, i)));

    // A cubic over 2 ms follows 100 Hz to within about -58 dB at its newest point.
    CHECK (worst < 0.5f * 3.2e-3f); // 50 dB below the tone
}

TEST_CASE ("Slot 1 on/off, level and invert", "[processor][fit]")
{
    const auto input = makeTones (1, 24000);

    const auto run = [&input] (const std::function<void (PluginProcessor&)>& configure) {
        PluginProcessor plugin;
        REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
        setParam (plugin, "hardClipOn", 0.0f); // linear, so +6 dB stays +6 dB
        configure (plugin);
        plugin.prepareToPlay (sampleRate, blockSize);
        return processInBlocks (plugin, input);
    };

    const auto normal = run ([] (PluginProcessor&) {});
    REQUIRE (peak (normal, settle) > 0.1f);

    SECTION ("off is silent")
    {
        const auto off = run ([] (PluginProcessor& p) { setParam (p, "slot1On", 0.0f); });
        CHECK (peak (off) == 0.0f);
    }

    SECTION ("-60 dB is silent")
    {
        const auto silent = run ([] (PluginProcessor& p) { setParam (p, "slot1GainDb", -60.0f); });
        CHECK (peak (silent) == 0.0f);
    }

    SECTION ("level scales")
    {
        const auto louder = run ([] (PluginProcessor& p) { setParam (p, "slot1GainDb", 6.0f); });
        auto expected = normal;
        expected.applyGain (juce::Decibels::decibelsToGain (6.0f));
        CHECK (maxDifference (expected, louder) < 1.0e-5f);
    }

    SECTION ("invert flips the polarity")
    {
        const auto inverted = run ([] (PluginProcessor& p) { setParam (p, "slot1Invert", 1.0f); });
        auto expected = normal;
        expected.applyGain (-1.0f);
        CHECK (maxDifference (expected, inverted) == 0.0f);
    }

    SECTION ("switching off during playback fades over 10 ms without a step")
    {
        PluginProcessor plugin;
        REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
        plugin.prepareToPlay (sampleRate, blockSize);
        // One continuous signal, cut in two around the switch.
        const auto all = makeTones (1, 24000 + 2048);
        juce::AudioBuffer<float> before (1, 24000), after (1, 2048);
        before.copyFrom (0, 0, all, 0, 0, 24000);
        after.copyFrom (0, 0, all, 0, 24000, 2048);

        const auto head = processInBlocks (plugin, before);
        setParam (plugin, "slot1On", 0.0f);
        const auto tail = processInBlocks (plugin, after);

        CHECK (std::abs (tail.getSample (0, 240)) > 0.0f);
        CHECK (peak (tail, 481) == 0.0f);

        // The tones themselves step by at most 0.047 per sample.
        float worstStep = std::abs (tail.getSample (0, 0) - head.getSample (0, 23999));
        for (int i = 1; i < tail.getNumSamples(); ++i)
            worstStep = juce::jmax (worstStep, std::abs (tail.getSample (0, i) - tail.getSample (0, i - 1)));

        CHECK (worstStep < 0.06f);
    }
}

TEST_CASE ("Mix blends dry and wet", "[processor][fit]")
{
    const auto input = makeTones (1, 24000);

    const auto run = [&input] (float mixPercent, float positionMs) {
        PluginProcessor plugin;
        REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
        setParam (plugin, "mix", mixPercent);
        setParam (plugin, "hardClipOn", 0.0f); // linear, so the blend is exact
        setParam (plugin, "slot1PosMs", positionMs);
        plugin.prepareToPlay (sampleRate, blockSize);
        return processInBlocks (plugin, input);
    };

    const auto wet = run (100.0f, 0.3f);
    const auto half = run (50.0f, 0.3f);

    REQUIRE (maxDifference (wet, input) > 0.05f); // an extrapolating slot is clearly not the input
    REQUIRE (peak (wet) < 1.9f); // and stays clear of the safety ceiling

    for (int i = 0; i < input.getNumSamples(); ++i)
        REQUIRE (half.getSample (0, i) == Approx (0.5f * (input.getSample (0, i) + wet.getSample (0, i))).margin (1.0e-5));
}

TEST_CASE ("The pre-filter shapes what the fit sees and is out of the path at 20 kHz", "[processor][fit]")
{
    // 4 kHz, read at the newest sample with a short window: the wet signal
    // follows the pre-filtered input.
    const auto input = makeSine (24000, 4000.0, 0.5f);

    const auto run = [&input] (float cutoff) {
        PluginProcessor plugin;
        REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
        setParam (plugin, "polyWindowMs", 0.2f);
        setParam (plugin, "polyDegree", 6.0f);
        setParam (plugin, "preFilterHz", cutoff);
        plugin.prepareToPlay (sampleRate, blockSize);
        return processInBlocks (plugin, input);
    };

    const auto open = run (20000.0f);
    const auto closed = run (400.0f);

    CHECK (rmsDb (input, 0, settle) - rmsDb (open, 0, settle) == Approx (0.0).margin (0.1));
    CHECK (rmsDb (input, 0, settle) - rmsDb (closed, 0, settle) > 35.0); // 12 dB/oct, 3.3 octaves
}

TEST_CASE ("Extreme settings stay finite and under the safety ceiling", "[processor][fit]")
{
    PluginProcessor plugin;
    setParam (plugin, "polyDegree", 8.0f);
    setParam (plugin, "polyWindowMs", 0.1f);
    setParam (plugin, "slot1PosMs", 50.0f);
    setParam (plugin, "slot1GainDb", 12.0f);
    setParam (plugin, "inputGainDb", 24.0f);
    setParam (plugin, "outputGainDb", 24.0f);
    plugin.prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> input (2, 48000);
    juce::Random random (99);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < input.getNumSamples(); ++i)
            input.setSample (ch, i, random.nextFloat() * 2.0f - 1.0f);

    const auto output = processInBlocks (plugin, input);

    requireFinite (output);
    CHECK (peak (output) <= 2.0f);
    CHECK (peak (output) > 1.9f); // the settings really are extreme
}

TEST_CASE ("Non-finite input does not stick", "[processor][fit]")
{
    PluginProcessor plugin;
    REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
    setParam (plugin, "preFilterHz", 5000.0f);
    plugin.prepareToPlay (sampleRate, blockSize);

    auto poisoned = makeSine (blockSize, 100.0, 0.5f);
    poisoned.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
    poisoned.setSample (0, 20, std::numeric_limits<float>::infinity());

    const auto first = processInBlocks (plugin, poisoned);
    requireFinite (first);
    CHECK (plugin.getFit (0).isFinite());

    const auto input = makeSine (9600, 100.0, 0.5f);
    const auto output = processInBlocks (plugin, input);
    requireFinite (output);
    CHECK (peak (output, settle) > 0.4f);
}

TEST_CASE ("Automating window and degree during a sine causes no jump", "[processor][fit]")
{
    constexpr double frequency = 440.0;
    constexpr float amplitude = 0.25f;

    PluginProcessor plugin;
    REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
    plugin.prepareToPlay (sampleRate, blockSize);

    const float windows[] = { 2.0f, 0.1f, 50.0f, 10.0f, 0.5f, 25.0f, 0.2f, 5.0f };
    const float degrees[] = { 3.0f, 8.0f, 0.0f, 5.0f, 1.0f, 7.0f, 2.0f };

    const int numBlocks = 400; // about 4 s
    const auto input = makeSine (numBlocks * blockSize, frequency, amplitude);
    auto output = input;
    juce::MidiBuffer midi;

    for (int block = 0; block < numBlocks; ++block)
    {
        // Different rhythms, so changes land alone, together and inside each
        // other's transitions.
        if (block % 7 == 0)
            setParam (plugin, "polyWindowMs", windows[(block / 7) % 8]);
        if (block % 3 == 0)
            setParam (plugin, "polyDegree", degrees[(block / 3) % 7]);

        juce::AudioBuffer<float> view (output.getArrayOfWritePointers(), 1, block * blockSize, blockSize);
        plugin.processBlock (view, midi);
    }

    requireFinite (output);

    // A fixed setting is a linear filter, so the output is a sine as well,
    // at a level that depends on the setting (a long window at a medium
    // degree boosts it). A sine of peak level P steps by at most P * omega
    // per sample. Every step is held against the peak level within one
    // period around it, with a margin for the level changing during a fade.
    const auto omega = (float) (juce::MathConstants<double>::twoPi * frequency / sampleRate);
    const auto period = (int) (sampleRate / frequency);
    const auto* out = output.getReadPointer (0);
    const auto numSamples = output.getNumSamples();

    float worstRatio = 0.0f;
    int worstIndex = 0;

    for (int i = settle; i < numSamples - period; ++i)
    {
        float localPeak = 0.0f;
        for (int k = i - period; k <= i + period; ++k)
            localPeak = juce::jmax (localPeak, std::abs (out[k]));

        const auto ratio = std::abs (out[i] - out[i - 1]) / (omega * localPeak + 1.0e-4f);

        if (ratio > worstRatio)
        {
            worstRatio = ratio;
            worstIndex = i;
        }
    }

    CAPTURE (worstIndex, worstIndex / blockSize, worstRatio);
    CHECK (worstRatio < 1.25f);
    CHECK (peak (output, settle) > 0.3f);
    CHECK (peak (output, settle) < 1.9f); // never reached the safety ceiling
}

TEST_CASE ("Channels are independent", "[processor][fit]")
{
    const auto configure = [] (PluginProcessor& p) {
        setParam (p, "slot1PosMs", 0.4f);
        setParam (p, "preFilterHz", 3000.0f);
        setParam (p, "polyDegree", 5.0f);
        p.prepareToPlay (sampleRate, blockSize);
    };

    const auto noise = makeNoise (1, 24000, 42);

    PluginProcessor mono;
    REQUIRE (setLayout (mono, juce::AudioChannelSet::mono()));
    configure (mono);
    const auto monoOut = processInBlocks (mono, noise);

    PluginProcessor stereo;
    configure (stereo);
    juce::AudioBuffer<float> input (2, noise.getNumSamples());
    input.clear();
    input.copyFrom (1, 0, noise, 0, 0, noise.getNumSamples());
    const auto stereoOut = processInBlocks (stereo, input);

    CHECK (stereoOut.getMagnitude (0, 0, stereoOut.getNumSamples()) == 0.0f);

    float worst = 0.0f;
    for (int i = 0; i < noise.getNumSamples(); ++i)
        worst = juce::jmax (worst, std::abs (stereoOut.getSample (1, i) - monoOut.getSample (0, i)));

    CHECK (worst == 0.0f);
}

TEST_CASE ("processBlock does not allocate, also while window and degree change", "[processor][fit]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);

    auto buffer = makeNoise (2, blockSize);
    juce::MidiBuffer midi;
    int allocations = 0;

    for (int block = 0; block < 40; ++block)
    {
        if (block == 5)
        {
            setParam (plugin, "polyWindowMs", 50.0f);
            setParam (plugin, "polyDegree", 8.0f);
            setParam (plugin, "wetMode", 1.0f);
            setParam (plugin, "preFilterHz", 800.0f);
        }

        if (block == 25)
            setParam (plugin, "polyWindowMs", 0.1f);

        const AllocationCounter counter;
        plugin.processBlock (buffer, midi);
        allocations += counter.count();
    }

    CHECK (allocations == 0);
}

//==============================================================================
// Four slots, injection, lookback.

namespace
{
    constexpr int lookbackSamplesAt48k[] = { 0, 240, 960 };

    // `actual` equals `reference` moved later by `shift` samples, from
    // sample `start` on.
    float maxShiftedDifference (const juce::AudioBuffer<float>& reference, const juce::AudioBuffer<float>& actual, int shift, int start)
    {
        REQUIRE (reference.getNumChannels() == actual.getNumChannels());
        REQUIRE (reference.getNumSamples() == actual.getNumSamples());

        float worst = 0.0f;

        for (int ch = 0; ch < actual.getNumChannels(); ++ch)
            for (int i = juce::jmax (start, shift, 0); i < juce::jmin (actual.getNumSamples(), actual.getNumSamples() + shift); ++i)
                worst = juce::jmax (worst, std::abs (actual.getSample (ch, i) - reference.getSample (ch, i - shift)));

        return worst;
    }

    // The wet signal alone, for slot 1 with a static inject offset.
    juce::AudioBuffer<float> wetWithInject (const juce::AudioBuffer<float>& input, int lookbackChoice, float injectMs)
    {
        PluginProcessor plugin;
        setParam (plugin, "lookback", (float) lookbackChoice);
        setParam (plugin, "slot1InjectMs", injectMs);
        plugin.prepareToPlay (sampleRate, blockSize);
        return processInBlocks (plugin, input);
    }
}

TEST_CASE ("Reported latency equals the Lookback setting", "[processor][lookback]")
{
    PluginProcessor plugin;
    CHECK (plugin.getLatencySamples() == 0);

    SECTION ("set before playback starts")
    {
        const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
        CAPTURE (rate);

        setParam (plugin, "lookback", 1.0f);
        plugin.prepareToPlay (rate, blockSize);
        CHECK (plugin.getLatencySamples() == juce::roundToInt (0.005 * rate));

        setParam (plugin, "lookback", 2.0f);
        plugin.prepareToPlay (rate, blockSize);
        CHECK (plugin.getLatencySamples() == juce::roundToInt (0.020 * rate));
    }

    SECTION ("changed during playback")
    {
        plugin.prepareToPlay (sampleRate, blockSize);
        CHECK (plugin.getLatencySamples() == 0);

        for (const int choice : { 1, 2, 0, 2 })
        {
            setParam (plugin, "lookback", (float) choice);
            CHECK (plugin.getLatencySamples() == lookbackSamplesAt48k[choice]);
        }
    }

    SECTION ("restored from saved state")
    {
        PluginProcessor source;
        setParam (source, "lookback", 2.0f);
        juce::MemoryBlock data;
        source.getStateInformation (data);

        plugin.prepareToPlay (sampleRate, blockSize);
        plugin.setStateInformation (data.getData(), (int) data.getSize());
        CHECK (plugin.getLatencySamples() == 960);
    }
}

TEST_CASE ("The whole plugin is delayed by exactly the Lookback", "[processor][lookback]")
{
    const auto lookbackChoice = GENERATE (1, 2);
    const auto latency = lookbackSamplesAt48k[lookbackChoice];
    CAPTURE (lookbackChoice);

    const auto input = makeNoise (2, 9600);

    SECTION ("wet")
    {
        const auto reference = wetWithInject (input, 0, 0.0f);
        const auto delayed = wetWithInject (input, lookbackChoice, 0.0f);
        CHECK (maxShiftedDifference (reference, delayed, latency, 0) == 0.0f);
        CHECK (peak (delayed) > 0.1f);
    }

    SECTION ("dry")
    {
        PluginProcessor plugin;
        setParam (plugin, "lookback", (float) lookbackChoice);
        setParam (plugin, "mix", 0.0f);
        plugin.prepareToPlay (sampleRate, blockSize);
        CHECK (maxShiftedDifference (input, processInBlocks (plugin, input), latency, 0) == 0.0f);
    }

    SECTION ("bypassed")
    {
        PluginProcessor plugin;
        setParam (plugin, "lookback", (float) lookbackChoice);
        setParam (plugin, "inputGainDb", 6.0f);
        setParam (plugin, "bypass", 1.0f);
        plugin.prepareToPlay (sampleRate, blockSize);
        CHECK (maxShiftedDifference (input, processInBlocks (plugin, input), latency, 0) == 0.0f);
    }
}

TEST_CASE ("A slot's value lands at its inject offset", "[processor][lookback]")
{
    const auto input = makeNoise (2, 9600);

    struct Case
    {
        int lookbackChoice;
        float injectMs;
        int injectSamples;
    };

    // Positive, zero and negative offsets; the negative ones reach as far
    // back as each Lookback allows.
    const auto c = GENERATE (
        Case { 0, 2.0f, 96 },
        Case { 0, 50.0f, 2400 },
        Case { 1, 0.0f, 0 },
        Case { 1, 10.0f, 480 },
        Case { 1, -2.0f, -96 },
        Case { 1, -5.0f, -240 },
        Case { 2, 2.0f, 96 },
        Case { 2, -5.0f, -240 },
        Case { 2, -20.0f, -960 });
    CAPTURE (c.lookbackChoice, c.injectMs);

    const auto reference = wetWithInject (input, 0, 0.0f);
    const auto output = wetWithInject (input, c.lookbackChoice, c.injectMs);
    const auto shift = lookbackSamplesAt48k[c.lookbackChoice] + c.injectSamples;

    // The parameter's skewed range does not hit the whole sample to the
    // last bit, hence the small tolerance.
    CHECK (maxShiftedDifference (reference, output, shift, 0) < 1.0e-3f);
    CHECK (peak (output) > 0.1f);

    // Nothing arrives before its time.
    if (shift > 0)
        CHECK (output.getMagnitude (0, shift - 1) < 1.0e-3f);
}

TEST_CASE ("A fractional inject offset is split over two samples", "[processor][lookback]")
{
    const auto input = makeNoise (1, 4800);
    const auto reference = wetWithInject (input, 0, 0.0f);

    const auto fraction = GENERATE (0.25, 0.5, 0.8);
    CAPTURE (fraction);

    // 3 samples and a fraction, in ms.
    const auto output = wetWithInject (input, 0, (float) ((3.0 + fraction) * 1000.0 / sampleRate));

    float worst = 0.0f;

    for (int i = 4; i < output.getNumSamples(); ++i)
    {
        const auto expected = (1.0 - fraction) * reference.getSample (0, i - 3) + fraction * reference.getSample (0, i - 4);
        worst = juce::jmax (worst, std::abs (output.getSample (0, i) - (float) expected));
    }

    CHECK (worst < 1.0e-3f);
}

TEST_CASE ("A negative inject offset without Lookback acts as 0", "[processor][lookback]")
{
    const auto input = makeNoise (2, 4800);
    const auto reference = wetWithInject (input, 0, 0.0f);

    CHECK (maxDifference (reference, wetWithInject (input, 0, -7.5f)) == 0.0f);
    CHECK (maxDifference (reference, wetWithInject (input, 0, -20.0f)) == 0.0f);

    // With 5 ms of Lookback, -20 ms is limited to -5 ms.
    CHECK (maxDifference (wetWithInject (input, 1, -5.0f), wetWithInject (input, 1, -20.0f)) < 1.0e-3f);
}

TEST_CASE ("Link places the value at the slot's position", "[processor][lookback]")
{
    const auto input = makeNoise (2, 9600);
    const auto positionMs = GENERATE (-3.0f, 1.5f, -12.0f); // -12 ms is limited to the 5 ms Lookback
    CAPTURE (positionMs);

    const auto run = [&input, positionMs] (bool link) {
        PluginProcessor plugin;
        setParam (plugin, "lookback", 1.0f);
        setParam (plugin, "polyWindowMs", 20.0f);
        setParam (plugin, "slot1PosMs", positionMs);
        setParam (plugin, "slot1InjectLink", link ? 1.0f : 0.0f);
        setParam (plugin, "slot1InjectMs", link ? 33.0f : positionMs); // ignored while linked
        plugin.prepareToPlay (sampleRate, blockSize);
        return processInBlocks (plugin, input);
    };

    const auto linked = run (true);
    CHECK (maxDifference (linked, run (false)) < 1.0e-3f);
    CHECK (peak (linked) > 0.05f);
}

TEST_CASE ("Four slots at identical settings sum to four times one slot", "[processor][lookback]")
{
    const auto input = makeNoise (2, 9600);

    const auto run = [&input] (int numSlots) {
        PluginProcessor plugin;
        setParam (plugin, "lookback", 1.0f);
        setParam (plugin, "inputGainDb", -18.0f); // four times the wet signal stays under the ceiling

        for (int n = 1; n <= 4; ++n)
        {
            const auto prefix = "slot" + juce::String (n);
            setParam (plugin, prefix + "On", n <= numSlots ? 1.0f : 0.0f);
            setParam (plugin, prefix + "PosMs", 0.3f);
            setParam (plugin, prefix + "InjectMs", -1.26f);
            setParam (plugin, prefix + "GainDb", -3.0f);
            setParam (plugin, prefix + "Invert", 1.0f);
        }

        plugin.prepareToPlay (sampleRate, blockSize);
        return processInBlocks (plugin, input);
    };

    auto expected = run (1);
    const auto four = run (4);
    REQUIRE (peak (expected) > 0.02f);
    REQUIRE (peak (four) < 1.9f);

    expected.applyGain (4.0f);
    CHECK (maxDifference (expected, four) < 1.0e-5f);
}

TEST_CASE ("Each slot has its own position, offset, level and polarity", "[processor][lookback]")
{
    const auto input = makeNoise (1, 9600);

    // One slot at a time, then all together: the wet signal is their sum.
    const auto run = [&input] (int onlySlot) {
        PluginProcessor plugin;
        setParam (plugin, "lookback", 2.0f);
        setParam (plugin, "inputGainDb", -12.0f);

        const float positions[] = { 0.0f, -1.0f, 0.4f, -0.2f };
        const float injects[] = { 0.0f, -12.0f, 7.3f, 31.0f };
        const float gains[] = { 0.0f, -6.0f, 3.0f, -2.0f };

        for (int n = 1; n <= 4; ++n)
        {
            const auto prefix = "slot" + juce::String (n);
            setParam (plugin, prefix + "On", (onlySlot == 0 || onlySlot == n) ? 1.0f : 0.0f);
            setParam (plugin, prefix + "PosMs", positions[n - 1]);
            setParam (plugin, prefix + "InjectMs", injects[n - 1]);
            setParam (plugin, prefix + "GainDb", gains[n - 1]);
            setParam (plugin, prefix + "Invert", n == 3 ? 1.0f : 0.0f);
        }

        plugin.prepareToPlay (sampleRate, blockSize);
        return processInBlocks (plugin, input);
    };

    juce::AudioBuffer<float> sum (1, input.getNumSamples());
    sum.clear();

    for (int n = 1; n <= 4; ++n)
    {
        const auto single = run (n);
        CHECK (peak (single) > 0.02f);
        sum.addFrom (0, 0, single, 0, 0, single.getNumSamples());
    }

    CHECK (maxDifference (sum, run (0)) < 1.0e-5f);
}

TEST_CASE ("Changing the Lookback during playback fades and lands on the new delay", "[processor][lookback]")
{
    struct Change
    {
        int from;
        int to;
    };

    const auto change = GENERATE (Change { 0, 2 }, Change { 2, 1 }, Change { 1, 0 }, Change { 0, 1 });
    CAPTURE (change.from, change.to);

    // A low sine, so that any step stands out against the signal's own slope.
    const auto input = makeSine (48000, 100.0, 0.5f);
    const int changeAt = 40 * blockSize;

    PluginProcessor plugin;
    REQUIRE (setLayout (plugin, juce::AudioChannelSet::mono()));
    setParam (plugin, "lookback", (float) change.from);
    setParam (plugin, "slot1InjectMs", -3.0f);
    setParam (plugin, "mix", 50.0f);
    plugin.prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> output;
    output.makeCopyOf (input);
    juce::MidiBuffer midi;
    int allocations = 0;

    for (int start = 0; start + blockSize <= input.getNumSamples(); start += blockSize)
    {
        if (start == changeAt)
            setParam (plugin, "lookback", (float) change.to);

        juce::AudioBuffer<float> view (output.getArrayOfWritePointers(), 1, start, blockSize);
        const AllocationCounter counter;
        plugin.processBlock (view, midi);
        allocations += counter.count();
    }

    CHECK (allocations == 0);
    requireFinite (output);
    CHECK (plugin.getLatencySamples() == lookbackSamplesAt48k[change.to]);

    // No step: the sine moves at most 2 pi f A / fs per sample, and a 10 ms
    // fade of a signal of amplitude A adds at most A / 480.
    const float slope = juce::MathConstants<float>::twoPi * 100.0f * 0.5f / (float) sampleRate;
    const float limit = 1.5f * (slope + 0.5f / 480.0f);
    float worstStep = 0.0f;

    for (int i = changeAt - 100; i < changeAt + 4800; ++i)
        worstStep = juce::jmax (worstStep, std::abs (output.getSample (0, i) - output.getSample (0, i - 1)));

    CHECK (worstStep < limit);

    // Once settled, the output is what a plugin started at the new setting gives.
    PluginProcessor fresh;
    REQUIRE (setLayout (fresh, juce::AudioChannelSet::mono()));
    setParam (fresh, "lookback", (float) change.to);
    setParam (fresh, "slot1InjectMs", -3.0f);
    setParam (fresh, "mix", 50.0f);
    fresh.prepareToPlay (sampleRate, blockSize);
    const auto expected = processInBlocks (fresh, input);

    const int compareFrom = changeAt + 9600;
    const int compareTo = (input.getNumSamples() / blockSize) * blockSize;
    float worst = 0.0f;

    for (int i = compareFrom; i < compareTo; ++i)
        worst = juce::jmax (worst, std::abs (output.getSample (0, i) - expected.getSample (0, i)));

    CHECK (worst < 1.0e-4f);
}
