/*  Wave Rider — tests for the per-slot level compensation
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <dsp/EvalSlot.h>
#include <dsp/FitPair.h>
#include <dsp/PolyFit.h>

using Catch::Approx;

// Level comp: slotNLevelComp in docs/parameters.md.

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 256;

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    juce::AudioBuffer<float> makeNoise (int numSamples, float amplitude)
    {
        juce::AudioBuffer<float> buffer (2, numSamples);
        juce::Random random (4711);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
                buffer.setSample (ch, i, amplitude * (random.nextFloat() * 2.0f - 1.0f));

        return buffer;
    }

    /** Runs the input through the plugin in whole blocks and returns the output. */
    juce::AudioBuffer<float> render (PluginProcessor& plugin, const juce::AudioBuffer<float>& input)
    {
        juce::AudioBuffer<float> output (input);
        juce::MidiBuffer midi;

        for (int done = 0; done + blockSize <= output.getNumSamples(); done += blockSize)
        {
            juce::AudioBuffer<float> block (output.getArrayOfWritePointers(), 2, done, blockSize);
            plugin.processBlock (block, midi);
        }

        return output;
    }

    /** RMS of channel 0 in dB, after the first `skip` samples. */
    double rmsDb (const juce::AudioBuffer<float>& buffer, int skip)
    {
        double sum = 0.0;
        const int n = buffer.getNumSamples() - skip;

        for (int i = skip; i < buffer.getNumSamples(); ++i)
            sum += juce::square ((double) buffer.getSample (0, i));

        return 10.0 * std::log10 (sum / n);
    }

    FitPair fitOf (int windowSamples)
    {
        FitPair fit;
        fit.prepare (sampleRate, 2400);
        fit.setWindow (windowSamples);
        fit.reset();
        return fit;
    }

    EvalSlot::Frame frameAt (double positionSamples, double amount = 1.0)
    {
        EvalSlot::Frame frame;
        frame.gain = 1.0f;
        frame.positionSamples = positionSamples;
        frame.basePositionSamples = positionSamples;
        frame.levelCompAmount = amount;
        return frame;
    }

    struct Curve
    {
        double strength = EvalSlot::compStrength;
        double knee = EvalSlot::compKneeWindows;
    };

    /** The full noise law with no knee: sqrt (N (0) / N (p)). */
    constexpr Curve fullLaw { 1.0, 0.0 };

    double compensation (const FitPair& fit, double positionSamples, int degree, Curve curve = {})
    {
        return fit.crossfaded ([&] (const RefreshingFit& f) { return EvalSlot::compGain (f, positionSamples, degree, curve.strength, curve.knee); });
    }

    double toDb (double gain)
    {
        return 20.0 * std::log10 (gain);
    }
}

TEST_CASE ("The noise power is the sum of the fit's squared taps", "[levelcomp]")
{
    const auto window = GENERATE (3, 10, 96);
    const auto degree = GENERATE (range (0, 9));
    CAPTURE (window, degree);

    PolyFit fit;
    fit.prepare (window);
    fit.configure (window);

    for (const auto x : { 0.0, 0.5 * (window - 1), window - 1.0, 2.0 * window, 4.0 * window + 0.3 })
    {
        CAPTURE (x);

        // The fit is linear in its window: tap j is its value for a unit
        // impulse at sample j.
        double sum = 0.0;

        for (int j = 0; j < window; ++j)
        {
            fit.reset();

            for (int k = 0; k < window; ++k)
                fit.update (k == j ? 1.0 : 0.0);

            sum += juce::square (fit.evaluate (x, degree));
        }

        CHECK (fit.noisePower (x, degree) == Approx (sum).epsilon (1.0e-9));
    }
}

TEST_CASE ("Level comp only attenuates, and is exactly 1 where it does nothing", "[levelcomp]")
{
    const auto degree = GENERATE (range (0, 9));
    CAPTURE (degree);
    const auto fit = fitOf (96);

    SECTION ("off")
    {
        for (const auto p : { -500.0, -50.0, 0.0, 96.0, 1200.0 })
            CHECK (EvalSlot::levelCompensation (fit, frameAt (p, 0.0), degree, degree, 1.0) == 1.0);
    }

    SECTION ("inside the window, from the oldest to the newest sample")
    {
        for (const auto p : { -95.0, -48.0, -10.5, -1.0, 0.0 })
            CHECK (compensation (fit, p, degree) == 1.0);
    }

    SECTION ("outside the window, on both sides")
    {
        for (const auto oldest : { false, true })
        {
            double previous = 1.0;

            for (const auto distance : { 1.0, 10.0, 48.0, 96.0, 288.0, 1200.0 })
            {
                const auto p = oldest ? -95.0 - distance : distance;
                CAPTURE (p);
                const auto g = compensation (fit, p, degree);

                if (degree == 0)
                {
                    // A moving average has the same noise gain everywhere.
                    CHECK (g == Approx (1.0));
                }
                else
                {
                    CHECK (g < previous);
                    CHECK (g > 0.0);
                }

                previous = g;
            }
        }
    }

    SECTION ("strength 0 does nothing")
    {
        for (const auto p : { -500.0, 1.0, 1200.0 })
            CHECK (compensation (fit, p, degree, { 0.0, 0.25 }) == 1.0);
    }
}

