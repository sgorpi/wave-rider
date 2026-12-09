/*  Wave Rider — tests for the randomiser
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"
#include "helpers/ParameterFixture.h"
#include "helpers/ParameterHelpers.h"

#include <PluginProcessor.h>
#include <Randomiser.h>
#include <catch2/catch_test_macros.hpp>

// The randomiser: docs/parameters.md, "Randomiser groups", and
// docs/architecture.md, "Randomiser".

namespace
{
    using Group = Randomiser::Group;

    Randomiser::Settings only (Group group, float amountPercent = 100.0f)
    {
        Randomiser::Settings settings;
        settings.amountPercent = amountPercent;
        settings.groups.reset();
        settings.groups.set ((size_t) group);
        return settings;
    }

    Randomiser::Settings everything (float amountPercent = 100.0f)
    {
        Randomiser::Settings settings;
        settings.amountPercent = amountPercent;
        settings.groups.set();
        settings.slots.set();
        return settings;
    }

    std::map<juce::String, float> normalisedValues (juce::AudioProcessor& plugin)
    {
        std::map<juce::String, float> values;

        for (auto* p : plugin.getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                values[withId->paramID] = p->getValue();

        return values;
    }

    /** The parameters and a Randomiser on them, without the DSP. */
    struct RandomiserRig : ParameterFixture
    {
        Randomiser randomiser { apvts };
    };

    bool isContinuous (juce::RangedAudioParameter* p)
    {
        return dynamic_cast<juce::AudioParameterFloat*> (p) != nullptr;
    }
}

TEST_CASE ("Every parameter is in exactly one randomiser group or never randomised", "[random]")
{
    RandomiserRig plugin;
    std::map<juce::String, int> count;

    for (const auto& record : Randomiser::getGroupRecords())
    {
        const auto numSlots = record.perSlot ? params::numSlots : 1;

        for (int slot = 1; slot <= numSlots; ++slot)
            for (const auto* member : record.members)
                ++count[record.perSlot ? params::slotId (slot, member) : juce::String (member)];
    }

    for (const auto& id : Randomiser::neverRandomised())
        ++count[id];

    // Every listed ID exists...
    for (const auto& [id, n] : count)
    {
        INFO (id);
        CHECK (plugin.apvts.getParameter (id) != nullptr);
    }

    // ...and every parameter is listed once.
    for (auto* p : plugin.getParameters())
    {
        const auto id = dynamic_cast<juce::AudioProcessorParameterWithID*> (p)->paramID;
        INFO (id);
        CHECK (count[id] == 1);
    }

    CHECK (plugin.getParameters().size() == numParameters);
}

TEST_CASE ("The group table is in Group order and the functions read it", "[random]")
{
    const auto& records = Randomiser::getGroupRecords();

    for (int g = 0; g < Randomiser::numGroups; ++g)
    {
        const auto group = (Group) g;
        const auto& record = records[(size_t) g];
        INFO (record.name);

        CHECK (record.group == group);
        CHECK (Randomiser::isSlotGroup (group) == record.perSlot);
        CHECK (Randomiser::getName (group) == juce::String (record.name));
        CHECK (Randomiser::parametersIn (group, 2).size() == (int) record.members.size());
    }

    CHECK (Randomiser::parametersIn (Group::position, 3) == juce::StringArray { "slot3PosMs", "slot3PosCycles" });
    CHECK (Randomiser::parametersIn (Group::lfo, 1)
           == juce::StringArray { "lfo1RateHz", "lfo1Division", "lfo1Shape", "lfo1Phase", "lfo2RateHz", "lfo2Division", "lfo2Shape", "lfo2Phase" });
}

