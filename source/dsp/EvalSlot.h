/*  Wave Rider — one evaluation slot: read the fit at a position, shape it
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "FitPair.h"
#include "ModSources.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>

/*  One evaluation slot: reads the fit at a position and scales the result.

    The slot holds the smoothed controls, which are shared by all channels.
    Call advance() once per sample, then read() once per channel.

    The position is a base plus modulation. In Free mode the base is in ms
    and 100 % depth is 25 ms; in Note mode the base is in cycles of the
    tracked note and 100 % depth is 2 cycles. The final position is not
    limited: the fit accepts any position and valueLimit bounds the result.

    The inject offset is its own base (or the position, with Link on) plus
    the same sources with their own depths, where 100 % is 20 ms in both
    modes. It is not limited here either; the processor limits it.

    Level modulation (LFO 2 and envelope 2) only turns the slot down, after
    the ceiling, like a VCA after Level. See levelModulation().

    Tame scales the fit's value by tameGain(), which turns
    the slot down as its base position (without modulation) moves outside
    the window, where the fit gains level. It acts before the ceiling.

    The Ceiling shapes the fit's value before valueLimit and the level:
    Hard clamps it to ±T, Log maps it to T asinh (x / T). T is the ceiling
    as a gain, scaled so that the top of the range is valueLimit itself;
    at the default (top, Hard) the ceiling and the limit are one clamp.
*/
class EvalSlot
{
public:
    static constexpr double positionSmoothingSeconds = 0.02;
    static constexpr double levelSmoothingSeconds = 0.02;
    static constexpr double switchFadeSeconds = 0.01;
    static constexpr double ceilingSmoothingSeconds = 0.02;

    /** What 100 % modulation depth means in each mode. */
    static constexpr double freeDepthMs = 25.0;
    static constexpr double noteDepthCycles = 2.0;

    /** What 100 % inject modulation depth means, in both modes. */
    static constexpr double injectDepthMs = 20.0;

    /** A slot value never leaves this range, so one extreme extrapolation
        cannot carry huge numbers further down the chain. */
    static constexpr double valueLimit = 16.0;

    /** The top of the Ceiling's range, where T equals valueLimit. */
    static constexpr float ceilingTopDb = 24.0f;

    /** The ceiling T for a Ceiling setting in dB: valueLimit at +24 dB,
        and 0.064 at -24 dB. */
    static double ceilingGain (float ceilingDb) noexcept
    {
        return valueLimit * std::pow (10.0, (double) (ceilingDb - ceilingTopDb) / 20.0);
    }

    /** At or below this level the slot is silent. */
    static constexpr float silentDb = -60.0f;

    /** The controls for one sample. */
    struct Frame
    {
        double positionSamples = 0.0; // relative to the newest input sample
        double injectSamples = 0.0; // where the value lands, relative to now; the processor limits it
        float gain = 0.0f; // level, on/off fade and polarity in one factor
        float levelMod = 1.0f; // the level modulation, 0 .. 1
        double ceiling = valueLimit; // T, as a gain
        double logAmount = 0.0; // 0 = Hard, 1 = Log
        double tameAmount = 0.0; // 0 = off, 1 = on
        double tame = 1.0; // Tame's gain; the caller sets it from tameGain()

        double basePositionSamples = 0.0; // the position without modulation, for Tame
    };

    /** Tame cuts this fraction of the fit's noise gain, in dB. Less
        than all of it, so part of the boost and its clipping stays. */
    static constexpr double tameStrength = 0.5;

    /** Width of Tame's soft start at the window edge, in windows. */
    static constexpr double tameKneeWindows = 0.25;

    void prepare (double sampleRate);

    /** The controls as they come from the parameters. */
    struct Targets
    {
        bool on = false;
        bool noteMode = false; // position in cycles of the tracked note instead of ms
        float positionMs = 0.0f;
        float positionCycles = -1.0f;
        float lfo1DepthPercent = 0.0f;
        float lfo2DepthPercent = 0.0f;
        float envDepthPercent = 0.0f;
        float env2DepthPercent = 0.0f;
        float injectMs = 0.0f;
        float injectLfo1DepthPercent = 0.0f;
        float injectLfo2DepthPercent = 0.0f;
        float injectEnvDepthPercent = 0.0f;
        float injectEnv2DepthPercent = 0.0f;
        bool injectLink = false; // inject offset follows the position
        float gainDb = 0.0f;
        bool invert = false;
        float levelLfo2DepthPercent = 0.0f;
        float levelEnv2DepthPercent = 0.0f;
        float ceilingDb = ceilingTopDb;
        bool logCeiling = false; // Ceiling Shape Log instead of Hard
        bool tame = false;
    };