TEST_CASE ("Level comp is the same distance before and after the window", "[levelcomp]")
{
    const auto degree = GENERATE (1, 3, 8);
    const auto window = GENERATE (10, 96);
    CAPTURE (degree, window);
    const auto fit = fitOf (window);

    for (const auto distance : { 0.5, 3.0, 0.4 * window, 1.0 * window, 3.0 * window })
    {
        CAPTURE (distance);
        CHECK (compensation (fit, -(window - 1.0) - distance, degree) == Approx (compensation (fit, distance, degree)).epsilon (1.0e-9));
    }
}

TEST_CASE ("Level comp strength is a fraction of the noise law in dB", "[levelcomp]")
{
    const auto degree = GENERATE (1, 3, 5, 8);
    CAPTURE (degree);
    const auto fit = fitOf (96);

    for (const auto p : { 24.0, 96.0, 288.0 })
    {
        CAPTURE (p);

        // The full law with no knee is sqrt (N (0) / N (p)).
        const auto& active = fit.getActiveFit();
        const auto law = std::sqrt (active.noisePower (95.0, degree) / active.noisePower (95.0 + p, degree));
        CHECK (compensation (fit, p, degree, fullLaw) == Approx (law).epsilon (1.0e-6));

        for (const auto strength : { 0.25, 0.5, 0.75 })
        {
            CAPTURE (strength);
            CHECK (toDb (compensation (fit, p, degree, { strength, 0.0 })) == Approx (strength * toDb (law)).epsilon (1.0e-6));
        }
    }
}

TEST_CASE ("The knee makes the cut start with zero slope", "[levelcomp]")
{
    const auto degree = GENERATE (1, 3, 8);
    CAPTURE (degree);
    const auto fit = fitOf (96);
    const Curve noKnee { 0.5, 0.0 };
    const Curve knee { 0.5, 0.25 };

    // A tenth of a sample outside: the law has its full slope, the knee almost none.
    for (const auto p : { 0.1, -95.1 })
    {
        CAPTURE (p);
        const auto hard = toDb (compensation (fit, p, degree, noKnee));
        const auto soft = toDb (compensation (fit, p, degree, knee));
        CHECK (hard < 0.0);
        CHECK (soft > 0.01 * hard);
    }

    // Far out the knee shifts the law by about its width: the cut is a bit smaller.
    const auto farHard = toDb (compensation (fit, 288.0, degree, noKnee));
    const auto farSoft = toDb (compensation (fit, 288.0, degree, knee));
    CHECK (farSoft > farHard);
    CHECK (farSoft < 0.9 * farHard);
}

TEST_CASE ("Level comp changes smoothly with the position", "[levelcomp]")
{
    // The steepest slope of the full law, measured with numpy over degrees
    // 1 .. 8 and windows from degree + 2 samples up, is 63 / W per sample of
    // position. A knee and a lower strength only make it gentler.
    const auto degree = GENERATE (range (1, 9));
    const auto window = GENERATE_COPY (degree + 2, 20, 96);
    CAPTURE (degree, window);

    const auto fit = fitOf (window);
    constexpr double step = 0.05;
    const double bound = 70.0 / window * step;

    for (const auto& settings : { fullLaw, Curve {} })
    {
        double previous = compensation (fit, -1200.0, degree, settings);
        double worst = 0.0;

        for (double p = -1200.0 + step; p < 1200.0; p += step)
        {
            const auto g = compensation (fit, p, degree, settings);
            worst = std::max (worst, std::abs (g - previous));
            previous = g;
        }

        CHECK (worst <= bound);
    }
}

