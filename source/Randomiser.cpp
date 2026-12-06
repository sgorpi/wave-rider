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

    juce::String lfoId (int lfo, const char* suffix)
    {
        return "lfo" + juce::String (lfo) + suffix;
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

    if (! tree.isValid())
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
        if (! settings.groups[(size_t) g])
            continue;

        const auto group = (Group) g;

        for (int slot = 1; slot <= (isSlotGroup (group) ? params::numSlots : 1); ++slot)
        {
            if (isSlotGroup (group) && ! settings.slots[(size_t) slot - 1])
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
bool Randomiser::isSlotGroup (Group group) noexcept
{
    switch (group)
    {
        case Group::position:
        case Group::positionModulation:
        case Group::inject:
        case Group::injectModulation:
        case Group::slotLevel:
        case Group::slotSwitches:
        case Group::levelModulation:
            return true;
        case Group::fit:
        case Group::lfo:
        case Group::envelope:
        case Group::tone:
            return false;
    }

    return false;
}

juce::String Randomiser::getName (Group group)
{
    switch (group)
    {
        case Group::position: return "Position";
        case Group::positionModulation: return "Position modulation";
        case Group::inject: return "Inject";
        case Group::injectModulation: return "Inject modulation";
        case Group::slotLevel: return "Slot level";
        case Group::slotSwitches: return "Slot switches";
        case Group::levelModulation: return "Level modulation";
        case Group::fit: return "Fit";
        case Group::lfo: return "LFO shape and rate";
        case Group::envelope: return "Envelope and glide";
        case Group::tone: return "Tone";
    }

    return {};
}

juce::Identifier Randomiser::getKey (Group group)
{
    switch (group)
    {
        case Group::position: return "position";
        case Group::positionModulation: return "positionModulation";
        case Group::inject: return "inject";
        case Group::injectModulation: return "injectModulation";
        case Group::slotLevel: return "slotLevel";
        case Group::slotSwitches: return "slotSwitches";
        case Group::levelModulation: return "levelModulation";
        case Group::fit: return "fit";
        case Group::lfo: return "lfo";
        case Group::envelope: return "envelope";
        case Group::tone: return "tone";
    }

    return "unknown";
}

juce::StringArray Randomiser::parametersIn (Group group, int slot)
{
    using namespace params;

    const auto inSlot = [slot] (std::initializer_list<const char*> suffixes) {
        juce::StringArray ids;

        for (const auto* suffix : suffixes)
            ids.add (slotId (slot, suffix));

        return ids;
    };

    switch (group)
    {
        case Group::position: return inSlot ({ slot::posMs, slot::posCycles });
        case Group::positionModulation: return inSlot ({ slot::lfo1Depth, slot::lfo2Depth, slot::envDepth, slot::env2Depth });
        case Group::inject: return inSlot ({ slot::injectMs });
        case Group::injectModulation: return inSlot ({ slot::injectLfo1Depth, slot::injectLfo2Depth, slot::injectEnvDepth, slot::injectEnv2Depth });
        case Group::slotLevel: return inSlot ({ slot::gainDb, slot::ceilingDb, slot::ceilingShape });
        case Group::slotSwitches: return inSlot ({ slot::mode, slot::injectLink, slot::invert, slot::levelComp });
        case Group::levelModulation: return inSlot ({ slot::levelLfo2Depth, slot::levelEnv2Depth });
        case Group::fit: return { id::polyDegree, id::polyWindowMs, id::preFilterHz };

        case Group::lfo:
        {
            juce::StringArray ids;

            for (int lfo = 1; lfo <= 2; ++lfo)
                for (const auto* suffix : { "RateHz", "Division", "Shape", "Phase" })
                    ids.add (lfoId (lfo, suffix));

            return ids;
        }

        case Group::envelope: return { id::envAttackMs, id::envDecayMs, id::envSustain, id::envReleaseMs, id::envCurve, id::env2AttackMs, id::env2DecayMs, id::env2Sustain, id::env2ReleaseMs, id::env2Curve, id::glideMs };
        case Group::tone: return { id::peakCompDb, id::evalDriveDb, id::evalGritType, id::evalGrit, id::totalDriveDb, id::totalGritType, id::totalGrit };
    }

    return {};
}

juce::StringArray Randomiser::neverRandomised()
{
    using namespace params;

    juce::StringArray ids { id::inputGainDb, id::outputGainDb, id::mix, id::hardClipOn, id::hardClipDb, id::bypass,
        id::wetMode, id::lookback, id::lfo1Sync, id::lfo2Sync, id::lfo1Restart, id::lfo2Restart };

    for (int n = 1; n <= numSlots; ++n)
        ids.add (slotId (n, slot::on));

    return ids;
}

std::optional<juce::Range<float>> Randomiser::randomRange (const juce::String& paramId)
{
    using namespace params;

    if (paramId == id::evalDriveDb || paramId == id::totalDriveDb)
        return juce::Range<float> (0.0f, 18.0f);

    for (int n = 1; n <= numSlots; ++n)
    {
        // So that four slots cannot all jump to +12 dB.
        if (paramId == slotId (n, slot::gainDb))
            return juce::Range<float> (-24.0f, 0.0f);

        // So that a slot does not land on a quiet square wave.
        if (paramId == slotId (n, slot::ceilingDb))
            return juce::Range<float> (-12.0f, 24.0f);
    }

    return std::nullopt;
}
