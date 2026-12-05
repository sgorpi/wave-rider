/*  Wave Rider — migration of stored parameter values between state versions
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <map>

/*  Sessions and presets store parameter values with a `stateVersion`. When a
    version changes what a stored value means, the values are migrated here
    on load. One function serves both paths, so a session and a preset of the
    same version always give the same sound.

    The versions are listed in docs/architecture.md, "Plugin state".
*/
namespace stateMigration
{
    /** The state version this build writes. */
    inline constexpr int currentVersion = 2;

    /** A state or preset without a `stateVersion` attribute. */
    inline constexpr int unversioned = 1;

    /** Parameter values in real units, by parameter ID. */
    using Values = std::map<juce::String, double>;

    /** Brings values written at `fromVersion` to currentVersion. Only the IDs
        present change; unknown IDs pass through. Nothing is clamped to the
        current ranges: the caller does that. A version at or above
        currentVersion is left as it is. */
    void migrate (Values& values, int fromVersion);

    /** The same for the PARAM children of an APVTS state tree. */
    void migrate (juce::ValueTree& apvtsState, int fromVersion);
}
