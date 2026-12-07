/*  Wave Rider — one evaluation slot: read the fit at a position, shape it
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "EvalSlot.h"

void EvalSlot::prepare (double sampleRate)
{
    samplesPerMs = sampleRate / 1000.0;

    position.reset (sampleRate, positionSmoothingSeconds);
    cycles.reset (sampleRate, positionSmoothingSeconds);
    noteAmount.reset (sampleRate, positionSmoothingSeconds);

    for (auto* depths : { &lfoDepth, &injectLfoDepth })
        for (auto& depth : *depths)
            depth.reset (sampleRate, positionSmoothingSeconds);

    for (auto* depths : { &envDepth, &injectEnvDepth })
        for (auto& depth : *depths)
            depth.reset (sampleRate, positionSmoothingSeconds);

    inject.reset (sampleRate, positionSmoothingSeconds);
    levelLfoDepth.reset (sampleRate, levelSmoothingSeconds);
    levelEnvDepth.reset (sampleRate, levelSmoothingSeconds);

    linkAmount.reset (sampleRate, positionSmoothingSeconds);
    level.reset (sampleRate, levelSmoothingSeconds);
    onAmount.reset (sampleRate, switchFadeSeconds);
    polarity.reset (sampleRate, switchFadeSeconds);
    ceiling.reset (sampleRate, ceilingSmoothingSeconds);
    logAmount.reset (sampleRate, switchFadeSeconds);
    tameAmount.reset (sampleRate, switchFadeSeconds);
}

void EvalSlot::setTargets (const Targets& t) noexcept
{
    position.setTargetValue ((double) t.positionMs * samplesPerMs);
    cycles.setTargetValue ((double) t.positionCycles);
    noteAmount.setTargetValue (t.noteMode ? 1.0 : 0.0);
    lfoDepth[0].setTargetValue ((double) t.lfo1DepthPercent / 100.0);
    lfoDepth[1].setTargetValue ((double) t.lfo2DepthPercent / 100.0);
    envDepth[0].setTargetValue ((double) t.envDepthPercent / 100.0);
    envDepth[1].setTargetValue ((double) t.env2DepthPercent / 100.0);
    inject.setTargetValue ((double) t.injectMs * samplesPerMs);
    injectLfoDepth[0].setTargetValue ((double) t.injectLfo1DepthPercent / 100.0);
    injectLfoDepth[1].setTargetValue ((double) t.injectLfo2DepthPercent / 100.0);
    injectEnvDepth[0].setTargetValue ((double) t.injectEnvDepthPercent / 100.0);
    injectEnvDepth[1].setTargetValue ((double) t.injectEnv2DepthPercent / 100.0);
    levelLfoDepth.setTargetValue ((double) t.levelLfo2DepthPercent / 100.0);
    levelEnvDepth.setTargetValue ((double) t.levelEnv2DepthPercent / 100.0);
    linkAmount.setTargetValue (t.injectLink ? 1.0 : 0.0);
    level.setTargetValue (t.gainDb <= silentDb ? 0.0f : juce::Decibels::decibelsToGain (t.gainDb));
    onAmount.setTargetValue (t.on ? 1.0f : 0.0f);
    polarity.setTargetValue (t.invert ? -1.0f : 1.0f);
    ceiling.setTargetValue (ceilingGain (t.ceilingDb));
    logAmount.setTargetValue (t.logCeiling ? 1.0 : 0.0);
    tameAmount.setTargetValue (t.tame ? 1.0 : 0.0);
}

void EvalSlot::snapToTargets() noexcept
{
    position.setCurrentAndTargetValue (position.getTargetValue());
    cycles.setCurrentAndTargetValue (cycles.getTargetValue());
    noteAmount.setCurrentAndTargetValue (noteAmount.getTargetValue());

    for (auto* depths : { &lfoDepth, &injectLfoDepth })
        for (auto& depth : *depths)
            depth.setCurrentAndTargetValue (depth.getTargetValue());

    for (auto* depths : { &envDepth, &injectEnvDepth })
        for (auto& depth : *depths)
            depth.setCurrentAndTargetValue (depth.getTargetValue());

    inject.setCurrentAndTargetValue (inject.getTargetValue());
    levelLfoDepth.setCurrentAndTargetValue (levelLfoDepth.getTargetValue());
    levelEnvDepth.setCurrentAndTargetValue (levelEnvDepth.getTargetValue());

    linkAmount.setCurrentAndTargetValue (linkAmount.getTargetValue());
    level.setCurrentAndTargetValue (level.getTargetValue());
    onAmount.setCurrentAndTargetValue (onAmount.getTargetValue());
    polarity.setCurrentAndTargetValue (polarity.getTargetValue());
    ceiling.setCurrentAndTargetValue (ceiling.getTargetValue());
    logAmount.setCurrentAndTargetValue (logAmount.getTargetValue());
    tameAmount.setCurrentAndTargetValue (tameAmount.getTargetValue());
}

EvalSlot::Frame EvalSlot::advance (const ModSources::Values& mod) noexcept
{
    // The sum of source x depth, as a fraction of the mode's full range.
    double modulation = envDepth[0].getNextValue() * (double) mod.env[0];
    modulation += envDepth[1].getNextValue() * (double) mod.env[1];

    for (size_t n = 0; n < lfoDepth.size(); ++n)
        modulation += lfoDepth[n].getNextValue() * (double) mod.lfo[n];

    const double freeBase = position.getNextValue();
    const double noteBase = cycles.getNextValue();
    const double note = noteAmount.getNextValue();

    // The position for a modulation amount. With all depths at zero the Free
    // position is the base to the last bit. A mode change glides from one
    // position to the other.
    const auto positionFor = [&] (double amount) {
        const double freePosition = freeBase + amount * (freeDepthMs * samplesPerMs);
        const double notePosition = (noteBase + amount * noteDepthCycles) * mod.periodSamples;

        return note <= 0.0 ? freePosition
                           : (note >= 1.0 ? notePosition
                                          : freePosition + note * (notePosition - freePosition));
    };

    Frame frame;
    frame.positionSamples = positionFor (modulation);

    // Tame follows the base, so the modulation still swings the level.
    frame.basePositionSamples = positionFor (0.0);

    // Link glides between the slot's own offset and its position.
    const double own = inject.getNextValue();
    const double link = linkAmount.getNextValue();
    const double linkedBase = link <= 0.0 ? own : own + link * (frame.positionSamples - own);

    // The inject modulation, as a fraction of injectDepthMs, in both modes.
    double injectModulation = injectEnvDepth[0].getNextValue() * (double) mod.env[0];
    injectModulation += injectEnvDepth[1].getNextValue() * (double) mod.env[1];

    for (size_t n = 0; n < injectLfoDepth.size(); ++n)
        injectModulation += injectLfoDepth[n].getNextValue() * (double) mod.lfo[n];

    // With all inject depths at zero the offset is the base to the last bit.
    frame.injectSamples = linkedBase + injectModulation * (injectDepthMs * samplesPerMs);

    frame.gain = level.getNextValue() * onAmount.getNextValue() * polarity.getNextValue();
    frame.levelMod = levelModulation (levelLfoDepth.getNextValue(), levelEnvDepth.getNextValue(), mod.lfo[1], mod.env[1]);
    frame.ceiling = ceiling.getNextValue();
    frame.logAmount = logAmount.getNextValue();
    frame.tameAmount = tameAmount.getNextValue();
    return frame;
}

EvalSlot::Reaches EvalSlot::getReach (double periodSamples) const noexcept
{
    // base ± the LFO depths, plus each envelope's depth on one side; all
    // times the unit of 100 % depth.
    const auto around = [] (double base, double unit, const auto& lfoDepths, const auto& envDepths) {
        double lfo = 0.0;

        for (const auto& depth : lfoDepths)
            lfo += std::abs (depth.getCurrentValue());

        Reach reach { base - lfo * unit, base + lfo * unit };

        for (const auto& depth : envDepths)
        {
            const double env = depth.getCurrentValue() * unit;
            (env < 0.0 ? reach.low : reach.high) += env;
        }

        return reach;
    };

    const auto blend = [] (Reach a, Reach b, double amount) {
        return Reach { a.low + amount * (b.low - a.low), a.high + amount * (b.high - a.high) };
    };

    const auto freeReach = around (position.getCurrentValue(), freeDepthMs * samplesPerMs, lfoDepth, envDepth);
    const auto note = around (cycles.getCurrentValue() * periodSamples, noteDepthCycles * periodSamples, lfoDepth, envDepth);

    Reaches reaches;
    reaches.position = blend (freeReach, note, noteAmount.getCurrentValue());

    const double own = inject.getCurrentValue();
    const auto base = blend ({ own, own }, reaches.position, linkAmount.getCurrentValue());
    const auto modulation = around (0.0, injectDepthMs * samplesPerMs, injectLfoDepth, injectEnvDepth);
    reaches.inject = { base.low + modulation.low, base.high + modulation.high };
    return reaches;
}
