/*  Wave Rider — clicks from fast pre-filter sweeps
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <PluginProcessor.h>
#include <catch2/catch_test_macros.hpp>
#include <juce_dsp/juce_dsp.h>

#include <iostream>

// A host that automates preFilterHz sends one value per block. With a low
// sine chord as input, everything above 5 kHz in the output is an artifact.
// A slot beyond the window shows it best: there a high-degree fit boosts
// high frequencies by tens of dB (architecture.md, "Pre-filter").

namespace
{
    constexpr double sampleRate = 48000.0;

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    /** A triangle in log frequency between hi and lo, `perSecond` times a second. */
    double sweepBetween (double t, double perSecond, double hi, double lo)
    {
        const double phase = std::fmod (t * perSecond, 1.0);
        const double tri = phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0;
        return hi * std::pow (lo / hi, tri);
    }

    struct Sweep
    {
        const char* name;
        double (*hz) (double seconds); // the knob, as the host sends it
    };

    const Sweep fixed1k { "1 kHz", [] (double) { return 1000.0; } };
    const Sweep fixed20k { "20 kHz", [] (double) { return 20000.0; } };

    // 20 kHz down to 200 Hz and back, in two seconds and four times a second.
    const Sweep slow { "slow", [] (double t) { return sweepBetween (t, 0.5, 20000.0, 200.0); } };
    const Sweep twist { "twist", [] (double t) { return sweepBetween (t, 4.0, 20000.0, 200.0); } };

    // Between 300 Hz and 5 kHz every 50 ms.
    const Sweep jumps { "jumps", [] (double t) { return std::fmod (t, 0.1) < 0.05 ? 300.0 : 5000.0; } };

    /** The loudest 32-sample frame above 5 kHz, in dB relative to the
        output's RMS, over two seconds after a settling second. */
    double worstClickDb (const Sweep& sweep, int blockSize, float positionMs, int degree)
    {
        PluginProcessor plugin;
        setParam (plugin, "slot1PosMs", positionMs);
        setParam (plugin, "polyDegree", (float) degree);
        plugin.prepareToPlay (sampleRate, blockSize);

        std::array<juce::dsp::StateVariableTPTFilter<float>, 2> detector;

        for (auto& d : detector)
        {
            d.prepare ({ sampleRate, 1, 1 });
            d.setType (juce::dsp::StateVariableTPTFilterType::highpass);
            d.setCutoffFrequency (5000.0f);
        }

        const int total = (int) (3.0 * sampleRate);
        const int settle = (int) sampleRate;
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        double frameEnergy = 0.0, worstFrame = 0.0, sum = 0.0;
        int frameCount = 0, counted = 0;

        for (int start = 0; start < total; start += blockSize)
        {
            setParam (plugin, "preFilterHz", (float) sweep.hz (start / sampleRate));

            for (int i = 0; i < blockSize; ++i)
            {
                // Quiet, so that no slot reaches its value limit.
                const double t = (start + i) / sampleRate;
                const auto x = (float) (0.01 * (std::sin (juce::MathConstants<double>::twoPi * 110.0 * t)
                                                   + std::sin (juce::MathConstants<double>::twoPi * 165.0 * t)
                                                   + std::sin (juce::MathConstants<double>::twoPi * 220.0 * t)));
                buffer.setSample (0, i, x);
                buffer.setSample (1, i, x);
            }

            plugin.processBlock (buffer, midi);

            for (int i = 0; i < blockSize; ++i)
            {
                const auto y = buffer.getSample (0, i);
                const auto hf = detector[1].processSample (0, detector[0].processSample (0, y));

                if (start + i < settle)
                    continue;

                sum += (double) y * y;
                ++counted;
                frameEnergy += (double) hf * hf;

                if (++frameCount == 32)
                {
                    worstFrame = std::max (worstFrame, frameEnergy / 32.0);
                    frameEnergy = 0.0;
                    frameCount = 0;
                }
            }
        }

        return 10.0 * std::log10 (std::max (worstFrame, 1.0e-30) / (sum / counted));
    }
}

TEST_CASE ("Sweeping the pre-filter does not click in a slot beyond the window", "[prefilter][processor]")
{
    // Measured: about -107 dB at degree 3, and -73 .. -77 dB at degree 8 one
    // millisecond ahead, the same as with the cutoff fixed. With coefficient
    // updates every 32 samples and a linear ramp, degree 8 measured -22 .. -29 dB.
    for (const auto* sweep : { &slow, &twist, &jumps })
    {
        for (const auto blockSize : { 32, 512 })
        {
            INFO (sweep->name << ", block size " << blockSize);
            CHECK (worstClickDb (*sweep, blockSize, 2.0f, 3) < -85.0);
            CHECK (worstClickDb (*sweep, blockSize, 1.0f, 8) < -65.0);
        }
    }

    // Large blocks: the cutoff then glides to each new value and stops.
    INFO ("slow, block size 2048");
    CHECK (worstClickDb (slow, 2048, 2.0f, 3) < -85.0);
    CHECK (worstClickDb (slow, 2048, 1.0f, 8) < -65.0);
}

TEST_CASE ("Pre-filter sweep clicks, per block size and position", "[.prefiltersweep]")
{
    for (const auto degree : { 1, 3, 8 })
    {
        for (const auto positionMs : { 0.0f, 1.0f, 2.0f })
        {
            std::cout << "degree " << degree << ", p " << positionMs << " ms:";

            for (const auto* sweep : { &fixed20k, &fixed1k, &slow, &twist, &jumps })
                for (const auto blockSize : { 32, 512, 2048 })
                    std::cout << "  " << sweep->name << "/" << blockSize << " "
                              << juce::String (worstClickDb (*sweep, blockSize, positionMs, degree), 1);

            std::cout << " dB\n";
        }
    }
}