    void setTargets (const Targets& targets) noexcept;

    /** Jumps to the targets, so playback does not open with a ramp. */
    void snapToTargets() noexcept;

    /** Advances the smoothers by one sample and applies the modulation. */
    Frame advance (const ModSources::Values& mod) noexcept;

    /** How far the modulation can move the read and the inject position,
        in samples, from the current (smoothed) settings rather than the
        sources' values: each LFO adds ± its depth, each envelope its depth
        times 0 .. 1. With Link the inject reach starts from the position's.
        The inject reach is not limited here. For the scope's time axis, so
        it does not move with the modulation. */
    struct Reach
    {
        double low = 0.0, high = 0.0;
    };

    struct Reaches
    {
        Reach position, inject;
    };

    Reaches getReach (double periodSamples) const noexcept;

    /** The unscaled, unlimited value of the fit for this frame, crossfading
        between two degrees (degreeMix 0 = degreeFrom, 1 = degreeTo). May be
        non-finite if the fit is; the caller checks. */
    static double read (const FitPair& fit, const Frame& frame, int degreeFrom, int degreeTo, double degreeMix) noexcept
    {
        const double to = fit.evaluate (frame.positionSamples, degreeTo);

        if (degreeMix >= 1.0 || degreeFrom == degreeTo)
            return to;

        const double from = fit.evaluate (frame.positionSamples, degreeFrom);
        return from + degreeMix * (to - from);
    }

    /** How far a position lies outside a window of `windowSamples`, in
        samples: 0 inside, from 0 (newest) back to -(W - 1) (oldest). */
    static double distanceOutside (double positionSamples, double windowSamples) noexcept
    {
        if (positionSamples > 0.0)
            return positionSamples;

        const double oldest = -(windowSamples - 1.0);
        return positionSamples < oldest ? oldest - positionSamples : 0.0;
    }

    /** The gain of Tame for one fit and degree at a position. x is
        the distance outside the window in windows, softened by the knee to
        sqrt (x² + knee²) - knee, so the cut starts with zero slope. The cut
        is `strength` times the noise law in dB:
        g = (N (0) / N (x W))^(strength / 2), with N the fit's noise power
        gain (PolyFit::noisePower). The law is symmetric around the window
        centre, so it is read on the future side for both sides. Exactly 1
        inside the window; never above 1. Strength 1 with no knee is the full
        law, where white noise is as loud at any position as at 0. */
    static double tameCurve (const RefreshingFit& fit,
        double positionSamples,
        int degree,
        double strength = tameStrength,
        double knee = tameKneeWindows) noexcept
    {
        const double window = fit.getWindowSamples();
        const double x = distanceOutside (positionSamples, window) / window;

        if (! (x > 0.0))
            return 1.0;

        const double softened = knee > 0.0 ? std::sqrt (x * x + knee * knee) - knee : x;
        const double ratio = fit.noisePower (0.0, degree) / fit.noisePower (softened * window, degree);

        // Not finite only for a non-finite position; silence is the safe answer.
        if (! std::isfinite (ratio))
            return 0.0;

        return std::pow (juce::jlimit (0.0, 1.0, ratio), 0.5 * strength);
    }

    /** The gain of Tame for this frame: tameCurve() at the base
        position, so the modulation still swings the level. During a window
        change the gains of the two fits are crossfaded, and during a degree
        change the gains of the two degrees. The frame's amount fades it in:
        exactly 1 while Tame is off. */
    static double tameGain (const FitPair& fit, const Frame& frame, int degreeFrom, int degreeTo, double degreeMix) noexcept
    {
        if (frame.tameAmount <= 0.0)
            return 1.0;

        const auto gainFor = [&fit, &frame] (int degree) {
            return fit.crossfaded ([&frame, degree] (const RefreshingFit& f) { return tameCurve (f, frame.basePositionSamples, degree); });
        };

        double gain = gainFor (degreeTo);

        if (degreeMix < 1.0 && degreeFrom != degreeTo)
        {
            const double from = gainFor (degreeFrom);
            gain = from + degreeMix * (gain - from);
        }

        return 1.0 + frame.tameAmount * (gain - 1.0);
    }