TEST_CASE ("The saved randomiser keys never change", "[random][state]")
{
    // These names are in saved sessions: literals on purpose.
    const std::map<Group, juce::String> keys { { Group::position, "position" },
        { Group::positionModulation, "positionModulation" },
        { Group::inject, "inject" },
        { Group::injectModulation, "injectModulation" },
        { Group::slotLevel, "slotLevel" },
        { Group::slotSwitches, "slotSwitches" },
        { Group::levelModulation, "levelModulation" },
        { Group::fit, "fit" },
        { Group::lfo, "lfo" },
        { Group::envelope, "envelope" },
        { Group::tone, "tone" } };

    REQUIRE (keys.size() == (size_t) Randomiser::numGroups);

    for (const auto& [group, key] : keys)
        CHECK (Randomiser::getKey (group).toString() == key);

    RandomiserRig plugin;
    plugin.randomiser.setSettings ({});
    const auto tree = plugin.apvts.state.getChildWithName ("Randomiser");
    REQUIRE (tree.isValid());

    juce::StringArray stored;

    for (int i = 0; i < tree.getNumProperties(); ++i)
        stored.add (tree.getPropertyName (i).toString());

    juce::StringArray expectedNames { "amount", "slot1", "slot2", "slot3", "slot4" };

    for (const auto& [group, key] : keys)
        expectedNames.add (key);

    stored.sort (false);
    expectedNames.sort (false);
    CHECK (stored == expectedNames);
}

TEST_CASE ("Each narrower random range belongs to its group and gives a reason", "[random]")
{
    RandomiserRig plugin;
    int numNarrowed = 0;

    for (const auto& record : Randomiser::getGroupRecords())
    {
        for (const auto& narrower : record.ranges)
        {
            INFO (record.name << ": " << narrower.member);
            const auto isMember = [&] (const char* member) { return juce::String (member) == narrower.member; };
            CHECK (std::any_of (record.members.begin(), record.members.end(), isMember));
            CHECK (juce::String (narrower.reason).isNotEmpty());

            for (int slot = 1; slot <= (record.perSlot ? params::numSlots : 1); ++slot)
            {
                const auto id = record.perSlot ? params::slotId (slot, narrower.member) : juce::String (narrower.member);
                const auto range = Randomiser::randomRange (id);
                REQUIRE (range.has_value());
                CHECK (*range == narrower.range);

                // Inside the parameter's own range.
                const auto& own = plugin.apvts.getParameterRange (id);
                CHECK (narrower.range.getStart() >= own.start);
                CHECK (narrower.range.getEnd() <= own.end);
            }
        }
    }

    // Slot level and ceiling in four slots, and the two drives.
    for (auto* p : plugin.getParameters())
        if (Randomiser::randomRange (dynamic_cast<juce::AudioProcessorParameterWithID*> (p)->paramID))
            ++numNarrowed;

    CHECK (numNarrowed == 2 * params::numSlots + 2);
}

TEST_CASE ("Randomiser amount 0 changes nothing", "[random]")
{
    RandomiserRig plugin;
    const auto before = normalisedValues (plugin);

    juce::Random random (1);
    plugin.randomiser.apply (everything (0.0f), random);

    CHECK (normalisedValues (plugin) == before);
    CHECK_FALSE (plugin.randomiser.canUndo());
}

TEST_CASE ("Randomiser changes only the ticked groups and slots", "[random]")
{
    RandomiserRig plugin;
    const auto before = normalisedValues (plugin);

    auto settings = only (Group::position);
    settings.slots.reset();
    settings.slots.set (1); // slot 2

    juce::Random random (2);
    plugin.randomiser.apply (settings, random);
    const auto after = normalisedValues (plugin);

    const juce::StringArray expected { "slot2PosMs", "slot2PosCycles" };

    for (const auto& [id, value] : before)
    {
        INFO (id);

        if (expected.contains (id))
            CHECK (after.at (id) != value);
        else
            CHECK (juce::exactlyEqual (after.at (id), value));
    }

    SECTION ("a global group ignores the slot ticks")
    {
        settings = only (Group::fit);
        settings.slots.reset();
        plugin.randomiser.apply (settings, random);

        CHECK (normalisedValues (plugin).at ("polyWindowMs") != before.at ("polyWindowMs"));
    }
}

TEST_CASE ("No value moves by more than the amount", "[random]")
{
    RandomiserRig plugin;
    juce::Random random (3);
    constexpr float amount = 0.1f;

    for (int roll = 0; roll < 200; ++roll)
    {
        const auto before = normalisedValues (plugin);
        plugin.randomiser.apply (everything (amount * 100.0f), random);
        const auto after = normalisedValues (plugin);

        for (const auto& [id, value] : before)
        {
            if (!isContinuous (plugin.apvts.getParameter (id)))
                continue;

            if (std::abs (after.at (id) - value) > amount + 1.0e-6f)
            {
                INFO (id << " moved from " << value << " to " << after.at (id));
                FAIL();
            }
        }
    }
}