TEST_CASE ("With the full law, white noise outside the window is as loud as at the newest sample", "[levelcomp]")
{
    const auto degree = GENERATE (1, 3, 5, 8);
    CAPTURE (degree);

    auto fit = fitOf (96);
    juce::Random random (23);

    // RMS of the fit's value at 0 and at a few positions on both sides.
    const std::array<double, 4> positions { 96.0, 288.0, -95.0 - 96.0, -95.0 - 288.0 };
    double atZero = 0.0;
    std::array<double, 4> sums {};

    for (int i = 0; i < 48000; ++i)
    {
        fit.push (random.nextDouble() * 2.0 - 1.0);

        if (i < 96)
            continue;

        atZero += juce::square (fit.evaluate (0.0, degree));

        for (size_t n = 0; n < positions.size(); ++n)
            sums[n] += juce::square (fit.evaluate (positions[n], degree));
    }

    for (size_t n = 0; n < positions.size(); ++n)
    {
        CAPTURE (positions[n]);
        const auto compensatedDb = 10.0 * std::log10 (sums[n] / atZero) + toDb (compensation (fit, positions[n], degree, fullLaw));
        CHECK (compensatedDb == Approx (0.0).margin (0.5));
    }
}

TEST_CASE ("Level comp follows the base position, not the modulation", "[levelcomp]")
{
    const auto fit = fitOf (96);

    auto frame = frameAt (10.0);
    frame.basePositionSamples = 288.0;
    CHECK (EvalSlot::levelCompensation (fit, frame, 3, 3, 1.0) == Approx (compensation (fit, 288.0, 3)).epsilon (1.0e-12));

    frame.basePositionSamples = -20.0;
    frame.positionSamples = 600.0;
    CHECK (EvalSlot::levelCompensation (fit, frame, 3, 3, 1.0) == 1.0);
}

TEST_CASE ("A slot reports its base position", "[levelcomp]")
{
    EvalSlot slot;
    slot.prepare (sampleRate);

    EvalSlot::Targets targets;
    targets.on = true;
    targets.positionMs = 1.0f;
    targets.positionCycles = 1.5f;
    targets.lfo1DepthPercent = 20.0f;
    targets.envDepthPercent = -10.0f;
    slot.setTargets (targets);
    slot.snapToTargets();

    ModSources::Values mod;
    mod.lfo = { 1.0f, 0.0f };
    mod.env[0] = 1.0f;
    mod.periodSamples = sampleRate / 220.0;

    auto frame = slot.advance (mod);
    CHECK (frame.positionSamples == Approx ((1.0 + 5.0 - 2.5) * 48.0));
    CHECK (frame.basePositionSamples == Approx (48.0));

    // In Note mode the base is the cycles times the period.
    targets.noteMode = true;
    slot.setTargets (targets);
    slot.snapToTargets();
    frame = slot.advance (mod);
    CHECK (frame.basePositionSamples == Approx (1.5 * sampleRate / 220.0));
}

TEST_CASE ("In the plugin, Level comp keeps part of the boost and lets the LFO swing", "[levelcomp][processor]")
{
    const auto degree = GENERATE (1, 3);
    CAPTURE (degree);

    const auto input = makeNoise (blockSize * 200, 0.05f);
    constexpr int settle = blockSize * 20;

    // Window 2 ms = 96 samples: one window beyond the newest sample, and
    // one window before the oldest.
    const auto levelAt = [&input, degree] (float positionMs, bool comp) {
        PluginProcessor plugin;
        setParam (plugin, "polyDegree", (float) degree);
        setParam (plugin, "slot1PosMs", positionMs);
        setParam (plugin, "slot1LevelComp", comp ? 1.0f : 0.0f);
        plugin.prepareToPlay (sampleRate, blockSize);
        return rmsDb (render (plugin, input), settle);
    };

    const auto reference = levelAt (0.0f, true);
    CHECK (levelAt (0.0f, false) == reference);

    for (const auto positionMs : { 2.0f, -2.0f - 95.0f / 48.0f })
    {
        CAPTURE (positionMs);
        const auto on = levelAt (positionMs, true);
        const auto off = levelAt (positionMs, false);
        CHECK (on < off - 2.0);
        CHECK (on > reference + 2.0);
    }

    // With an LFO on the position the gain stays put, so the level swings.
    PluginProcessor plugin;
    setParam (plugin, "slot1PosMs", 2.0f);
    setParam (plugin, "slot1Lfo1Depth", 8.0f); // ±2 ms
    setParam (plugin, "slot1LevelComp", 1.0f);
    setParam (plugin, "lfo1RateHz", 5.0f);
    plugin.prepareToPlay (sampleRate, 64);

    juce::AudioBuffer<float> buffer (2, 64);
    juce::MidiBuffer midi;
    double lo = 1.0, hi = 0.0, nearest = 1.0e9, farthest = -1.0e9;

    for (int b = 0; b < 750; ++b) // 1 s
    {
        buffer.clear();
        plugin.processBlock (buffer, midi);

        if (b >= 150)
        {
            const auto& frame = plugin.getSlotFrame (0);
            lo = std::min (lo, frame.levelComp);
            hi = std::max (hi, frame.levelComp);
            nearest = std::min (nearest, frame.positionSamples);
            farthest = std::max (farthest, frame.positionSamples);
        }
    }

    CHECK (farthest - nearest > 150.0);
    CHECK (hi - lo < 1.0e-9);
    CHECK (hi < 1.0);
}