    /** The gain of the level modulation, 0 .. 1, for depths of -1 .. +1.

        LFO: 1 - |d| (1 - sign (d) lfo) / 2. At +100 % the slot follows the
        LFO from silence (at -1) to full level (at +1); a negative depth
        flips the phase, so two slots at ±100 % sum to a constant level.

        Envelope: with d > 0 the envelope opens the slot, 1 - d (1 - env);
        with d < 0 it ducks it, 1 - |d| env.

        The two multiply. Both depths at 0 give exactly 1. */
    static float levelModulation (double lfoDepth, double envDepth, float lfo, float env) noexcept
    {
        double gain = 1.0;

        if (! juce::exactlyEqual (lfoDepth, 0.0))
            gain *= 1.0 - std::abs (lfoDepth) * (1.0 - (lfoDepth > 0.0 ? 1.0 : -1.0) * (double) lfo) * 0.5;

        if (envDepth > 0.0)
            gain *= 1.0 - envDepth * (1.0 - (double) env);
        else if (envDepth < 0.0)
            gain *= 1.0 + envDepth * (double) env;

        return (float) juce::jlimit (0.0, 1.0, gain);
    }

    /** The ceiling's two shapes, for a finite value and T > 0. */
    static double hardCeiling (double value, double ceiling) noexcept
    {
        return juce::jlimit (-ceiling, ceiling, value);
    }

    static double logCeiling (double value, double ceiling) noexcept
    {
        return ceiling * std::asinh (value / ceiling);
    }

    /** Applies Tame and the ceiling to a finite value from read(),
        limits it and applies the frame's gain and level modulation. */
    static float scale (double value, const Frame& frame) noexcept
    {
        // Exact while Tame is off: tame is then 1.
        const double tamed = value * frame.tame;
        auto shaped = hardCeiling (tamed, frame.ceiling);

        // Only while Log is on or fading, so that Hard is exactly the clamp.
        if (frame.logAmount > 0.0)
            shaped += frame.logAmount * (logCeiling (tamed, frame.ceiling) - shaped);

        // Exact while the level modulation is off: levelMod is then 1.
        return (float) juce::jlimit (-valueLimit, valueLimit, shaped) * frame.gain * frame.levelMod;
    }

private:
    double samplesPerMs = 48.0;

    juce::SmoothedValue<double> position; // samples, the Free base
    juce::SmoothedValue<double> cycles; // the Note base
    juce::SmoothedValue<double> noteAmount; // 0 = Free, 1 = Note
    std::array<juce::SmoothedValue<double>, ModSources::numLfos> lfoDepth; // -1 .. +1
    std::array<juce::SmoothedValue<double>, ModSources::numEnvelopes> envDepth; // -1 .. +1
    juce::SmoothedValue<double> inject; // samples, the unlinked offset
    std::array<juce::SmoothedValue<double>, ModSources::numLfos> injectLfoDepth; // -1 .. +1
    std::array<juce::SmoothedValue<double>, ModSources::numEnvelopes> injectEnvDepth; // -1 .. +1
    juce::SmoothedValue<double> levelLfoDepth; // -1 .. +1, LFO 2
    juce::SmoothedValue<double> levelEnvDepth; // -1 .. +1, envelope 2
    juce::SmoothedValue<double> linkAmount; // 0 = own offset, 1 = follows the position
    juce::SmoothedValue<float> level; // linear
    juce::SmoothedValue<float> onAmount; // 0 .. 1
    juce::SmoothedValue<float> polarity; // +1 .. -1, passes through zero
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> ceiling; // T; a straight line in dB
    juce::SmoothedValue<double> logAmount; // 0 = Hard, 1 = Log
    juce::SmoothedValue<double> tameAmount; // 0 = off, 1 = on
};
