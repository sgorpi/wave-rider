/*  Wave Rider — tests for the migration of older sessions and presets
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <Parameters.h>
#include <PluginProcessor.h>
#include <StateMigration.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <dsp/ModSources.h>
#include <presets/PresetFile.h>
#include <presets/PresetState.h>

#include <array>
#include <map>

using Catch::Approx;

namespace
{
    /** The LFO division list of state version 1, as 0.1.0 saved it. */
    struct OldDivision
    {
        const char* name;
        double quarterNotes;
    };

    constexpr std::array<OldDivision, 16> version1Divisions { {
        { "4 bars", 16.0 },
        { "2 bars", 8.0 },
        { "1 bar", 4.0 },
        { "1/2", 2.0 },
        { "1/4", 1.0 },
        { "1/8", 0.5 },
        { "1/16", 0.25 },
        { "1/32", 0.125 },
        { "1/2 dotted", 3.0 },
        { "1/4 dotted", 1.5 },
        { "1/8 dotted", 0.75 },
        { "1/16 dotted", 0.375 },
        { "1/2 triplet", 4.0 / 3.0 },
        { "1/4 triplet", 2.0 / 3.0 },
        { "1/8 triplet", 1.0 / 3.0 },
        { "1/16 triplet", 1.0 / 6.0 },
    } };

    int getChoice (PluginProcessor& plugin, const juce::String& paramId)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        return juce::roundToInt (p->convertFrom0to1 (p->getValue()));
    }

    /** A session of a fresh instance, with the PARAM values replaced and
        `stateVersion` set (or removed, for `version` 0). */
    juce::MemoryBlock sessionWith (const std::map<juce::String, double>& values, int version)
    {
        PluginProcessor source;
        juce::MemoryBlock data;
        source.getStateInformation (data);

        auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
        REQUIRE (xml != nullptr);

        if (version > 0)
            xml->setAttribute ("stateVersion", version);
        else
            xml->removeAttribute ("stateVersion");

        int replaced = 0;

        for (auto* param : xml->getChildWithTagNameIterator ("PARAM"))
        {
            if (const auto found = values.find (param->getStringAttribute ("id")); found != values.end())
            {
                param->setAttribute ("value", found->second);
                ++replaced;
            }
        }

        REQUIRE (replaced == (int) values.size());

        juce::MemoryBlock out;
        juce::AudioProcessor::copyXmlToBinary (*xml, out);
        return out;
    }

    /** A preset file with only the given values, at `version` (0: no attribute). */
    std::unique_ptr<juce::XmlElement> presetWith (const std::map<juce::String, double>& values, int version)
    {
        auto xml = std::make_unique<juce::XmlElement> (presets::rootTag);
        xml->setAttribute ("presetVersion", 1);

        if (version > 0)
            xml->setAttribute ("stateVersion", version);

        xml->setAttribute ("name", "Test");

        for (const auto& [paramId, value] : values)
        {
            auto* p = xml->createNewChildElement ("p");
            p->setAttribute ("id", paramId);
            p->setAttribute ("v", value);
        }

        return xml;
    }

    void checkDivision (PluginProcessor& plugin, const juce::String& paramId, int oldIndex)
    {
        const auto& old = version1Divisions[(size_t) oldIndex];
        const auto index = getChoice (plugin, paramId);
        INFO (paramId << ": old index " << oldIndex << " (" << old.name << "), new index " << index);
        CHECK (ModSources::divisionQuarterNotes (index) == Approx (old.quarterNotes));
        CHECK (params::lfoDivisionChoices()[index] == old.name);
    }
}

TEST_CASE ("The version 1 division list is the one the migration starts from", "[state][migration]")
{
    // Every old name is still there, so each old index has a place to go.
    const auto names = params::lfoDivisionChoices();
    REQUIRE (names.size() == (int) version1Divisions.size());

    for (const auto& old : version1Divisions)
    {
        INFO (old.name);
        const auto index = names.indexOf (old.name);
        REQUIRE (index >= 0);
        CHECK (ModSources::divisionQuarterNotes (index) == Approx (old.quarterNotes));
    }
}

