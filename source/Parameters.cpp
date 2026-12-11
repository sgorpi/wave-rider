/*  Wave Rider — parameter IDs and the APVTS layout
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "Parameters.h"

namespace params
{
    namespace
    {
        using Range = juce::NormalisableRange<float>;
        using Group = juce::AudioProcessorParameterGroup;

        Range linearRange (float lo, float hi)
        {
            return { lo, hi };
        }

        // Equal knob travel per octave.
        Range logRange (float lo, float hi)
        {
            return {
                lo,
                hi,
                [] (float s, float e, float n) { return juce::jlimit (s, e, s * std::pow (e / s, n)); },
                // Clamped first: a typed value below the range must not reach the log.
                [] (float s, float e, float v) { return std::log (juce::jlimit (s, e, v) / s) / std::log (e / s); },
                [] (float s, float e, float v) { return juce::jlimit (s, e, v); }
            };
        }

        // "Sym. skew" in parameters.md: zero sits where it would on a linear
        // knob, and each side follows a square law so that small values around
        // zero get most of the travel. Works for ranges that are not centred
        // on zero (slotNInjectMs is -20 .. +50).
        Range symRange (float lo, float hi)
        {
            jassert (lo < 0.0f && hi > 0.0f);

            return {
                lo,
                hi,
                [] (float s, float e, float n) {
                    const auto zero = -s / (e - s);

                    if (n < zero)
                    {
                        const auto t = (zero - n) / zero;
                        return juce::jlimit (s, e, s * t * t);
                    }

                    const auto t = (n - zero) / (1.0f - zero);
                    return juce::jlimit (s, e, e * t * t);
                },
                [] (float s, float e, float v) {
                    const auto zero = -s / (e - s);

                    if (v < 0.0f)
                        return zero - zero * std::sqrt (v / s);

                    return zero + (1.0f - zero) * std::sqrt (v / e);
                },
                [] (float s, float e, float v) { return juce::jlimit (s, e, v); }
            };
        }

        juce::ParameterID pid (const juce::String& paramId)
        {
            return { paramId, versionHint };
        }

        // Typed text, from the editor or the host: a number, then optionally
        // the unit. A decimal comma counts as a point. "-inf" and "inf" give
        // the ends of the range. With `kilo`, a "k" after the number
        // multiplies by 1000 ("1.5k", "1.5 kHz").
        float valueFromText (const juce::String& text, bool kilo)
        {
            auto t = text.trim().replaceCharacter (',', '.');

            if (t.startsWithChar ('+'))
                t = t.substring (1).trimStart();

            if (t.startsWithIgnoreCase ("-inf"))
                return -std::numeric_limits<float>::infinity();

            if (t.startsWithIgnoreCase ("inf"))
                return std::numeric_limits<float>::infinity();

            const auto number = t.initialSectionContainingOnly ("-0123456789.");
            const auto value = number.getFloatValue();
            const auto rest = t.substring (number.length()).trimStart();

            return kilo && rest.startsWithIgnoreCase ("k") ? value * 1000.0f : value;
        }

        std::unique_ptr<juce::AudioParameterFloat> makeFloat (const juce::String& paramId,
            const juce::String& name,
            Range range,
            float defaultValue,
            const juce::String& unit,
            int decimals = 3)
        {
            const auto kilo = unit == "Hz";

            return std::make_unique<juce::AudioParameterFloat> (
                pid (paramId),
                name,
                std::move (range),
                defaultValue,
                juce::AudioParameterFloatAttributes()
                    .withLabel (unit)
                    .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })
                    .withValueFromStringFunction ([kilo] (const juce::String& text) { return valueFromText (text, kilo); }));
        }

        // Level in dB where the bottom of the range means silence.
        std::unique_ptr<juce::AudioParameterFloat> makeLevel (const juce::String& paramId,
            const juce::String& name,
            float lo,
            float hi,
            float defaultValue)
        {
            return std::make_unique<juce::AudioParameterFloat> (
                pid (paramId),
                name,
                linearRange (lo, hi),
                defaultValue,
                juce::AudioParameterFloatAttributes()
                    .withLabel ("dB")
                    .withStringFromValueFunction ([lo] (float v, int) {
                        return v <= lo ? juce::String ("-inf") : juce::String (v, 2);
                    })
                    .withValueFromStringFunction ([lo] (const juce::String& text) {
                        return juce::jmax (lo, valueFromText (text, false));
                    }));
        }

        std::unique_ptr<juce::AudioParameterBool> makeBool (const juce::String& paramId,
            const juce::String& name,
            bool defaultValue)
        {
            return std::make_unique<juce::AudioParameterBool> (pid (paramId), name, defaultValue);
        }

        std::unique_ptr<juce::AudioParameterChoice> makeChoice (const juce::String& paramId,
            const juce::String& name,
            const juce::StringArray& choices,
            int defaultIndex,
            juce::AudioParameterChoiceAttributes attributes = {})
        {
            jassert (juce::isPositiveAndBelow (defaultIndex, choices.size()));
            return std::make_unique<juce::AudioParameterChoice> (pid (paramId), name, choices, defaultIndex, attributes);
        }

        std::unique_ptr<Group> makeFitGroup()
        {
            auto group = std::make_unique<Group> ("fit", "Fit", " | ");

            group->addChild (makeFloat (id::inputGainDb, "Input", linearRange (-24.0f, 24.0f), 0.0f, "dB", 2));
            group->addChild (makeFloat (id::preFilterHz, "Pre-filter", logRange (20.0f, 20000.0f), 20000.0f, "Hz", 1));
            group->addChild (std::make_unique<juce::AudioParameterInt> (pid (id::polyDegree), "Degree", 0, 8, 3));
            group->addChild (makeFloat (id::polyWindowMs, "Window", logRange (0.1f, 50.0f), 2.0f, "ms"));
            group->addChild (makeChoice (id::lookback, "Lookback", lookbackChoices(), 0, juce::AudioParameterChoiceAttributes().withAutomatable (false)));

            return group;
        }

        std::unique_ptr<Group> makeModulationGroup()
        {
            auto group = std::make_unique<Group> ("modulation", "Modulation", " | ");

            auto glideRange = linearRange (0.0f, 2000.0f);
            glideRange.setSkewForCentre (200.0f);
            group->addChild (makeFloat (id::glideMs, "Glide", glideRange, 20.0f, "ms", 2));

            const auto division = lfoDivisionChoices();
            const auto shape = lfoShapeChoices();
            const auto restart = lfoRestartChoices();
            const auto degrees = juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"));

            group->addChild (makeFloat (id::lfo1RateHz, "LFO 1 Rate", logRange (0.01f, 50.0f), 1.0f, "Hz"));
            group->addChild (makeBool (id::lfo1Sync, "LFO 1 Sync", false));
            group->addChild (makeChoice (id::lfo1Division, "LFO 1 Division", division, division.indexOf ("1/4")));
            group->addChild (makeChoice (id::lfo1Shape, "LFO 1 Shape", shape, shape.indexOf ("Sine")));
            group->addChild (makeFloat (id::lfo1Phase, "LFO 1 Phase", linearRange (0.0f, 360.0f), 0.0f, degrees, 2));
            group->addChild (makeChoice (id::lfo1Restart, "LFO 1 Restart", restart, restart.indexOf ("Song")));

            group->addChild (makeFloat (id::lfo2RateHz, "LFO 2 Rate", logRange (0.01f, 50.0f), 0.25f, "Hz"));
            group->addChild (makeBool (id::lfo2Sync, "LFO 2 Sync", false));
            group->addChild (makeChoice (id::lfo2Division, "LFO 2 Division", division, division.indexOf ("1 bar")));
            group->addChild (makeChoice (id::lfo2Shape, "LFO 2 Shape", shape, shape.indexOf ("Triangle")));
            group->addChild (makeFloat (id::lfo2Phase, "LFO 2 Phase", linearRange (0.0f, 360.0f), 0.0f, degrees, 2));
            group->addChild (makeChoice (id::lfo2Restart, "LFO 2 Restart", restart, restart.indexOf ("Song")));

            group->addChild (makeFloat (id::envAttackMs, "Env 1 Attack", logRange (0.1f, 5000.0f), 5.0f, "ms", 2));
            group->addChild (makeFloat (id::envDecayMs, "Env 1 Decay", logRange (1.0f, 5000.0f), 200.0f, "ms", 2));
            group->addChild (makeFloat (id::envSustain, "Env 1 Sustain", linearRange (0.0f, 100.0f), 50.0f, "%", 2));
            group->addChild (makeFloat (id::envReleaseMs, "Env 1 Release", logRange (1.0f, 10000.0f), 300.0f, "ms", 2));
            group->addChild (makeFloat (id::envCurve, "Env 1 Curve", linearRange (-100.0f, 100.0f), 0.0f, "%", 2));

            group->addChild (makeFloat (id::env2AttackMs, "Env 2 Attack", logRange (0.1f, 5000.0f), 1.0f, "ms", 2));
            group->addChild (makeFloat (id::env2DecayMs, "Env 2 Decay", logRange (1.0f, 5000.0f), 300.0f, "ms", 2));
            group->addChild (makeFloat (id::env2Sustain, "Env 2 Sustain", linearRange (0.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (id::env2ReleaseMs, "Env 2 Release", logRange (1.0f, 10000.0f), 300.0f, "ms", 2));
            group->addChild (makeFloat (id::env2Curve, "Env 2 Curve", linearRange (-100.0f, 100.0f), 0.0f, "%", 2));

            return group;
        }

        std::unique_ptr<Group> makeSlotGroup (int n)
        {
            const auto name = "Slot " + juce::String (n);
            const auto named = [&name] (const char* suffix) { return name + " " + suffix; };

            auto group = std::make_unique<Group> ("slot" + juce::String (n), name, " | ");

            group->addChild (makeBool (slotId (n, slot::on), named ("On"), n == 1));
            group->addChild (makeChoice (slotId (n, slot::mode), named ("Mode"), slotModeChoices(), 0));
            group->addChild (makeFloat (slotId (n, slot::posMs), named ("Position"), symRange (-25.0f, 25.0f), 0.0f, "ms"));
            group->addChild (makeFloat (slotId (n, slot::posCycles), named ("Cycles"), linearRange (-2.0f, 2.0f), -1.0f, "cycles"));
            group->addChild (makeBool (slotId (n, slot::injectLink), named ("Link"), false));
            group->addChild (makeFloat (slotId (n, slot::injectMs), named ("Inject"), symRange (-20.0f, 50.0f), 0.0f, "ms"));
            group->addChild (makeLevel (slotId (n, slot::gainDb), named ("Level"), -60.0f, 12.0f, 0.0f));
            group->addChild (makeBool (slotId (n, slot::invert), named ("Invert"), false));
            group->addChild (makeFloat (slotId (n, slot::levelLfo2Depth), named ("Level LFO 2"), linearRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::levelEnv2Depth), named ("Level Env 2"), linearRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::ceilingDb), named ("Ceiling"), linearRange (-24.0f, 24.0f), 24.0f, "dB", 2));
            group->addChild (makeChoice (slotId (n, slot::ceilingShape), named ("Ceiling Shape"), ceilingShapeChoices(), 0));
            group->addChild (makeFloat (slotId (n, slot::lfo1Depth), named ("LFO 1"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::lfo2Depth), named ("LFO 2"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::envDepth), named ("Env 1"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::env2Depth), named ("Env 2"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::injectLfo1Depth), named ("Inject LFO 1"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::injectLfo2Depth), named ("Inject LFO 2"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::injectEnvDepth), named ("Inject Env 1"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeFloat (slotId (n, slot::injectEnv2Depth), named ("Inject Env 2"), symRange (-100.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeBool (slotId (n, slot::tame), named ("Tame"), false));

            return group;
        }

        std::unique_ptr<Group> makeOutputGroup()
        {
            auto group = std::make_unique<Group> ("output", "Output", " | ");

            const auto grit = gritTypeChoices();

            group->addChild (makeFloat (id::peakCutDb, "Peak Cut", linearRange (-12.0f, 0.0f), 0.0f, "dB", 2));
            group->addChild (makeFloat (id::evalDriveDb, "Eval Drive", linearRange (0.0f, 36.0f), 0.0f, "dB", 2));
            group->addChild (makeChoice (id::evalGritType, "Eval Grit Type", grit, 0));
            group->addChild (makeFloat (id::evalGrit, "Eval Grit", linearRange (0.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeChoice (id::wetMode, "Wet Mode", wetModeChoices(), 0));
            group->addChild (makeFloat (id::mix, "Mix", linearRange (0.0f, 100.0f), 100.0f, "%", 2));
            group->addChild (makeFloat (id::totalDriveDb, "Total Drive", linearRange (0.0f, 36.0f), 0.0f, "dB", 2));
            group->addChild (makeChoice (id::totalGritType, "Total Grit Type", grit, 0));
            group->addChild (makeFloat (id::totalGrit, "Total Grit", linearRange (0.0f, 100.0f), 0.0f, "%", 2));
            group->addChild (makeBool (id::hardClipOn, "Hard Clip", true));
            group->addChild (makeFloat (id::hardClipDb, "Clip Level", linearRange (-24.0f, 0.0f), 0.0f, "dBFS", 2));
            group->addChild (makeFloat (id::outputGainDb, "Output", linearRange (-24.0f, 24.0f), 0.0f, "dB", 2));
            group->addChild (makeBool (id::bypass, "Bypass", false));

            return group;
        }
    }

    juce::String slotId (int slot, juce::StringRef suffix)
    {
        jassert (slot >= 1 && slot <= numSlots);
        return "slot" + juce::String (slot) + suffix;
    }

    juce::StringArray lookbackChoices()
    {
        return { "0 ms", "5 ms", "20 ms" };
    }

    juce::StringArray lfoDivisionChoices()
    {
        // Sorted from slow to fast. The index is saved: append, never reorder
        // without a state migration (StateMigration.cpp).
        return {
            "4 bars", "2 bars", "1 bar", "1/2 dotted", "1/2", "1/4 dotted", "1/2 triplet", "1/4", "1/8 dotted", "1/4 triplet", "1/8", "1/16 dotted", "1/8 triplet", "1/16", "1/16 triplet", "1/32"
        };
    }

    juce::StringArray lfoShapeChoices()
    {
        return { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Sample & Hold" };
    }

    juce::StringArray lfoRestartChoices()
    {
        return { "Song", "Every note", "First note" };
    }

    juce::StringArray slotModeChoices()
    {
        return { "Free", "Note" };
    }

    juce::StringArray ceilingShapeChoices()
    {
        return { "Hard", "Log" };
    }

    juce::StringArray gritTypeChoices()
    {
        return { "Bias", "Foldback", "Bit Crush" };
    }

    juce::StringArray wetModeChoices()
    {
        return { "Normal", "Residual" };
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add (makeFitGroup());
        layout.add (makeModulationGroup());

        for (int n = 1; n <= numSlots; ++n)
            layout.add (makeSlotGroup (n));

        layout.add (makeOutputGroup());

        return layout;
    }
}
