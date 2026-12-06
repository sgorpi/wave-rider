/*  Wave Rider — tests for the shapers and grit functions
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/Shaper.h>

using Catch::Approx;

// Both shapers with drive and grit, and the hard clip.

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    const char* typeName (int type)
    {
        static constexpr std::array<const char*, 3> names { "Bias", "Foldback", "Bit Crush" };
        return names[(size_t) type];
    }

    std::vector<float> sine (double frequency, double amplitude, int numSamples)
    {
        std::vector<float> out ((size_t) numSamples);

        for (int i = 0; i < numSamples; ++i)
            out[(size_t) i] = (float) (amplitude * std::sin (twoPi * frequency * i / sampleRate));

        return out;
    }

    // Runs a signal through a shaper, one channel.
    std::vector<float> shape (Shaper& shaper, const std::vector<float>& in)
    {
        std::vector<float> out (in.size());

        for (size_t i = 0; i < in.size(); ++i)
        {
            const auto frame = shaper.advance();
            out[i] = shaper.process (in[i], frame, 0);
        }

        return out;
    }

    Shaper makeShaper (float driveDb, int type, float gritPercent)
    {
        Shaper shaper;
        shaper.prepare (sampleRate);
        shaper.setTargets (driveDb, type, gritPercent);
        shaper.snapToTargets();
        return shaper;
    }

    struct SineFit
    {
        double amplitude = 0.0; // of the fundamental
        double residualRms = 0.0; // everything else
    };

    // Projects a whole number of periods onto sin and cos at the frequency.
    SineFit fitSine (const std::vector<float>& signal, int start, int numSamples, double frequency)
    {
        double s = 0.0, c = 0.0;

        for (int i = start; i < start + numSamples; ++i)
        {
            const auto phase = twoPi * frequency * i / sampleRate;
            s += signal[(size_t) i] * std::sin (phase);
            c += signal[(size_t) i] * std::cos (phase);
        }

        s *= 2.0 / numSamples;
        c *= 2.0 / numSamples;

        double residual = 0.0;

        for (int i = start; i < start + numSamples; ++i)
        {
            const auto phase = twoPi * frequency * i / sampleRate;
            const auto r = signal[(size_t) i] - (s * std::sin (phase) + c * std::cos (phase));
            residual += r * r;
        }

        return { std::sqrt (s * s + c * c), std::sqrt (residual / numSamples) };
    }

    float maxStep (const std::vector<float>& signal, size_t from, size_t to)
    {
        float worst = 0.0f;

        for (size_t i = juce::jmax ((size_t) 1, from); i < to; ++i)
            worst = juce::jmax (worst, std::abs (signal[i] - signal[i - 1]));

        return worst;
    }

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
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

    juce::AudioBuffer<float> makeNoise (int numChannels, int numSamples, float amplitude, juce::int64 seed = 99)
    {
        juce::AudioBuffer<float> buffer (numChannels, numSamples);
        juce::Random random (seed);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                buffer.setSample (ch, i, amplitude * (2.0f * random.nextFloat() - 1.0f));

        return buffer;
    }
}

//==============================================================================
// The grit functions on their own.

TEST_CASE ("Every grit function is the identity at amount 0", "[shaper][grit]")
{
    for (int type = 0; type < grit::numTypes; ++type)
        for (const auto x : { -16.0f, -1.0f, -0.3f, 0.0f, 1.0e-6f, 0.7f, 63.0f })
            CHECK (grit::functions[(size_t) type](x, 0.0f) == x);
}

TEST_CASE ("Foldback output never exceeds its threshold", "[shaper][grit]")
{
    juce::Random random (7);

    for (const auto amount : { 0.01f, 0.1f, 0.25f, 0.5f, 0.75f, 0.9f, 1.0f })
    {
        const auto threshold = grit::foldbackThreshold (amount);
        INFO ("amount " << amount << ", threshold " << threshold);
        float worst = 0.0f;

        for (int i = 0; i < 20000; ++i)
        {
            // Up to ±16 (a slot's limit) and well beyond it, as drive allows.
            const auto range = i < 10000 ? 16.0f : 4096.0f;
            const auto x = range * (2.0f * random.nextFloat() - 1.0f);
            worst = juce::jmax (worst, std::abs (grit::foldback (x, amount)));
        }

        for (const auto x : { -16.0f, 16.0f, -4096.0f, 4096.0f })
            worst = juce::jmax (worst, std::abs (grit::foldback (x, amount)));

        CHECK (worst <= threshold * (1.0f + 1.0e-6f));
    }
}

TEST_CASE ("The fold ratio is 0 at 0 %, rises evenly and reaches the maximum at 100 %", "[shaper][grit]")
{
    const auto maxRatio = grit::foldbackMaxRatio;

    CHECK (grit::foldbackRatio (0.0f) == 0.0f);
    CHECK (std::isinf (grit::foldbackThreshold (0.0f)));
    CHECK (grit::foldbackRatio (1.0f) == Approx (maxRatio).epsilon (1e-5));
    CHECK (grit::foldbackThreshold (1.0f) == Approx (1.0f / maxRatio).epsilon (1e-5));

    // Past the onset, even steps: the line from 1 at 0 % to the maximum at 100 %.
    for (const auto amount : { 0.05f, 0.1f, 0.25f, 0.5f, 0.75f })
    {
        INFO ("amount " << amount);
        CHECK (grit::foldbackRatio (amount) == Approx (1.0f + (maxRatio - 1.0f) * amount).epsilon (0.01));
    }

    // The onset comes in from 0 without a step, and the ratio never falls.
    float last = 0.0f;

    for (int i = 1; i <= 10000; ++i)
    {
        const auto ratio = grit::foldbackRatio ((float) i / 10000.0f);
        REQUIRE (ratio >= last);
        REQUIRE (ratio - last < 0.02f);
        last = ratio;
    }
}

TEST_CASE ("Foldback reflects at the threshold and is continuous", "[shaper][grit]")
{
    const float t = 0.5f;
    CHECK (grit::fold (0.3f, t) == 0.3f);
    CHECK (grit::fold (0.7f, t) == Approx (0.3f).margin (1e-6));
    CHECK (grit::fold (1.0f, t) == Approx (0.0f).margin (1e-6));
    CHECK (grit::fold (1.2f, t) == Approx (-0.2f).margin (1e-6));
    CHECK (grit::fold (-0.7f, t) == Approx (-0.3f).margin (1e-6));
    CHECK (grit::fold (2.0f, t) == Approx (0.0f).margin (1e-6));

    // A slow ramp through many folds never jumps.
    float last = grit::fold (-20.0f, t);

    for (int i = 1; i <= 400000; ++i)
    {
        const auto x = -20.0f + 40.0f * (float) i / 400000.0f;
        const auto y = grit::fold (x, t);
        REQUIRE (std::abs (y - last) <= 1.0e-4f + 1.0e-5f);
        last = y;
    }
}

TEST_CASE ("Bit Crush output lies on its quantisation grid", "[shaper][grit]")
{
    juce::Random random (3);

    CHECK (grit::crushBits (0.0f) == 16.0f);
    CHECK (grit::crushBits (1.0f) == 2.0f);
    CHECK (grit::crushStep (1.0f) == 0.5f);

    for (const auto amount : { 0.01f, 0.3f, 0.5f, 0.77f, 1.0f })
    {
        const auto step = grit::crushStep (amount);
        INFO ("amount " << amount << ", step " << step);

        for (int i = 0; i < 10000; ++i)
        {
            const auto x = 4.0f * (2.0f * random.nextFloat() - 1.0f);
            const auto y = grit::bitCrush (x, amount);
            const auto steps = y / step;

            REQUIRE (std::abs (steps - std::round (steps)) < 1.0e-3f + 1.0e-6f * std::abs (steps));
            REQUIRE (std::abs (y - x) <= 0.5f * step + 1.0e-6f * std::abs (x));
        }

        CHECK (grit::bitCrush (0.0f, amount) == 0.0f);
    }
}

//==============================================================================
// One shaper.

TEST_CASE ("At 0 dB drive and 0 % grit every shaper type passes a -12 dBFS sine unchanged", "[shaper]")
{
    const auto type = GENERATE (0, 1, 2);
    INFO (typeName (type));

    auto shaper = makeShaper (0.0f, type, 0.0f);

    // 1 kHz: 48 samples per period, so 0.5 s is a whole number of periods.
    const auto amplitude = juce::Decibels::decibelsToGain (-12.0);
    const auto in = sine (1000.0, amplitude, 48000);
    const auto out = shape (shaper, in);
    const auto fit = fitSine (out, 24000, 24000, 1000.0);

    CHECK (juce::Decibels::gainToDecibels (fit.amplitude / amplitude) == Approx (0.0).margin (0.1));
    CHECK (juce::Decibels::gainToDecibels (fit.residualRms / (fit.amplitude / std::sqrt (2.0))) < -60.0);

    // In fact it is exact.
    CHECK (out == in);
}

TEST_CASE ("At 0 % grit every type gives the same plain curve", "[shaper]")
{
    const auto driveDb = GENERATE (0.0f, 6.0f, 18.0f, 36.0f);
    INFO ("drive " << driveDb << " dB");

    const auto in = sine (110.0, 0.9, 9600);
    auto reference = makeShaper (driveDb, grit::biasType, 0.0f);
    const auto expected = shape (reference, in);

    for (int type = 1; type < grit::numTypes; ++type)
    {
        auto shaper = makeShaper (driveDb, type, 0.0f);
        CHECK (shape (shaper, in) == expected);
    }
}

TEST_CASE ("Drive keeps full scale at full scale and raises quiet signals", "[shaper]")
{
    for (const auto driveDb : { 0.0f, 6.0f, 12.0f, 24.0f, 36.0f })
    {
        INFO ("drive " << driveDb << " dB");
        auto shaper = makeShaper (driveDb, grit::biasType, 0.0f);
        const auto frame = shaper.advance();

        CHECK (shaper.process (1.0f, frame, 0) == Approx (1.0f).margin (1e-5));
        CHECK (shaper.process (-1.0f, frame, 0) == Approx (-1.0f).margin (1e-5));

        // A quiet signal is raised by (g - 1) / tanh (g - 1).
        const auto g = juce::Decibels::decibelsToGain (driveDb);
        const auto expected = driveDb > 0.0f ? (g - 1.0f) / std::tanh (g - 1.0f) : 1.0f;
        CHECK (shaper.process (1.0e-4f, frame, 0) / 1.0e-4f == Approx (expected).epsilon (1e-3));
    }
}

TEST_CASE ("Foldback level compensation keeps a full-scale sine at full scale", "[shaper]")
{
    const auto driveDb = GENERATE (0.0f, 12.0f, 36.0f);
    const auto gritPercent = GENERATE (25.0f, 50.0f, 75.0f, 100.0f);
    INFO ("drive " << driveDb << " dB, grit " << gritPercent << " %");

    auto shaper = makeShaper (driveDb, grit::foldbackType, gritPercent);
    const auto out = shape (shaper, sine (100.0, 1.0, 4800));

    float peak = 0.0f;

    for (const auto y : out)
        peak = juce::jmax (peak, std::abs (y));

    CHECK (peak <= 1.0f + 1.0e-4f);
    CHECK (peak > 0.5f);
}

TEST_CASE ("Foldback: drive does not add folds", "[shaper]")
{
    // Zero crossings of a sine after the shaper, in ten periods. The curve
    // after the fold is odd and monotonic, so it keeps every zero crossing;
    // only the fold adds them. (Turning points would not do: at high drive
    // the curve flattens the fold tips to exactly 1.) The amplitude 0.8 keeps
    // the fold's zero points (2 T, 4 T, ...) away from the sine's peak at
    // every amount below, and the hysteresis ignores rounding near zero.
    const auto zeroCrossings = [] (float driveDb, float gritPercent) {
        auto shaper = makeShaper (driveDb, grit::foldbackType, gritPercent);
        const auto out = shape (shaper, sine (100.0, 0.8, 4800));

        int count = 0;
        bool positive = false; // the sine starts upwards from 0

        for (const auto y : out)
        {
            if (positive ? y < -1.0e-3f : y > 1.0e-3f)
            {
                positive = ! positive;
                ++count;
            }
        }

        return count;
    };

    for (const auto gritPercent : { 0.0f, 10.0f, 25.0f, 50.0f, 75.0f, 100.0f })
    {
        INFO ("grit " << gritPercent << " %");
        const auto atZero = zeroCrossings (0.0f, gritPercent);

        CHECK (zeroCrossings (12.0f, gritPercent) == atZero);
        CHECK (zeroCrossings (36.0f, gritPercent) == atZero);
    }

    // A sine crosses zero twice per period (the first upward start is
    // counted too). Folded at T, a peak crosses again each time it passes
    // 2 T, 4 T, ...: at ratio 8 (T = 0.125), at 0.25, 0.5 and 0.75, six
    // more per peak.
    CHECK (zeroCrossings (0.0f, 0.0f) == 20);
    CHECK (zeroCrossings (0.0f, 100.0f) == 140);
}

TEST_CASE ("Foldback fades in without a step for a signal above full scale", "[shaper]")
{
    // A slot sum can be far above full scale. Sweeping the amount up from 0
    // must not fold it all at once: a threshold that started at full scale
    // would take this input from 4 to 0 in one sample. Coming in from
    // infinity, it sweeps through the folds over a few milliseconds.
    Shaper shaper;
    shaper.prepare (sampleRate);
    shaper.setTargets (0.0f, grit::foldbackType, 0.0f);
    shaper.snapToTargets();
    shaper.setTargets (0.0f, grit::foldbackType, 5.0f); // 20 ms ramp to 5 %

    float last = shaper.process (4.0f, shaper.advance(), 0);
    float worst = 0.0f;

    for (int i = 0; i < 2400; ++i)
    {
        const auto y = shaper.process (4.0f, shaper.advance(), 0);
        worst = juce::jmax (worst, std::abs (y - last));
        last = y;
    }

    CHECK (worst < 0.25f);
}

TEST_CASE ("Bias leaves no DC on a sine after settling", "[shaper]")
{
    const auto driveDb = GENERATE (0.0f, 6.0f, 18.0f, 36.0f);
    const auto gritPercent = GENERATE (20.0f, 60.0f, 100.0f);
    INFO ("drive " << driveDb << " dB, grit " << gritPercent << " %");

    auto shaper = makeShaper (driveDb, grit::biasType, gritPercent);
    const auto out = shape (shaper, sine (200.0, 0.5, 48000));

    // Over the last 100 ms, a whole number of periods.
    double sum = 0.0, square = 0.0;

    for (size_t i = 43200; i < out.size(); ++i)
    {
        sum += out[i];
        square += (double) out[i] * out[i];
    }

    const auto mean = sum / 4800.0;
    const auto rms = std::sqrt (square / 4800.0);

    CHECK (std::abs (mean) < 1.0e-3 * rms);

    // And it is really distorting: the plain curve on the same sine differs.
    auto plain = makeShaper (driveDb, grit::biasType, 0.0f);
    const auto clean = shape (plain, sine (200.0, 0.5, 48000));
    float difference = 0.0f;

    for (size_t i = 43200; i < out.size(); ++i)
        difference = juce::jmax (difference, std::abs (out[i] - clean[i]));

    CHECK (difference > 0.01f);
}

TEST_CASE ("Bias is heard without drive", "[shaper]")
{
    // Bias brings a curve of its own, so it adds a second harmonic at 0 dB
    // drive: about -52 dB at 10 %, -40 dB at 20 % and -15 dB at full amount
    // on a -6 dBFS sine.
    struct Case
    {
        float gritPercent;
        double atLeastDb;
        double atMostDb;
    };

    for (const auto c : { Case { 10.0f, -56.0, -48.0 }, Case { 20.0f, -44.0, -36.0 }, Case { 100.0f, -19.0, -11.0 } })
    {
        INFO ("grit " << c.gritPercent << " %");
        auto shaper = makeShaper (0.0f, grit::biasType, c.gritPercent);

        // 1 kHz, 48 samples per period; the last 0.5 s after the blocker settled.
        const auto out = shape (shaper, sine (1000.0, 0.5, 72000));
        const auto fundamental = fitSine (out, 48000, 24000, 1000.0).amplitude;
        const auto second = fitSine (out, 48000, 24000, 2000.0).amplitude;
        const auto relativeDb = juce::Decibels::gainToDecibels (second / fundamental, -400.0);

        CHECK (relativeDb > c.atLeastDb);
        CHECK (relativeDb < c.atMostDb);
    }

    // And at 0 % it is still exactly transparent.
    auto off = makeShaper (0.0f, grit::biasType, 0.0f);
    const auto in = sine (200.0, 0.5, 4800);
    CHECK (shape (off, in) == in);
}

TEST_CASE ("A grit amount change on Bias does not thump", "[shaper]")
{
    // The static offset is taken away at once, not left to the DC blocker.
    auto shaper = makeShaper (24.0f, grit::biasType, 0.0f);
    std::vector<float> silence (9600, 0.0f);

    shaper.setTargets (24.0f, grit::biasType, 100.0f);
    const auto out = shape (shaper, silence);

    for (const auto y : out)
        REQUIRE (std::abs (y) < 1.0e-6f);
}

TEST_CASE ("Switching grit type during a sine does not jump", "[shaper]")
{
    const auto from = GENERATE (0, 1, 2);
    const auto to = GENERATE (0, 1, 2);

    if (from == to)
        return;

    INFO (typeName (from) << " -> " << typeName (to));

    constexpr float driveDb = 12.0f;
    constexpr float gritPercent = 60.0f;
    const auto in = sine (100.0, 0.8, 9600);

    // The signal's own largest step with each type alone.
    auto alone = [&] (int type) {
        auto shaper = makeShaper (driveDb, type, gritPercent);
        const auto out = shape (shaper, in);
        return maxStep (out, 2400, out.size());
    };

    const auto ownStep = juce::jmax (alone (from), alone (to));
    const auto allowed = ownStep * 1.05f + 0.01f;
    float largestHardJump = 0.0f;

    // Switch at a few phases, including at a peak (4920) where the types differ most.
    for (const int switchAt : { 4800, 4920, 5000, 5160 })
    {
        INFO ("switch at sample " << switchAt);
        auto shaper = makeShaper (driveDb, from, gritPercent);
        std::vector<float> out (in.size());
        float hardJump = 0.0f;

        for (size_t i = 0; i < in.size(); ++i)
        {
            if ((int) i == switchAt)
            {
                // What a switch without a crossfade would do.
                auto a = makeShaper (driveDb, from, gritPercent);
                auto b = makeShaper (driveDb, to, gritPercent);
                const auto fa = a.advance();
                const auto fb = b.advance();
                hardJump = std::abs (a.process (in[i], fa, 0) - b.process (in[i], fb, 0));

                shaper.setTargets (driveDb, to, gritPercent);
            }

            const auto frame = shaper.advance();
            out[i] = shaper.process (in[i], frame, 0);
        }

        // The crossfade adds at most (1 / 480) of the difference per sample.
        const auto step = maxStep (out, 2400, out.size());
        INFO ("own step " << ownStep << ", with switch " << step << ", hard jump " << hardJump);
        CHECK (step <= allowed);
        largestHardJump = juce::jmax (largestHardJump, hardJump);
    }

    // Without the crossfade the test would fail.
    CHECK (largestHardJump > allowed);
}

TEST_CASE ("Channels of one shaper are independent", "[shaper]")
{
    auto shaper = makeShaper (18.0f, grit::biasType, 70.0f);
    auto single = makeShaper (18.0f, grit::biasType, 70.0f);
    const auto a = sine (200.0, 0.6, 4800);
    const auto b = sine (310.0, 0.3, 4800);

    for (size_t i = 0; i < a.size(); ++i)
    {
        const auto frame = shaper.advance();
        const auto frameSingle = single.advance();
        const auto left = shaper.process (a[i], frame, 0);
        shaper.process (b[i], frame, 1);
        REQUIRE (left == single.process (a[i], frameSingle, 0));
    }
}

TEST_CASE ("Shaper does not allocate after prepare", "[shaper]")
{
    Shaper shaper;
    shaper.prepare (sampleRate);
    float sink = 0.0f;

    AllocationCounter counter;

    for (int type = 0; type < grit::numTypes; ++type)
    {
        shaper.setTargets (24.0f, type, 80.0f);

        for (int i = 0; i < 1000; ++i)
        {
            const auto frame = shaper.advance();
            sink += shaper.process ((float) std::sin (0.01 * i), frame, i & 1);
        }
    }

    shaper.snapToTargets();
    const auto allocations = counter.count();

    CHECK (allocations == 0);
    CHECK (std::isfinite (sink));
}

//==============================================================================
// In the processor.

TEST_CASE ("The eval shaper acts on the wet signal and the total shaper after the mix", "[shaper][processor]")
{
    const auto input = makeNoise (2, 9600, 0.25f);

    SECTION ("Eval drive does nothing with Mix at 0 %")
    {
        PluginProcessor plugin;
        setParam (plugin, "mix", 0.0f);
        setParam (plugin, "evalDriveDb", 36.0f);
        setParam (plugin, "evalGrit", 100.0f);
        setParam (plugin, "evalGritType", 1.0f);
        plugin.prepareToPlay (sampleRate, 256);

        const auto output = processInBlocks (plugin, input, 256);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < input.getNumSamples(); ++i)
                REQUIRE (output.getSample (ch, i) == input.getSample (ch, i));
    }

    SECTION ("Total drive shapes the dry signal with Mix at 0 %")
    {
        PluginProcessor plugin;
        setParam (plugin, "mix", 0.0f);
        setParam (plugin, "totalDriveDb", 24.0f);
        plugin.prepareToPlay (sampleRate, 256);

        const auto output = processInBlocks (plugin, input, 256);
        auto shaper = makeShaper (24.0f, grit::biasType, 0.0f);
        const auto frame = shaper.advance();

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < input.getNumSamples(); ++i)
                REQUIRE (output.getSample (ch, i) == Approx (shaper.process (input.getSample (ch, i), frame, ch)).margin (1e-6));
    }

    SECTION ("Eval drive shapes the wet signal with Mix at 100 %")
    {
        PluginProcessor reference;
        PluginProcessor plugin;
        setParam (plugin, "evalDriveDb", 24.0f);
        reference.prepareToPlay (sampleRate, 256);
        plugin.prepareToPlay (sampleRate, 256);

        const auto clean = processInBlocks (reference, input, 256);
        const auto output = processInBlocks (plugin, input, 256);
        auto shaper = makeShaper (24.0f, grit::biasType, 0.0f);
        const auto frame = shaper.advance();

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < input.getNumSamples(); ++i)
                REQUIRE (output.getSample (ch, i) == Approx (shaper.process (clean.getSample (ch, i), frame, ch)).margin (1e-5));
    }
}

TEST_CASE ("Hard clip output never exceeds the clip level", "[shaper][processor]")
{
    const auto clipDb = GENERATE (-24.0f, -12.0f, -3.0f, 0.0f);
    INFO ("clip at " << clipDb << " dBFS");

    PluginProcessor plugin;
    setParam (plugin, "hardClipOn", 1.0f);
    setParam (plugin, "hardClipDb", clipDb);
    setParam (plugin, "inputGainDb", 6.0f);
    plugin.prepareToPlay (sampleRate, 128);

    const auto output = processInBlocks (plugin, makeNoise (2, 24000, 0.9f), 128);
    const auto level = juce::Decibels::decibelsToGain (clipDb);

    CHECK (output.getMagnitude (0, output.getNumSamples()) <= level * (1.0f + 1.0e-6f));
    CHECK (output.getMagnitude (0, output.getNumSamples()) >= level * 0.99f);
}

TEST_CASE ("Hard clip fades in over 10 ms when switched on", "[shaper][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "mix", 0.0f);
    setParam (plugin, "hardClipDb", -12.0f);
    plugin.prepareToPlay (sampleRate, 64);

    juce::AudioBuffer<float> input (1, 4800);

    for (int i = 0; i < input.getNumSamples(); ++i)
        input.setSample (0, i, (float) (0.9 * std::sin (twoPi * 100.0 * i / sampleRate)));

    juce::AudioBuffer<float> output;
    output.makeCopyOf (input);
    juce::MidiBuffer midi;
    float worst = 0.0f;

    for (int done = 0; done < input.getNumSamples(); done += 64)
    {
        if (done == 2496) // 24 samples before a peak of the 100 Hz sine
            setParam (plugin, "hardClipOn", 1.0f);

        juce::AudioBuffer<float> block (output.getArrayOfWritePointers(), 1, done, 64);
        plugin.processBlock (block, midi);
    }

    for (int i = 1; i < output.getNumSamples(); ++i)
        worst = juce::jmax (worst, std::abs (output.getSample (0, i) - output.getSample (0, i - 1)));

    // The sine's own step is 2 pi 100 / 48000 x 0.9 = 0.012; the jump would be 0.65.
    CHECK (worst < 0.02f);
    CHECK (output.getMagnitude (0, 4000, 800) <= 0.2512f);
}

TEST_CASE ("Extreme tone settings stay finite and under the ceiling", "[shaper][processor]")
{
    const auto type = GENERATE (0, 1, 2);
    INFO (typeName (type));

    PluginProcessor plugin;
    setParam (plugin, "inputGainDb", 24.0f);
    setParam (plugin, "outputGainDb", 24.0f);
    setParam (plugin, "polyDegree", 8.0f);
    setParam (plugin, "polyWindowMs", 0.1f);
    setParam (plugin, "evalDriveDb", 36.0f);
    setParam (plugin, "evalGritType", (float) type);
    setParam (plugin, "evalGrit", 100.0f);
    setParam (plugin, "totalDriveDb", 36.0f);
    setParam (plugin, "totalGritType", (float) type);
    setParam (plugin, "totalGrit", 100.0f);
    setParam (plugin, "wetMode", 1.0f);

    for (int n = 1; n <= 4; ++n)
    {
        setParam (plugin, "slot" + juce::String (n) + "On", 1.0f);
        setParam (plugin, "slot" + juce::String (n) + "PosMs", 50.0f);
        setParam (plugin, "slot" + juce::String (n) + "GainDb", 12.0f);
    }

    plugin.prepareToPlay (sampleRate, 256);

    auto input = makeNoise (2, 24000, 1.0f);

    // A few non-finite input samples, too.
    input.setSample (0, 5000, std::numeric_limits<float>::quiet_NaN());
    input.setSample (1, 7000, std::numeric_limits<float>::infinity());

    const auto output = processInBlocks (plugin, input, 256);
    bool finite = true;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            finite = finite && std::isfinite (output.getSample (ch, i));

    CHECK (finite);
    CHECK (output.getMagnitude (0, output.getNumSamples()) <= PluginProcessor::safetyCeiling);

    // The shapers' state survived: after the bad samples the output is not stuck.
    CHECK (output.getMagnitude (0, 20000, 4000) > 0.01f);
}
