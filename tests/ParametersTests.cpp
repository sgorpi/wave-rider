/*  Wave Rider — tests that the parameters match docs/parameters.md
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/ParameterHelpers.h"

#include <Parameters.h>
#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;

namespace
{
    // Written out from docs/parameters.md on purpose, not built from the
    // constants in Parameters.h: this list is the check on those constants.
    const juce::StringArray globalIds {
        "inputGainDb", "preFilterHz", "polyDegree", "polyWindowMs", "lookback",
        "glideMs",
        "lfo1RateHz", "lfo1Sync", "lfo1Division", "lfo1Shape", "lfo1Phase", "lfo1Restart",
        "lfo2RateHz", "lfo2Sync", "lfo2Division", "lfo2Shape", "lfo2Phase", "lfo2Restart",
        "envAttackMs", "envDecayMs", "envSustain", "envReleaseMs", "envCurve",
        "env2AttackMs", "env2DecayMs", "env2Sustain", "env2ReleaseMs", "env2Curve",
        "peakCutDb", "evalDriveDb", "evalGritType", "evalGrit", "wetMode", "mix",
        "totalDriveDb", "totalGritType", "totalGrit", "hardClipOn", "hardClipDb",
        "outputGainDb", "bypass"
    };

    const juce::StringArray slotSuffixes {
        "On", "Mode", "PosMs", "PosCycles", "InjectLink", "InjectMs",
        "GainDb", "Invert", "LevelLfo2Depth", "LevelEnv2Depth", "CeilingDb", "CeilingShape",
        "Lfo1Depth", "Lfo2Depth", "EnvDepth", "Env2Depth",
        "InjectLfo1Depth", "InjectLfo2Depth", "InjectEnvDepth", "InjectEnv2Depth", "Tame"
    };

    juce::StringArray allIds()
    {
        auto ids = globalIds;

        for (int n = 1; n <= 4; ++n)
            for (const auto& suffix : slotSuffixes)
                ids.add ("slot" + juce::String (n) + suffix);

        return ids;
    }

    float defaultOf (PluginProcessor& plugin, const juce::String& paramId)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        return p->convertFrom0to1 (p->getDefaultValue());
    }

    void checkFloat (PluginProcessor& plugin, const juce::String& paramId, float lo, float hi, float def, const juce::String& unit)
    {
        INFO (paramId);
        auto* p = dynamic_cast<juce::AudioParameterFloat*> (plugin.apvts.getParameter (paramId));
        REQUIRE (p != nullptr);
        CHECK (p->range.start == Approx (lo));
        CHECK (p->range.end == Approx (hi));
        CHECK (defaultOf (plugin, paramId) == Approx (def).margin (1.0e-4));
        CHECK (p->getLabel() == unit);

        // The ends of the knob are the ends of the range, whatever the skew.
        CHECK (p->convertFrom0to1 (0.0f) == Approx (lo));
        CHECK (p->convertFrom0to1 (1.0f) == Approx (hi));
    }

    void checkBool (PluginProcessor& plugin, const juce::String& paramId, bool def)
    {
        INFO (paramId);
        auto* p = dynamic_cast<juce::AudioParameterBool*> (plugin.apvts.getParameter (paramId));
        REQUIRE (p != nullptr);
        CHECK ((defaultOf (plugin, paramId) >= 0.5f) == def);
    }

    void checkChoice (PluginProcessor& plugin, const juce::String& paramId, int numChoices, const juce::String& def)
    {
        INFO (paramId);
        auto* p = dynamic_cast<juce::AudioParameterChoice*> (plugin.apvts.getParameter (paramId));
        REQUIRE (p != nullptr);
        CHECK (p->choices.size() == numChoices);
        CHECK (p->choices[juce::roundToInt (defaultOf (plugin, paramId))] == def);
    }
}

TEST_CASE ("Every documented parameter exists and nothing else does", "[parameters]")
{
    PluginProcessor plugin;
    const auto ids = allIds();

    REQUIRE (ids.size() == numParameters);
    CHECK (plugin.getParameters().size() == numParameters);

    for (const auto& paramId : ids)
    {
        INFO (paramId);
        CHECK (plugin.apvts.getParameter (paramId) != nullptr);
    }

    for (auto* p : plugin.getParameters())
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
        REQUIRE (withId != nullptr);
        INFO (withId->paramID);
        CHECK (ids.contains (withId->paramID));
        CHECK (withId->getVersionHint() == 1);
    }
}

TEST_CASE ("ID helpers match the documented IDs", "[parameters]")
{
    CHECK (params::slotId (1, "PosMs") == "slot1PosMs");
    CHECK (params::slotId (4, params::slot::envDepth) == "slot4EnvDepth");
    CHECK (params::slotId (2, params::slot::injectLfo1Depth) == "slot2InjectLfo1Depth");
    CHECK (params::slotId (3, params::slot::injectLfo2Depth) == "slot3InjectLfo2Depth");
    CHECK (params::slotId (1, params::slot::injectEnvDepth) == "slot1InjectEnvDepth");
    CHECK (params::slotId (2, params::slot::ceilingDb) == "slot2CeilingDb");
    CHECK (params::slotId (4, params::slot::ceilingShape) == "slot4CeilingShape");
    CHECK (params::slotId (3, params::slot::tame) == "slot3Tame");
    CHECK (params::slotId (1, params::slot::env2Depth) == "slot1Env2Depth");
    CHECK (params::slotId (2, params::slot::injectEnv2Depth) == "slot2InjectEnv2Depth");
    CHECK (params::slotId (3, params::slot::levelLfo2Depth) == "slot3LevelLfo2Depth");
    CHECK (params::slotId (4, params::slot::levelEnv2Depth) == "slot4LevelEnv2Depth");
    CHECK (juce::String (params::id::envCurve) == "envCurve");
    CHECK (juce::String (params::id::env2Curve) == "env2Curve");
    CHECK (juce::String (params::id::inputGainDb) == "inputGainDb");
    CHECK (juce::String (params::id::bypass) == "bypass");
}

TEST_CASE ("Global parameters have the documented type, range and default", "[parameters]")
{
    PluginProcessor plugin;

    checkFloat (plugin, "inputGainDb", -24.0f, 24.0f, 0.0f, "dB");
    checkFloat (plugin, "preFilterHz", 20.0f, 20000.0f, 20000.0f, "Hz");
    checkFloat (plugin, "polyWindowMs", 0.1f, 50.0f, 2.0f, "ms");
    checkFloat (plugin, "glideMs", 0.0f, 2000.0f, 20.0f, "ms");
    checkFloat (plugin, "lfo1RateHz", 0.01f, 50.0f, 1.0f, "Hz");
    checkFloat (plugin, "lfo2RateHz", 0.01f, 50.0f, 0.25f, "Hz");
    checkFloat (plugin, "lfo1Phase", 0.0f, 360.0f, 0.0f, juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")));
    checkFloat (plugin, "lfo2Phase", 0.0f, 360.0f, 0.0f, juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")));
    checkFloat (plugin, "envAttackMs", 0.1f, 5000.0f, 5.0f, "ms");
    checkFloat (plugin, "envDecayMs", 1.0f, 5000.0f, 200.0f, "ms");
    checkFloat (plugin, "envSustain", 0.0f, 100.0f, 50.0f, "%");
    checkFloat (plugin, "envReleaseMs", 1.0f, 10000.0f, 300.0f, "ms");
    checkFloat (plugin, "envCurve", -100.0f, 100.0f, 0.0f, "%");
    checkFloat (plugin, "env2AttackMs", 0.1f, 5000.0f, 1.0f, "ms");
    checkFloat (plugin, "env2DecayMs", 1.0f, 5000.0f, 300.0f, "ms");
    checkFloat (plugin, "env2Sustain", 0.0f, 100.0f, 0.0f, "%");
    checkFloat (plugin, "env2ReleaseMs", 1.0f, 10000.0f, 300.0f, "ms");
    checkFloat (plugin, "env2Curve", -100.0f, 100.0f, 0.0f, "%");
    checkFloat (plugin, "peakCutDb", -12.0f, 0.0f, 0.0f, "dB");
    checkFloat (plugin, "evalDriveDb", 0.0f, 36.0f, 0.0f, "dB");
    checkFloat (plugin, "evalGrit", 0.0f, 100.0f, 0.0f, "%");
    checkFloat (plugin, "mix", 0.0f, 100.0f, 100.0f, "%");
    checkFloat (plugin, "totalDriveDb", 0.0f, 36.0f, 0.0f, "dB");
    checkFloat (plugin, "totalGrit", 0.0f, 100.0f, 0.0f, "%");
    checkFloat (plugin, "hardClipDb", -24.0f, 0.0f, 0.0f, "dBFS");
    checkFloat (plugin, "outputGainDb", -24.0f, 24.0f, 0.0f, "dB");

    checkBool (plugin, "lfo1Sync", false);
    checkBool (plugin, "lfo2Sync", false);
    checkBool (plugin, "hardClipOn", true);
    checkBool (plugin, "bypass", false);

    checkChoice (plugin, "lookback", 3, "0 ms");
    checkChoice (plugin, "lfo1Division", 16, "1/4");
    checkChoice (plugin, "lfo2Division", 16, "1 bar");
    checkChoice (plugin, "lfo1Shape", 6, "Sine");
    checkChoice (plugin, "lfo2Shape", 6, "Triangle");
    checkChoice (plugin, "lfo1Restart", 3, "Song");
    checkChoice (plugin, "lfo2Restart", 3, "Song");
    checkChoice (plugin, "evalGritType", 3, "Bias");
    checkChoice (plugin, "totalGritType", 3, "Bias");
    checkChoice (plugin, "wetMode", 2, "Normal");

    SECTION ("degree is an integer 0 .. 8, default 3")
    {
        auto* degree = dynamic_cast<juce::AudioParameterInt*> (plugin.apvts.getParameter ("polyDegree"));
        REQUIRE (degree != nullptr);
        CHECK (degree->getRange().getStart() == 0);
        CHECK (degree->getRange().getEnd() == 8);
        CHECK (juce::roundToInt (defaultOf (plugin, "polyDegree")) == 3);
    }

    SECTION ("lookback is the only parameter hosts cannot automate")
    {
        for (auto* p : plugin.getParameters())
        {
            auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
            INFO (withId->paramID);
            CHECK (p->isAutomatable() == (withId->paramID != "lookback"));
        }
    }

    SECTION ("the bypass parameter is the one handed to the host")
    {
        CHECK (plugin.getBypassParameter() == plugin.apvts.getParameter ("bypass"));
    }
}

TEST_CASE ("Slot parameters have the documented type, range and default", "[parameters]")
{
    PluginProcessor plugin;

    for (int n = 1; n <= 4; ++n)
    {
        const auto slotParam = [n] (const char* suffix) { return "slot" + juce::String (n) + suffix; };

        checkBool (plugin, slotParam ("On"), n == 1);
        checkChoice (plugin, slotParam ("Mode"), 2, "Free");
        checkFloat (plugin, slotParam ("PosMs"), -25.0f, 25.0f, 0.0f, "ms");
        checkFloat (plugin, slotParam ("PosCycles"), -2.0f, 2.0f, -1.0f, "cycles");
        checkBool (plugin, slotParam ("InjectLink"), false);
        checkFloat (plugin, slotParam ("InjectMs"), -20.0f, 50.0f, 0.0f, "ms");
        checkFloat (plugin, slotParam ("GainDb"), -60.0f, 12.0f, 0.0f, "dB");
        checkBool (plugin, slotParam ("Invert"), false);
        checkFloat (plugin, slotParam ("CeilingDb"), -24.0f, 24.0f, 24.0f, "dB");
        checkChoice (plugin, slotParam ("CeilingShape"), 2, "Hard");
        checkFloat (plugin, slotParam ("Lfo1Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("Lfo2Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("EnvDepth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("Env2Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("InjectLfo1Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("InjectLfo2Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("InjectEnvDepth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("InjectEnv2Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("LevelLfo2Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkFloat (plugin, slotParam ("LevelEnv2Depth"), -100.0f, 100.0f, 0.0f, "%");
        checkBool (plugin, slotParam ("Tame"), false);
    }
}

TEST_CASE ("Skewed ranges behave as documented", "[parameters]")
{
    PluginProcessor plugin;

    SECTION ("log ranges put the geometric mean in the middle of the knob")
    {
        CHECK (plugin.apvts.getParameterRange ("preFilterHz").convertFrom0to1 (0.5f) == Approx (std::sqrt (20.0f * 20000.0f)).epsilon (1.0e-3));
        CHECK (plugin.apvts.getParameterRange ("polyWindowMs").convertFrom0to1 (0.5f) == Approx (std::sqrt (0.1f * 50.0f)).epsilon (1.0e-3));
    }

    SECTION ("symmetric skew gives the centre most of the travel")
    {
        const auto& pos = plugin.apvts.getParameterRange ("slot1PosMs");
        CHECK (pos.convertFrom0to1 (0.5f) == 0.0f);
        CHECK (pos.convertFrom0to1 (0.75f) == Approx (6.25f));
        CHECK (pos.convertFrom0to1 (0.25f) == Approx (-6.25f));
    }

    SECTION ("level depths and envelope curves are linear")
    {
        for (const auto* id : { "slot2LevelLfo2Depth", "slot2LevelEnv2Depth", "envCurve", "env2Curve" })
        {
            INFO (id);
            const auto& range = plugin.apvts.getParameterRange (id);
            CHECK (range.convertFrom0to1 (0.5f) == Approx (0.0f).margin (1.0e-4));
            CHECK (range.convertFrom0to1 (0.75f) == Approx (50.0f));
        }
    }

    SECTION ("an off-centre symmetric range still pivots on zero")
    {
        const auto& inject = plugin.apvts.getParameterRange ("slot1InjectMs");
        const auto zero = inject.convertTo0to1 (0.0f);
        CHECK (zero == Approx (20.0f / 70.0f));
        CHECK (inject.convertFrom0to1 (zero) == 0.0f);
        CHECK (inject.convertFrom0to1 (zero * 0.5f) == Approx (-5.0f));
        CHECK (inject.convertFrom0to1 (zero + (1.0f - zero) * 0.5f) == Approx (12.5f));
    }

    SECTION ("every float range round-trips through its normalised value")
    {
        for (auto* p : plugin.getParameters())
        {
            if (auto* f = dynamic_cast<juce::AudioParameterFloat*> (p))
            {
                INFO (f->paramID);

                for (const auto n : { 0.0f, 0.1f, 0.33f, 0.5f, 0.8f, 1.0f })
                    CHECK (f->convertTo0to1 (f->convertFrom0to1 (n)) == Approx (n).margin (1.0e-4));
            }
        }
    }

    SECTION ("slot level shows silence at the bottom of its range")
    {
        auto* level = plugin.apvts.getParameter ("slot1GainDb");
        CHECK (level->getText (0.0f, 32) == "-inf");
        CHECK (level->convertFrom0to1 (level->getValueForText ("-inf")) == Approx (-60.0f));
    }

    SECTION ("floats show their value with a fixed number of decimals per kind")
    {
        const auto text = [&plugin] (const juce::String& paramId, float value) {
            auto* p = plugin.apvts.getParameter (paramId);
            REQUIRE (p != nullptr);
            return p->getText (p->convertTo0to1 (value), 32);
        };

        CHECK (text ("inputGainDb", -3.175f) == "-3.17");
        CHECK (text ("hardClipDb", -24.0f) == "-24.00");
        CHECK (text ("slot1GainDb", -6.0f) == "-6.00");
        CHECK (text ("slot1Lfo1Depth", -100.0f) == "-100.00");
        CHECK (text ("mix", 50.0f) == "50.00");
        CHECK (text ("envAttackMs", 5.0f) == "5.00");
        CHECK (text ("glideMs", 20.0f) == "20.00");
        CHECK (text ("lfo1Phase", 112.5f) == "112.50");
        CHECK (text ("slot1PosMs", 0.25f) == "0.250");
        CHECK (text ("slot1InjectMs", -1.5f) == "-1.500");
        CHECK (text ("slot1PosCycles", -1.0f) == "-1.000");
        CHECK (text ("polyWindowMs", 2.0f) == "2.000");
        CHECK (text ("lfo1RateHz", 0.25f) == "0.250");
        CHECK (text ("preFilterHz", 20000.0f) == "20000.0");
    }

    SECTION ("typed text: a unit, a decimal comma, k on Hz, and the ends")
    {
        const auto value = [&plugin] (const juce::String& paramId, const juce::String& text) {
            auto* p = plugin.apvts.getParameter (paramId);
            REQUIRE (p != nullptr);
            return p->convertFrom0to1 (p->getValueForText (text));
        };

        CHECK (value ("preFilterHz", "1.5k") == Approx (1500.0f).epsilon (1.0e-4));
        CHECK (value ("preFilterHz", "1.5 kHz") == Approx (1500.0f).epsilon (1.0e-4));
        CHECK (value ("preFilterHz", "1500 Hz") == Approx (1500.0f).epsilon (1.0e-4));
        CHECK (value ("lfo1RateHz", "0,5") == Approx (0.5f).epsilon (1.0e-4));
        CHECK (value ("envAttackMs", "1.5k") == Approx (1.5f).epsilon (1.0e-4)); // k only on Hz
        CHECK (value ("inputGainDb", "+3 dB") == Approx (3.0f));

        // Out of range: the ends, never a NaN, on every kind of range.
        CHECK (value ("preFilterHz", "-5") == Approx (20.0f));
        CHECK (value ("preFilterHz", "100k") == Approx (20000.0f));
        CHECK (value ("inputGainDb", "-inf") == Approx (-24.0f));
        CHECK (value ("glideMs", "-inf") == Approx (0.0f));
        CHECK (value ("slot1InjectMs", "inf") == Approx (50.0f));
        CHECK (value ("slot1PosMs", "-inf") == Approx (-25.0f));
        CHECK (value ("slot1GainDb", "-100") == Approx (-60.0f));
    }
}