TEST_CASE ("Level comp at or before the newest sample is bit-identical to off", "[levelcomp][processor]")
{
    const auto positionMs = GENERATE (0.0f, -0.4f, -1.5f);
    CAPTURE (positionMs);

    const auto input = makeNoise (blockSize * 40, 0.5f);

    const auto output = [&input, positionMs] (bool comp) {
        PluginProcessor plugin;
        setParam (plugin, "slot1PosMs", positionMs);
        setParam (plugin, "slot1LevelComp", comp ? 1.0f : 0.0f);
        plugin.prepareToPlay (sampleRate, blockSize);
        return render (plugin, input);
    };

    const auto off = output (false);
    const auto on = output (true);
    int different = 0;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < off.getNumSamples(); ++i)
            if (! juce::exactlyEqual (off.getSample (ch, i), on.getSample (ch, i)))
                ++different;

    CHECK (different == 0);
}

TEST_CASE ("Level comp does not jump on a switch, a degree change or a window change", "[levelcomp][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1PosMs", 2.0f); // one window
    plugin.prepareToPlay (sampleRate, 1);

    juce::AudioBuffer<float> sample (2, 1);
    juce::MidiBuffer midi;
    juce::Random random (17);

    const auto runSamples = [&] (int numSamples) {
        double worst = 0.0;
        double previous = plugin.getSlotFrame (0).levelComp;

        for (int i = 0; i < numSamples; ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
                sample.setSample (ch, 0, random.nextFloat() - 0.5f);

            plugin.processBlock (sample, midi);
            const auto g = plugin.getSlotFrame (0).levelComp;
            worst = std::max (worst, std::abs (g - previous));
            previous = g;
        }

        return worst;
    };

    runSamples (960);
    CHECK (plugin.getSlotFrame (0).levelComp == 1.0);

    // Switched on: a 10 ms fade from 1 to the gain at p = W.
    setParam (plugin, "slot1LevelComp", 1.0f);
    CHECK (runSamples (960) < 0.01);
    const auto atDegree3 = plugin.getSlotFrame (0).levelComp;
    CHECK (atDegree3 < 0.5);

    // Degree 3 to 6: the two gains are crossfaded over 10 ms.
    setParam (plugin, "polyDegree", 6.0f);
    CHECK (runSamples (960) < 0.01);
    const auto atDegree6 = plugin.getSlotFrame (0).levelComp;
    CHECK (atDegree6 < atDegree3);

    // Window 2 ms to 1 ms: p is now two windows, and the change is crossfaded.
    setParam (plugin, "polyWindowMs", 1.0f);
    CHECK (runSamples (1920) < 0.01);
    CHECK (plugin.getSlotFrame (0).levelComp < atDegree6);
}

TEST_CASE ("Level comp does not allocate", "[levelcomp][processor]")
{
    PluginProcessor plugin;

    for (int n = 1; n <= 4; ++n)
    {
        const auto id = "slot" + juce::String (n);
        setParam (plugin, id + "On", 1.0f);
        setParam (plugin, id + "PosMs", 0.5f * (float) n);
        setParam (plugin, id + "Lfo1Depth", 20.0f);
        setParam (plugin, id + "LevelComp", 1.0f);
    }

    setParam (plugin, "lfo1RateHz", 20.0f);
    plugin.prepareToPlay (sampleRate, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    int allocations = 0;

    for (int b = 0; b < 20; ++b)
    {
        if (b == 10)
            setParam (plugin, "polyDegree", 7.0f);


        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buffer.setSample (ch, i, 0.3f * std::sin ((float) (b * 512 + i) * 0.05f));

        const AllocationCounter counter;
        plugin.processBlock (buffer, midi);
        allocations += counter.count();
    }

    CHECK (allocations == 0);
}
