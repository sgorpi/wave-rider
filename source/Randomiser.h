/*  Wave Rider — parameter randomiser
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Parameters.h"
#include <array>
#include <bitset>
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>
#include <vector>

/*  Randomises the parameters of the ticked groups and slots by an amount,
    with a one-step undo.

    Message thread only. It sets parameters the way a host or the editor
    would (inside a change gesture, notifying the host), so the audio thread
    only sees ordinary parameter changes and its smoothing applies.

    The groups, the never-randomised list and the narrower random ranges are
    in docs/parameters.md, "Randomiser groups". The amount formula is in
    docs/architecture.md, "Randomiser".
*/
class Randomiser
{
  public:
    enum class Group {
        position,
        positionModulation,
        inject,
        injectModulation,
        slotLevel,
        slotSwitches,
        levelModulation,
        fit,
        lfo,
        envelope,
        tone
    };

    static constexpr int numGroups = (int) Group::tone + 1;

    struct Settings
    {
        float amountPercent = 25.0f; // 0 .. 100
        std::bitset<numGroups> groups = defaultGroups();
        std::bitset<params::numSlots> slots = std::bitset<params::numSlots>().set();

        static std::bitset<numGroups> defaultGroups() noexcept;
        bool operator== (const Settings&) const = default;
    };

    /** Name of the child of the APVTS state that holds the settings. */
    static inline const juce::Identifier settingsType { "Randomiser" };

    explicit Randomiser (juce::AudioProcessorValueTreeState& apvts);

    /** Settings from the `Randomiser` child of the state, with defaults for
        anything missing. */
    Settings getSettings() const;
    void setSettings (const Settings& settings);

    /** Randomises with the stored settings and the Randomiser's own generator. */
    void apply();

    /** Randomises with the given settings and generator, for the tests. */
    void apply (const Settings& settings, juce::Random& random);

    /** Restores the values from before the last apply(), then forgets them. */
    void undo();
    bool canUndo() const noexcept { return !snapshot.empty(); }

    /** Forgets the undo snapshot, for a preset load. */
    void clearUndo() noexcept { snapshot.clear(); }

    /** A random range narrower than the parameter's own, and why. */
    struct RangeOverride
    {
        const char* member; // as in GroupRecord::members
        juce::Range<float> range; // real units
        const char* reason;
    };

    /** One group. For a slot group the members are slot ID suffixes
        (params::slot), applied to each ticked slot; otherwise parameter IDs. */
    struct GroupRecord
    {
        Group group;
        const char* name; // display name, as in parameters.md
        const char* key; // property in the saved settings; never change
        bool perSlot;
        std::vector<const char*> members;
        std::vector<RangeOverride> ranges;
    };

    // The table, shared by the tests and the editor. The functions below read it.

    /** Every group, in Group order. */
    static const std::array<GroupRecord, numGroups>& getGroupRecords();

    static bool isSlotGroup (Group group) noexcept;

    /** Display name, as in parameters.md. */
    static juce::String getName (Group group);

    /** Key of the group's property in the saved settings. Never change. */
    static juce::Identifier getKey (Group group);

    /** Parameter IDs in a group. `slot` is 1-based and only used for slot groups. */
    static juce::StringArray parametersIn (Group group, int slot);

    /** Parameter IDs that no group touches. */
    static juce::StringArray neverRandomised();

    /** A random range narrower than the parameter's own, in real units, or none. */
    static std::optional<juce::Range<float>> randomRange (const juce::String& paramId);

  private:
    struct Saved
    {
        juce::RangedAudioParameter* parameter;
        float normalised;
    };

    float randomise (juce::RangedAudioParameter& parameter, float amount, juce::Random& random) const;
    static void set (juce::RangedAudioParameter& parameter, float normalised);

    juce::AudioProcessorValueTreeState& apvts;
    juce::Random ownRandom;
    std::vector<Saved> snapshot;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Randomiser)
};
