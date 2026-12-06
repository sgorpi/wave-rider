/*  Wave Rider — the shapers: drive, grit, tanh and level compensation
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "Shaper.h"

#include <cmath>

namespace grit
{
    float biasOffset (float amount) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, amount);
    }

    float biasCurve (float amount) noexcept
    {
        return std::sqrt (juce::jlimit (0.0f, 1.0f, amount));
    }

    float foldbackRatio (float amount) noexcept
    {
        if (amount <= 0.0f)
            return 0.0f;

        // Even steps in the ratio; the onset term takes the threshold in
        // from infinity, so the first step of the knob does not fold a
        // signal above full scale at once.
        const auto a = juce::jmin (amount, 1.0f);
        const auto onset = 1.0f - std::exp (-a / foldbackOnsetAmount);
        return (1.0f + (foldbackMaxRatio - 1.0f) * a) * onset;
    }

    float foldbackThreshold (float amount) noexcept
    {
        const auto ratio = foldbackRatio (amount);
        return ratio > 0.0f ? 1.0f / ratio : std::numeric_limits<float>::infinity();
    }

    float crushBits (float amount) noexcept
    {
        return 16.0f - 14.0f * juce::jlimit (0.0f, 1.0f, amount);
    }

    float crushStep (float amount) noexcept
    {
        return std::exp2 (1.0f - crushBits (amount));
    }

    float bias (float x, float amount) noexcept
    {
        return amount > 0.0f ? x + biasOffset (amount) : x;
    }

    float fold (float x, float threshold) noexcept
    {
        // Inside the threshold nothing happens; this also keeps a huge
        // threshold from swallowing x in the arithmetic below.
        if (! (std::abs (x) > threshold))
            return x;

        // A triangle wave of period 4 T through (0, 0) with peaks at ±T.
        const auto t = (x + threshold) / (4.0f * threshold);
        const auto phase = t - std::floor (t);
        return threshold * (1.0f - std::abs (4.0f * phase - 2.0f));
    }

    float foldback (float x, float amount) noexcept
    {
        return amount > 0.0f ? fold (x, foldbackThreshold (amount)) : x;
    }

    float bitCrush (float x, float amount) noexcept
    {
        if (amount <= 0.0f)
            return x;

        // Mid-tread, so silence stays silent.
        const auto step = crushStep (amount);
        return std::round (x / step) * step;
    }
}

//==============================================================================
void Shaper::prepare (double sampleRate)
{
    drive.reset (sampleRate, smoothingSeconds);
    amount.reset (sampleRate, smoothingSeconds);
    typeFadeSamples = juce::jmax (1, juce::roundToInt (typeFadeSeconds * sampleRate));
    blockerPole = (float) std::exp (-juce::MathConstants<double>::twoPi * dcBlockerHz / sampleRate);
    reset();
}

void Shaper::setTargets (float driveDb, int type, float gritPercent) noexcept
{
    drive.setTargetValue (juce::Decibels::decibelsToGain (juce::jmax (0.0f, driveDb)));
    amount.setTargetValue (juce::jlimit (0.0f, 1.0f, gritPercent / 100.0f));
    typeTarget = juce::jlimit (0, grit::numTypes - 1, type);
}

void Shaper::snapToTargets() noexcept
{
    drive.setCurrentAndTargetValue (drive.getTargetValue());
    amount.setCurrentAndTargetValue (amount.getTargetValue());
    typeFrom = typeTo = typeTarget;
    typeFadeRemaining = 0;
    reset();
}

void Shaper::reset() noexcept
{
    blockers = {};
}

Shaper::Frame Shaper::advance() noexcept
{
    if (typeFadeRemaining == 0 && typeTarget != typeTo)
    {
        typeFrom = typeTo;
        typeTo = typeTarget;
        typeFadeRemaining = typeFadeSamples;
    }

    Frame frame;
    frame.drive = juce::jmax (1.0f, drive.getNextValue());
    frame.softness = (frame.drive - 1.0f) / frame.drive;
    frame.amount = amount.getNextValue();

    if (typeFrom == grit::foldbackType || typeTo == grit::foldbackType)
        frame.foldThreshold = frame.drive * grit::foldbackThreshold (frame.amount);

    frame.types = { typeFrom, typeTo };
    frame.typeMix = 1.0f - (float) typeFadeRemaining / (float) typeFadeSamples;

    if (typeFadeRemaining > 0)
        --typeFadeRemaining;

    // A blocker that is not in use starts from rest when it is next needed.
    if (typeFrom != grit::biasType && typeTo != grit::biasType)
        reset();

    for (size_t n = 0; n < frame.types.size(); ++n)
    {
        const auto type = frame.types[n];
        const auto silence = grit::functions[(size_t) type](0.0f, frame.amount);

        // The grit stage's output for a full-scale input.
        auto peak = frame.drive;

        if (type == grit::foldbackType)
            peak = juce::jmin (peak, frame.foldThreshold);

        frame.silence[n] = curve (silence, frame.softness);
        frame.makeup[n] = 1.0f / curve (peak, frame.softness);
    }

    if (typeFrom == grit::biasType || typeTo == grit::biasType)
    {
        frame.biasSoftness = frame.softness + (1.0f - frame.softness) * grit::biasCurve (frame.amount);
        frame.biasSilence = curve (grit::bias (0.0f, frame.amount), frame.biasSoftness);
        frame.biasMakeup = 1.0f / curve (frame.drive, frame.biasSoftness);
    }

    return frame;
}

float Shaper::processType (int type, int index, float x, const Frame& frame, int channel) noexcept
{
    const auto driven = x * frame.drive;

    if (type == grit::biasType)
    {
        // The plain curve, and the biased signal on Bias's own curve; only
        // the difference passes the DC blocker.
        const auto plain = curve (driven, frame.softness) * frame.makeup[(size_t) index];
        const auto biased = (curve (grit::bias (driven, frame.amount), frame.biasSoftness) - frame.biasSilence) * frame.biasMakeup;

        // Without any curve, an offset added and taken away again changes
        // nothing; leaving it out keeps the shaper exact.
        const auto added = frame.biasSoftness > 0.0f ? biased - plain : 0.0f;

        auto& blocker = blockers[(size_t) channel];
        const auto blocked = added - blocker.lastIn + blockerPole * blocker.lastOut;
        blocker.lastIn = added;
        blocker.lastOut = blocked;

        return plain + blocked;
    }

    const auto gritted = type == grit::foldbackType ? grit::fold (driven, frame.foldThreshold)
                                                    : grit::functions[(size_t) type](driven, frame.amount);
    const auto y = curve (gritted, frame.softness) - frame.silence[(size_t) index];
    return y * frame.makeup[(size_t) index];
}

float Shaper::process (float x, const Frame& frame, int channel) noexcept
{
    const auto to = processType (frame.types[1], 1, x, frame, channel);

    if (frame.typeMix >= 1.0f || frame.types[0] == frame.types[1])
        return to;

    const auto from = processType (frame.types[0], 0, x, frame, channel);
    return from + frame.typeMix * (to - from);
}