TEST_CASE ("At 100 % a float parameter covers its range", "[random]")
{
    RandomiserRig plugin;
    juce::Random random (4);
    auto* p = plugin.apvts.getParameter ("slot1PosMs");

    float lo = 1.0f, hi = 0.0f;

    for (int roll = 0; roll < 1000; ++roll)
    {
        plugin.randomiser.apply (only (Group::position), random);
        lo = juce::jmin (lo, p->getValue());
        hi = juce::jmax (hi, p->getValue());
    }

    CHECK (lo < 0.05f);
    CHECK (hi > 0.95f);
}

TEST_CASE ("Choices and switches change with the amount as probability", "[random]")
{
    RandomiserRig plugin;
    juce::Random random (5);

    SECTION ("at 100 % a choice takes each entry about equally often")
    {
        auto* shape = dynamic_cast<juce::AudioParameterChoice*> (plugin.apvts.getParameter ("lfo1Shape"));
        REQUIRE (shape != nullptr);
        std::vector<int> counts ((size_t) shape->choices.size(), 0);

        for (int roll = 0; roll < 1200; ++roll)
        {
            const auto previous = shape->getIndex();
            plugin.randomiser.apply (only (Group::lfo), random);
            CHECK (shape->getIndex() != previous);
            ++counts[(size_t) shape->getIndex()];
        }

        for (const auto n : counts)
        {
            CHECK (n > 120); // 200 expected
            CHECK (n < 280);
        }
    }

    SECTION ("at 10 % a switch flips in about 10 % of the rolls")
    {
        auto* invert = dynamic_cast<juce::AudioParameterBool*> (plugin.apvts.getParameter ("slot1Invert"));
        REQUIRE (invert != nullptr);
        int flips = 0;

        for (int roll = 0; roll < 1000; ++roll)
        {
            const auto previous = invert->get();
            plugin.randomiser.apply (only (Group::slotSwitches, 10.0f), random);
            flips += invert->get() != previous ? 1 : 0;
        }

        CHECK (flips > 60); // 100 expected, standard deviation about 9.5
        CHECK (flips < 140);
    }
}

TEST_CASE ("Slot level and drives stay inside their random ranges", "[random]")
{
    RandomiserRig plugin;
    juce::Random random (6);

    float lowestLevel = 0.0f, highestLevel = -60.0f, highestDrive = 0.0f;
    float lowestCeiling = 24.0f, highestCeiling = -24.0f;

    for (int roll = 0; roll < 1000; ++roll)
    {
        plugin.randomiser.apply (everything(), random);

        for (int n = 1; n <= params::numSlots; ++n)
        {
            const auto level = realValue (plugin, params::slotId (n, params::slot::gainDb));
            lowestLevel = juce::jmin (lowestLevel, level);
            highestLevel = juce::jmax (highestLevel, level);

            const auto ceiling = realValue (plugin, params::slotId (n, params::slot::ceilingDb));
            lowestCeiling = juce::jmin (lowestCeiling, ceiling);
            highestCeiling = juce::jmax (highestCeiling, ceiling);
        }

        highestDrive = juce::jmax (highestDrive, realValue (plugin, "evalDriveDb"), realValue (plugin, "totalDriveDb"));
    }

    CHECK (lowestLevel >= -24.001f);
    CHECK (highestLevel <= 0.001f);
    CHECK (lowestLevel < -20.0f); // the range is used, not just its middle
    CHECK (highestDrive <= 18.001f);
    CHECK (highestDrive > 16.0f);
    CHECK (lowestCeiling >= -12.001f);
    CHECK (lowestCeiling < -10.0f);
    CHECK (highestCeiling > 22.0f);
}

