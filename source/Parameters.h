/*  Wave Rider — parameter IDs and the APVTS layout
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/*  Parameter IDs and the APVTS layout.

    docs/parameters.md is the contract for everything in here: IDs, ranges,
    defaults and the order of every choice list. Change the doc first.
*/
namespace params
{
    inline constexpr int numSlots = 4;
    inline constexpr int versionHint = 1;

    namespace id
    {
        // Input and fit
        inline constexpr auto inputGainDb = "inputGainDb";
        inline constexpr auto preFilterHz = "preFilterHz";
        inline constexpr auto polyDegree = "polyDegree";
        inline constexpr auto polyWindowMs = "polyWindowMs";
        inline constexpr auto lookback = "lookback";

        // Modulation sources
        inline constexpr auto glideMs = "glideMs";
        inline constexpr auto lfo1RateHz = "lfo1RateHz";
        inline constexpr auto lfo1Sync = "lfo1Sync";
        inline constexpr auto lfo1Division = "lfo1Division";
        inline constexpr auto lfo1Shape = "lfo1Shape";
        inline constexpr auto lfo1Phase = "lfo1Phase";
        inline constexpr auto lfo1Restart = "lfo1Restart";
        inline constexpr auto lfo2RateHz = "lfo2RateHz";
        inline constexpr auto lfo2Sync = "lfo2Sync";
        inline constexpr auto lfo2Division = "lfo2Division";
        inline constexpr auto lfo2Shape = "lfo2Shape";
        inline constexpr auto lfo2Phase = "lfo2Phase";
        inline constexpr auto lfo2Restart = "lfo2Restart";
        inline constexpr auto envAttackMs = "envAttackMs";
        inline constexpr auto envDecayMs = "envDecayMs";
        inline constexpr auto envSustain = "envSustain";
        inline constexpr auto envReleaseMs = "envReleaseMs";
        inline constexpr auto envCurve = "envCurve";
        inline constexpr auto env2AttackMs = "env2AttackMs";
        inline constexpr auto env2DecayMs = "env2DecayMs";
        inline constexpr auto env2Sustain = "env2Sustain";
        inline constexpr auto env2ReleaseMs = "env2ReleaseMs";
        inline constexpr auto env2Curve = "env2Curve";

        // Tone and output
        inline constexpr auto peakCompDb = "peakCompDb";
        inline constexpr auto evalDriveDb = "evalDriveDb";
        inline constexpr auto evalGritType = "evalGritType";
        inline constexpr auto evalGrit = "evalGrit";
        inline constexpr auto wetMode = "wetMode";
        inline constexpr auto mix = "mix";
        inline constexpr auto totalDriveDb = "totalDriveDb";
        inline constexpr auto totalGritType = "totalGritType";
        inline constexpr auto totalGrit = "totalGrit";
        inline constexpr auto hardClipOn = "hardClipOn";
        inline constexpr auto hardClipDb = "hardClipDb";
        inline constexpr auto outputGainDb = "outputGainDb";
        inline constexpr auto bypass = "bypass";
    }

    // Suffixes of the per-slot IDs; combine with slotId().
    namespace slot
    {
        inline constexpr auto on = "On";
        inline constexpr auto mode = "Mode";
        inline constexpr auto posMs = "PosMs";
        inline constexpr auto posCycles = "PosCycles";
        inline constexpr auto injectLink = "InjectLink";
        inline constexpr auto injectMs = "InjectMs";
        inline constexpr auto gainDb = "GainDb";
        inline constexpr auto invert = "Invert";
        inline constexpr auto ceilingDb = "CeilingDb";
        inline constexpr auto ceilingShape = "CeilingShape";
        inline constexpr auto lfo1Depth = "Lfo1Depth";
        inline constexpr auto lfo2Depth = "Lfo2Depth";
        inline constexpr auto envDepth = "EnvDepth";
        inline constexpr auto env2Depth = "Env2Depth";
        inline constexpr auto injectLfo1Depth = "InjectLfo1Depth";
        inline constexpr auto injectLfo2Depth = "InjectLfo2Depth";
        inline constexpr auto injectEnvDepth = "InjectEnvDepth";
        inline constexpr auto injectEnv2Depth = "InjectEnv2Depth";
        inline constexpr auto levelLfo2Depth = "LevelLfo2Depth";
        inline constexpr auto levelEnv2Depth = "LevelEnv2Depth";
        inline constexpr auto levelComp = "LevelComp";
    }

    /** Builds a slot parameter ID. `slot` is 1-based: slotId (1, slot::posMs) == "slot1PosMs". */
    juce::String slotId (int slot, juce::StringRef suffix);

    // Choice lists. Entries are only ever appended; the index is what gets saved.
    juce::StringArray lookbackChoices();
    juce::StringArray lfoDivisionChoices();
    juce::StringArray lfoShapeChoices();
    juce::StringArray lfoRestartChoices();
    juce::StringArray slotModeChoices();
    juce::StringArray ceilingShapeChoices();
    juce::StringArray gritTypeChoices();
    juce::StringArray wetModeChoices();

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
