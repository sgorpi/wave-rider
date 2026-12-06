/*  Wave Rider — tests for Peak comp, the bell cut at the fit's peak
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <dsp/FitPair.h>
#include <dsp/PeakComp.h>
#include <dsp/PolyFit.h>
#include <juce_dsp/juce_dsp.h>

using Catch::Approx;

// Peak comp: peakCompDb in docs/parameters.md, "Peak comp" in architecture.md.

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int window = 480; // 10 ms

    /** The taps of a slot at `position` samples, newest first: the fit's
        response to an impulse, read at the position as the impulse ages. */
    std::vector<double> slotTaps (int degree, int windowSamples, double position)
    {
        PolyFit fit;
        fit.prepare (windowSamples);
        fit.configure (windowSamples);

        std::vector<double> taps;

        for (int n = 0; n < windowSamples; ++n)
        {
            fit.update (n == 0 ? 1.0 : 0.0);
            taps.push_back (fit.evaluate (windowSamples - 1 + position, degree));
        }

        return taps;
    }

    /** |H| of taps at a frequency in cycles per sample. */
    double magnitudeAt (const std::vector<double>& taps, double frequency)
    {
        std::complex<double> sum;

        for (size_t n = 0; n < taps.size(); ++n)
            sum += taps[n] * std::polar (1.0, -juce::MathConstants<double>::twoPi * frequency * (double) n);

        return std::abs (sum);
    }

    /** The frequency of the largest |H| between lo and hi, in cycles per sample. */
    double peakFrequency (const std::vector<double>& taps, double lo, double hi)
    {
        double best = lo, bestMagnitude = 0.0;

        for (int i = 0; i <= 4000; ++i)
        {
            const double f = lo + (hi - lo) * i / 4000.0;
            const double m = magnitudeAt (taps, f);

            if (m > bestMagnitude)
            {
                best = f;
                bestMagnitude = m;
            }
        }

        return best;
    }

    FitPair fitOf (int windowSamples)
    {
        FitPair fit;
        fit.prepare (sampleRate, 2400);
        fit.setWindow (windowSamples);
        fit.reset();
        return fit;
    }

    PeakComp peakCompAt (float cutDb, const FitPair& fit, int degree)
    {
        PeakComp peak;
        peak.setTarget (cutDb);
        peak.prepare (sampleRate);
        peak.advance (fit, degree, degree, 1.0);
        return peak;
    }

    constexpr int fftOrder = 16;
    constexpr int fftSize = 1 << fftOrder;

    /** The largest |H| over all frequencies, of a response of up to fftSize samples. */
    double maxMagnitude (const std::vector<float>& response)
    {
        juce::dsp::FFT fft (fftOrder);
        std::vector<float> data ((size_t) fftSize * 2, 0.0f);
        std::copy (response.begin(), response.end(), data.begin());
        fft.performFrequencyOnlyForwardTransform (data.data());
        return *std::max_element (data.begin(), data.begin() + fftSize / 2 + 1);
    }

    /** By how much the cut lowers the peak of a slot at `position`, in dB. */
    double peakDropDb (int degree, double position, float cutDb)
    {
        const auto taps = slotTaps (degree, window, position);
        const auto fit = fitOf (window);
        auto peak = peakCompAt (cutDb, fit, degree);

        std::vector<float> plain (fftSize, 0.0f), cut (fftSize, 0.0f);

        for (int n = 0; n < fftSize; ++n)
        {
            const auto x = n < (int) taps.size() ? (float) taps[(size_t) n] : 0.0f;
            plain[(size_t) n] = x;
            peak.advance (fit, degree, degree, 1.0);
            cut[(size_t) n] = peak.process (x, 0);
        }

        return 20.0 * std::log10 (maxMagnitude (cut) / maxMagnitude (plain));
    }

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }
}

TEST_CASE ("The table's peak frequencies are the fit's", "[peakcomp]")
{
    const auto degree = GENERATE (range (1, PolyFit::maxDegree + 1));
    CAPTURE (degree);

    // c (d) / W, the peak of a slot one window beyond the newest sample.
    const auto taps = slotTaps (degree, window, window);
    const double measured = peakFrequency (taps, 0.2 / window, 5.0 / window) * window;
    CHECK (PeakComp::shapes[(size_t) degree].cyclesPerWindow == Approx (measured).epsilon (0.005));
    CHECK (PeakComp::shapes[(size_t) degree].depth == 1.0);
}

TEST_CASE ("A moving average has no peak, so degree 0 is not cut", "[peakcomp]")
{
    const auto taps = slotTaps (0, window, window);
    CHECK (peakFrequency (taps, 0.0, 0.5) == 0.0);
    CHECK (PeakComp::shapes[0].depth == 0.0);

    const auto fit = fitOf (window);
    auto peak = peakCompAt (-12.0f, fit, 0);
    CHECK (peak.getCutDb() == 0.0);
}

TEST_CASE ("The cut lowers the peak of a slot by its own size", "[peakcomp]")
{
    const auto degree = GENERATE (range (1, PolyFit::maxDegree + 1));
    const auto windows = GENERATE (1.0, 3.0);
    CAPTURE (degree, windows);

    CHECK (peakDropDb (degree, windows * window, -6.0f) == Approx (-6.0).margin (0.2));
    CHECK (peakDropDb (degree, windows * window, -12.0f) == Approx (-12.0).margin (0.6));
}