TEST_CASE ("Randomiser undo restores every value", "[random]")
{
    RandomiserRig plugin;
    juce::Random random (7);

    // Start away from the defaults, so the snapshot is not just the defaults.
    plugin.randomiser.apply (everything (60.0f), random);
    const auto before = normalisedValues (plugin);

    plugin.randomiser.apply (everything(), random);
    REQUIRE (plugin.randomiser.canUndo());
    REQUIRE (normalisedValues (plugin) != before);

    plugin.randomiser.undo();
    CHECK_FALSE (plugin.randomiser.canUndo());

    const auto restored = normalisedValues (plugin);

    for (const auto& [id, value] : before)
    {
        // Not bit-exact: AudioParameterFloat stores real units, so the
        // normalised value goes through the range mapping and back, which
        // can lose the last bit (seen: 0.365223974 -> 0.365223944 on a log range).
        INFO (id << ": " << juce::String (value, 9) << " -> " << juce::String (restored.at (id), 9));
        CHECK (std::abs (restored.at (id) - value) < 1.0e-6f);
    }

    SECTION ("a second undo does nothing")
    {
        plugin.randomiser.undo();
        CHECK (normalisedValues (plugin) == restored);
    }
}

TEST_CASE ("Randomiser changes reach the host as gestures", "[random]")
{
    struct Recorder : juce::AudioProcessorListener
    {
        int changes = 0, begins = 0, ends = 0;

        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { ++changes; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { ++begins; }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { ++ends; }
    };

    RandomiserRig plugin;
    Recorder recorder;
    plugin.addListener (&recorder);

    juce::Random random (8);
    plugin.randomiser.apply (only (Group::inject), random);

    CHECK (recorder.changes == params::numSlots);
    CHECK (recorder.begins == params::numSlots);
    CHECK (recorder.ends == params::numSlots);

    plugin.removeListener (&recorder);
}

TEST_CASE ("Randomiser settings are saved with the state", "[random][state]")
{
    PluginProcessor source;

    SECTION ("defaults without a saved child")
    {
        const auto settings = source.randomiser.getSettings();
        CHECK (settings == Randomiser::Settings {});
        CHECK (settings.amountPercent == 25.0f);
        CHECK (settings.groups.count() == 4);
        CHECK (settings.groups.test ((size_t) Group::injectModulation));
        CHECK (settings.slots.all());
    }

    SECTION ("round trip")
    {
        Randomiser::Settings settings;
        settings.amountPercent = 60.0f;
        settings.groups.reset();
        settings.groups.set ((size_t) Group::fit);
        settings.groups.set ((size_t) Group::tone);
        settings.slots.reset();
        settings.slots.set (1);
        settings.slots.set (3);
        source.randomiser.setSettings (settings);

        juce::MemoryBlock data;
        source.getStateInformation (data);

        PluginProcessor restored;
        restored.setStateInformation (data.getData(), (int) data.getSize());
        CHECK (restored.randomiser.getSettings() == settings);

        SECTION ("a state without the child loads the defaults")
        {
            PluginProcessor plain;
            juce::MemoryBlock plainData;
            plain.getStateInformation (plainData);

            restored.setStateInformation (plainData.getData(), (int) plainData.getSize());
            CHECK (restored.randomiser.getSettings() == Randomiser::Settings {});
        }
    }
}

TEST_CASE ("Repeated full randomising keeps the output finite and under the ceiling", "[random][processor]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 480; // five blocks = 50 ms
    constexpr int numBlocks = 1000; // 10 s

    PluginProcessor plugin;
    plugin.prepareToPlay (sampleRate, blockSize);

    juce::Random random (9), noise (10);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    float peak = 0.0f;
    bool finite = true;
    int allocations = 0;

    for (int block = 0; block < numBlocks; ++block)
    {
        if (block % 5 == 0)
            plugin.randomiser.apply (everything(), random);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, noise.nextFloat() * 2.0f - 1.0f);

        {
            AllocationCounter counter;
            plugin.processBlock (buffer, midi);
            allocations += counter.count();
        }

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
            {
                const auto x = buffer.getSample (ch, i);
                finite = finite && std::isfinite (x);
                peak = juce::jmax (peak, std::abs (x));
            }
    }

    CHECK (finite);
    CHECK (peak <= PluginProcessor::safetyCeiling);
    CHECK (allocations == 0);
}