TEST_CASE ("A version 1 session keeps its LFO divisions", "[state][migration]")
{
    const auto oldIndex = GENERATE (range (0, 16));
    const auto version = GENERATE (1, 0); // 0: no stateVersion attribute
    CAPTURE (oldIndex, version);

    const auto otherIndex = 15 - oldIndex;
    const auto data = sessionWith ({ { "lfo1Division", oldIndex }, { "lfo2Division", otherIndex } }, version);

    PluginProcessor plugin;
    plugin.setStateInformation (data.getData(), (int) data.getSize());

    checkDivision (plugin, "lfo1Division", oldIndex);
    checkDivision (plugin, "lfo2Division", otherIndex);
}

TEST_CASE ("A version 1 preset keeps its LFO divisions", "[state][migration][preset]")
{
    const auto oldIndex = GENERATE (range (0, 16));
    const auto version = GENERATE (1, 0);
    CAPTURE (oldIndex, version);

    const auto otherIndex = 15 - oldIndex;
    const auto xml = presetWith ({ { "lfo1Division", oldIndex }, { "lfo2Division", otherIndex } }, version);

    PluginProcessor plugin;
    REQUIRE (plugin.loadPreset (*xml, presets::Identity::factory ("Test")));

    checkDivision (plugin, "lfo1Division", oldIndex);
    checkDivision (plugin, "lfo2Division", otherIndex);
}

TEST_CASE ("A current session or preset is not migrated", "[state][migration]")
{
    const auto index = GENERATE (range (0, 16));
    CAPTURE (index);

    SECTION ("session")
    {
        const auto data = sessionWith ({ { "lfo1Division", index } }, PluginProcessor::stateVersion);
        PluginProcessor plugin;
        plugin.setStateInformation (data.getData(), (int) data.getSize());
        CHECK (getChoice (plugin, "lfo1Division") == index);
    }

    SECTION ("preset")
    {
        const auto xml = presetWith ({ { "lfo1Division", index } }, PluginProcessor::stateVersion);
        PluginProcessor plugin;
        REQUIRE (plugin.loadPreset (*xml, presets::Identity::factory ("Test")));
        CHECK (getChoice (plugin, "lfo1Division") == index);
    }
}

TEST_CASE ("Migrating a value map", "[state][migration]")
{
    using stateMigration::Values;

    SECTION ("an old division is rounded and clamped before it is mapped")
    {
        Values values { { "lfo1Division", 4.4 }, { "lfo2Division", -3.0 } };
        stateMigration::migrate (values, 1);
        CHECK (values.at ("lfo1Division") == 7.0); // 1/4
        CHECK (values.at ("lfo2Division") == 0.0); // 4 bars

        values = { { "lfo1Division", 99.0 } };
        stateMigration::migrate (values, 1);
        CHECK (values.at ("lfo1Division") == 14.0); // 1/16 triplet
    }

    SECTION ("other and unknown IDs pass through")
    {
        Values values { { "mix", 37.5 }, { "notAParameter", 3.0 } };
        stateMigration::migrate (values, 1);
        CHECK (values == Values { { "mix", 37.5 }, { "notAParameter", 3.0 } });
    }

    SECTION ("the current version and newer ones are left alone")
    {
        for (const auto version : { stateMigration::currentVersion, stateMigration::currentVersion + 1 })
        {
            Values values { { "lfo1Division", 3.0 } };
            stateMigration::migrate (values, version);
            CHECK (values.at ("lfo1Division") == 3.0);
        }
    }

    SECTION ("missing IDs are not added")
    {
        Values values;
        stateMigration::migrate (values, 1);
        CHECK (values.empty());
    }
}

TEST_CASE ("A migrated session saves at the current version", "[state][migration]")
{
    const auto data = sessionWith ({ { "lfo1Division", 9.0 } }, 1);

    PluginProcessor plugin;
    plugin.setStateInformation (data.getData(), (int) data.getSize());
    CHECK_FALSE (plugin.apvts.state.hasProperty ("stateVersion"));

    juce::MemoryBlock saved;
    plugin.getStateInformation (saved);
    const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    REQUIRE (xml != nullptr);
    CHECK (xml->getIntAttribute ("stateVersion") == PluginProcessor::stateVersion);

    // Loading the saved session again does not migrate a second time.
    PluginProcessor reloaded;
    reloaded.setStateInformation (saved.getData(), (int) saved.getSize());
    checkDivision (reloaded, "lfo1Division", 9);
}