TEST_CASE ("At 0 dB Peak comp is the input, bit for bit", "[peakcomp]")
{
    const auto fit = fitOf (window);
    auto peak = peakCompAt (0.0f, fit, 3);
    juce::Random random (99);

    const auto runMatches = [&] (int numSamples) {
        int different = 0;

        for (int i = 0; i < numSamples; ++i)
        {
            peak.advance (fit, 3, 3, 1.0);

            for (int ch = 0; ch < 2; ++ch)
            {
                const auto x = random.nextFloat() * 2.0f - 1.0f;

                if (! juce::exactlyEqual (peak.process (x, ch), x))
                    ++different;
            }
        }

        return different;
    };

    CHECK (runMatches (2000) == 0);

    // A cut and back: once the 20 ms ramp has ended, exact again.
    peak.setTarget (-12.0f);
    CHECK (runMatches (2000) > 0);
    peak.setTarget (0.0f);
    runMatches ((int) (PeakComp::smoothingSeconds * sampleRate));
    CHECK (runMatches (2000) == 0);
}

TEST_CASE ("The bell glides with a window change", "[peakcomp]")
{
    auto fit = fitOf (window);
    auto peak = peakCompAt (-12.0f, fit, 3);
    CHECK (peak.getFrequency() == Approx (1.442 / window));

    fit.setWindow (96);
    double previous = peak.getFrequency();
    double largestStep = 0.0;

    // Warm-up of 96 samples, then the 10 ms crossfade.
    for (int i = 0; i < 2000; ++i)
    {
        fit.push (0.0);
        peak.advance (fit, 3, 3, 1.0);
        largestStep = std::max (largestStep, std::abs (std::log (peak.getFrequency() / previous)));
        previous = peak.getFrequency();
    }

    CHECK (peak.getFrequency() == Approx (1.442 / 96));
    // log (5) in 15 updates of 32 samples, so no step above a tenth of that.
    CHECK (largestStep < 0.2);
    CHECK (largestStep > 0.0);
}

TEST_CASE ("The bell glides with a degree change", "[peakcomp]")
{
    const auto fit = fitOf (window);
    auto peak = peakCompAt (-12.0f, fit, 2);
    const int fade = 480;
    double previous = peak.getFrequency();
    double largestStep = 0.0, largestCutStep = 0.0, previousCut = peak.getCutDb();

    SECTION ("2 to 7")
    {
        for (int i = 1; i <= fade; ++i)
        {
            peak.advance (fit, 2, 7, (double) i / fade);
            largestStep = std::max (largestStep, std::abs (std::log (peak.getFrequency() / previous)));
            previous = peak.getFrequency();
        }

        CHECK (peak.getFrequency() == Approx (2.854 / window));
        CHECK (peak.getQ() == Approx (0.88));
        CHECK (largestStep < 0.2);
    }

    SECTION ("to 0, where the cut fades out")
    {
        for (int i = 1; i <= fade; ++i)
        {
            peak.advance (fit, 2, 0, (double) i / fade);
            largestCutStep = std::max (largestCutStep, std::abs (peak.getCutDb() - previousCut));
            previousCut = peak.getCutDb();
        }

        CHECK (peak.getCutDb() == 0.0);
        CHECK (largestCutStep < 0.1); // 12 dB over 480 samples, per sample
    }
}

TEST_CASE ("Peak comp stays bounded at the shortest windows", "[peakcomp]")
{
    const auto degree = GENERATE (range (1, PolyFit::maxDegree + 1));
    CAPTURE (degree);

    // The shortest window the processor allows for the degree.
    const auto fit = fitOf (degree + 2);
    auto peak = peakCompAt (-12.0f, fit, degree);
    CHECK (peak.getFrequency() <= PeakComp::maxFrequency);

    juce::Random random (5);
    float largest = 0.0f;

    for (int i = 0; i < 48000; ++i)
    {
        peak.advance (fit, degree, degree, 1.0);
        const auto y = peak.process (random.nextFloat() * 2.0f - 1.0f, 0);
        REQUIRE (std::isfinite (y));
        largest = std::max (largest, std::abs (y));
    }

    // A cut never lifts anything; the band-pass leaves at most the input.
    CHECK (largest < 2.0f);
}

TEST_CASE ("In the plugin, Peak comp turns down a slot beyond the window", "[peakcomp][processor]")
{
    constexpr int blockSize = 256;

    const auto rms = [] (float cutDb) {
        PluginProcessor plugin;
        setParam (plugin, "slot1PosMs", 2.0f); // one window
        setParam (plugin, "peakCompDb", cutDb);
        plugin.prepareToPlay (sampleRate, blockSize);

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        juce::Random random (8);
        double sum = 0.0;
        int count = 0;

        for (int b = 0; b < 200; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (ch, i, 0.05f * (random.nextFloat() * 2.0f - 1.0f));

            plugin.processBlock (buffer, midi);

            if (b >= 20)
                for (int i = 0; i < blockSize; ++i, ++count)
                    sum += juce::square ((double) buffer.getSample (0, i));
        }

        return 10.0 * std::log10 (sum / count);
    };

    // White noise: about 6 dB, as part of the slot's power is away from the peak.
    const auto drop = rms (-12.0f) - rms (0.0f);
    CHECK (drop < -4.0);
    CHECK (drop > -12.5);
}

TEST_CASE ("Peak comp does not allocate", "[peakcomp][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1PosMs", 2.0f);
    setParam (plugin, "peakCompDb", -9.0f);
    plugin.prepareToPlay (sampleRate, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    int allocations = 0;

    for (int b = 0; b < 30; ++b)
    {
        if (b == 10)
            setParam (plugin, "polyDegree", 7.0f);

        if (b == 15)
            setParam (plugin, "polyWindowMs", 0.5f);

        if (b == 20)
            setParam (plugin, "peakCompDb", 0.0f);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buffer.setSample (ch, i, 0.3f * std::sin ((float) (b * 512 + i) * 0.05f));

        const AllocationCounter counter;
        plugin.processBlock (buffer, midi);
        allocations += counter.count();
    }

    CHECK (allocations == 0);
}
