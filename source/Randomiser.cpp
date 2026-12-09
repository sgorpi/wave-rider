/*  Wave Rider — parameter randomiser
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "Randomiser.h"

namespace
{
    using Group = Randomiser::Group;

    const juce::Identifier amountKey { "amount" };

    juce::Identifier slotKey (int slot)
    {
        return "slot" + juce::String (slot);
    }
}

std::bitset<Randomiser::numGroups> Randomiser::Settings::defaultGroups() noexcept
{
    std::bitset<numGroups> groups;

    for (auto group : { Group::position, Group::positionModulation, Group::inject, Group::injectModulation })
        groups.set ((size_t) group);

    return groups;
}

Randomiser::Randomiser (juce::AudioProcessorValueTreeState& state)
    : apvts (state)
{
}

//==============================================================================
Randomiser::Settings Randomiser::getSettings() const
{
    Settings settings;
    const auto tree = apvts.state.getChildWithName (settingsType);

    if (!tree.isValid())
        return settings;

    settings.amountPercent = juce::jlimit (0.0f, 100.0f, (float) tree.getProperty (amountKey, settings.amountPercent));

    for (int g = 0; g < numGroups; ++g)
        settings.groups[(size_t) g] = (bool) tree.getProperty (getKey ((Group) g), settings.groups.test ((size_t) g));

    for (int s = 0; s < params::numSlots; ++s)
        settings.slots[(size_t) s] = (bool) tree.getProperty (slotKey (s + 1), settings.slots.test ((size_t) s));

    return settings;
}

void Randomiser::setSettings (const Settings& settings)
{
    auto tree = apvts.state.getOrCreateChildWithName (settingsType, nullptr);

    tree.setProperty (amountKey, juce::jlimit (0.0f, 100.0f, settings.amountPercent), nullptr);

    for (int g = 0; g < numGroups; ++g)
        tree.setProperty (getKey ((Group) g), settings.groups.test ((size_t) g), nullptr);

    for (int s = 0; s < params::numSlots; ++s)
        tree.setProperty (slotKey (s + 1), settings.slots.test ((size_t) s), nullptr);
}

//==============================================================================
void Randomiser::apply()
{
    apply (getSettings(), ownRandom);
}

void Randomiser::apply (const Settings& settings, juce::Random& random)
{
    const auto amount = juce::jlimit (0.0f, 1.0f, settings.amountPercent / 100.0f);

    if (amount <= 0.0f)
        return;

    // Collect first, so the snapshot holds every value before any changes.
    std::vector<juce::RangedAudioParameter*> targets;

    for (int g = 0; g < numGroups; ++g)
    {
        if (!settings.groups[(size_t) g])
            continue;

        const auto group = (Group) g;

        for (int slot = 1; slot <= (isSlotGroup (group) ? params::numSlots : 1); ++slot)
        {
            if (isSlotGroup (group) && !settings.slots[(size_t) slot - 1])
                continue;

            for (const auto& paramId : parametersIn (group, slot))
                if (auto* parameter = apvts.getParameter (paramId))
                    targets.push_back (parameter);
        }
    }

    if (targets.empty())
        return;

    snapshot.clear();

    for (auto* parameter : targets)
        snapshot.push_back ({ parameter, parameter->getValue() });

    for (auto* parameter : targets)
        set (*parameter, randomise (*parameter, amount, random));
}

void Randomiser::undo()
{
    for (const auto& saved : snapshot)
        set (*saved.parameter, saved.normalised);

    snapshot.clear();
}

float Randomiser::randomise (juce::RangedAudioParameter& parameter, float amount, juce::Random& random) const
{
    const auto current = parameter.getValue();

    if (auto* toggle = dynamic_cast<juce::AudioParameterBool*> (&parameter))
        return random.nextFloat() < amount ? (toggle->get() ? 0.0f : 1.0f) : current;

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&parameter))
    {
        const auto numChoices = choice->choices.size();

        if (numChoices < 2 || random.nextFloat() >= amount)
            return current;

        // One of the other entries, each equally likely.
        auto index = random.nextInt (numChoices - 1);

        if (index >= choice->getIndex())
            ++index;

        return choice->convertTo0to1 ((float) index);
    }

    // Float and int: move a fraction `amount` of the way towards a random
    // target. Int parameters round when the value is set.
    auto lo = 0.0f;
    auto hi = 1.0f;

    if (const auto range = randomRange (parameter.paramID))
    {
        lo = parameter.convertTo0to1 (range->getStart());
        hi = parameter.convertTo0to1 (range->getEnd());
    }

    const auto target = lo + random.nextFloat() * (hi - lo);

    // Written this way so that amount 1 lands exactly on the target.
    return juce::jlimit (0.0f, 1.0f, (1.0f - amount) * current + amount * target);
}

void Randomiser::set (juce::RangedAudioParameter& parameter, float normalised)
{
    if (juce::exactlyEqual (parameter.getValue(), normalised))
        return;

    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (normalised);
    parameter.endChangeGesture();
}

//==============================================================================
const std::array<Randomiser::GroupRecord, Randomiser::numGroups>& Randomiser::getGroupRecords()
{
    using namespace params;

    // The order of the members is the order of the random draws.
    static const std::array<GroupRecord, numGroups> records { {
        { Group::position, "Position", "position", true, { slot::posMs, slot::posCycles }, {} },
        { Group::positionModulation, "Position modulation", "positionModulation", true, { slot::lfo1Depth, slot::lfo2Depth, slot::envDepth, slot::env2Depth }, {} },
        { Group::inject, "Inject", "inject", true, { slot::injectMs }, {} },
        { Group::injectModulation, "Inject modulation", "injectModulation", true, { slot::injectLfo1Depth, slot::injectLfo2Depth, slot::injectEnvDepth, slot::injectEnv2Depth }, {} },
        { Group::slotLevel,
            "Slot level",
            "slotLevel",
            true,
            { slot::gainDb, slot::ceilingDb, slot::ceilingShape },
            { { slot::gainDb, { -24.0f, 0.0f }, "so that four slots cannot all jump to +12 dB" },
                { slot::ceilingDb, { -12.0f, 24.0f }, "so that a slot does not land on a quiet square wave" } } },
        { Group::slotSwitches, "Slot switches", "slotSwitches", true, { slot::mode, slot::injectLink, slot::invert, slot::tame }, {} },
        { Group::levelModulation, "Level modulation", "levelModulation", true, { slot::levelLfo2Depth, slot::levelEnv2Depth }, {} },
        { Group::fit, "Fit", "fit", false, { id::polyDegree, id::polyWindowMs, id::preFilterHz }, {} },
        { Group::lfo,
            "LFO shape and rate",
            "lfo",
            false,
            { id::lfo1RateHz, id::lfo1Division, id::lfo1Shape, id::lfo1Phase, id::lfo2RateHz, id::lfo2Division, id::lfo2Shape, id::lfo2Phase },
            {} },
        { Group::envelope,
            "Envelope and glide",
            "envelope",
            false,
            { id::envAttackMs, id::envDecayMs, id::envSustain, id::envReleaseMs, id::envCurve, id::env2AttackMs, id::env2DecayMs, id::env2Sustain, id::env2ReleaseMs, id::env2Curve, id::glideMs },
            {} },
        { Group::tone,
            "Tone",
            "tone",
            false,
            { id::peakCutDb, id::evalDriveDb, id::evalGritType, id::evalGrit, id::totalDriveDb, id::totalGritType, id::totalGrit },
            { { id::evalDriveDb, { 0.0f, 18.0f }, "the lower half of the 0 .. 36 dB range" },
                { id::totalDriveDb, { 0.0f, 18.0f }, "the lower half of the 0 .. 36 dB range" } } },
    } };

    return records;
}

namespace
{
    const Randomiser::GroupRecord& recordFor (Group group) noexcept
    {
        const auto& record = Randomiser::getGroupRecords()[(size_t) group];
        jassert (record.group == group);
        return record;
    }
}

bool Randomiser::isSlotGroup (Group group) noexcept
{
    return recordFor (group).perSlot;
}

juce::String Randomiser::getName (Group group)
{
    return recordFor (group).name;
}

juce::Identifier Randomiser::getKey (Group group)
{
    return recordFor (group).key;
}

juce::StringArray Randomiser::parametersIn (Group group, int slot)
{
    const auto& record = recordFor (group);
    juce::StringArray ids;

    for (const auto* member : record.members)
        ids.add (record.perSlot ? params::slotId (slot, member) : juce::String (member));

    return ids;
}

juce::StringArray Randomiser::neverRandomised()
{
    using namespace params;

    juce::StringArray ids {
        // They set levels and safety, not the character of the sound.
        id::inputGainDb,
        id::outputGainDb,
        id::mix,
        id::hardClipOn,
        id::hardClipDb,
        id::bypass,
        // Residual changes what the plugin is for, not how it sounds.
        id::wetMode,
        // It changes the reported latency.
        id::lookback,
        // They tie the plugin to the host's tempo and transport.
        id::lfo1Sync,
        id::lfo2Sync,
        id::lfo1Restart,
        id::lfo2Restart,
    };

    // The slots you have switched on are the ones you are working with.
    for (int n = 1; n <= numSlots; ++n)
        ids.add (slotId (n, slot::on));

    return ids;
}

std::optional<juce::Range<float>> Randomiser::randomRange (const juce::String& paramId)
{
    for (const auto& record : getGroupRecords())
        for (const auto& narrower : record.ranges)
            for (int n = 1; n <= (record.perSlot ? params::numSlots : 1); ++n)
                if (paramId == (record.perSlot ? params::slotId (n, narrower.member) : juce::String (narrower.member)))
                    return narrower.range;

    return std::nullopt;
}
