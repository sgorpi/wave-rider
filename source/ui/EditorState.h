/*  Wave Rider — editor-only settings in the plugin state
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <array>

/*  Editor-only settings, kept as an `Editor` child of the plugin state so
    they are saved with the session. They are not parameters. The keys are
    saved in sessions, so treat them like parameter IDs.
*/
namespace ui::editorState
{
    inline const juce::Identifier type { "Editor" };
    inline const juce::Identifier width { "width" };
    inline const juce::Identifier height { "height" };
    inline const juce::Identifier scopeFreeze { "scopeFreeze" };
    inline const juce::Identifier scopeRateHz { "scopeRateHz" }; // one of scopeRatesHz
    inline const juce::Identifier scopeMode { "scopeMode" }; // one of scopeModeNames

    // How often the Live wave redraws, per second.
    inline const juce::StringArray scopeRateNames { "Very slow", "Slow", "Medium", "Fast" };
    inline constexpr std::array<double, 4> scopeRatesHz { 0.5, 1.0, 5.0, 30.0 };
    inline constexpr double defaultScopeRateHz = 1.0;

    // In the order of ui::ScopeMode; the names are what is saved.
    inline const juce::StringArray scopeModeNames { "Live", "Step", "Off" };

    /** The `Editor` child of the plugin state, created if missing. */
    inline juce::ValueTree get (juce::ValueTree& pluginState)
    {
        return pluginState.getOrCreateChildWithName (type, nullptr);
    }

    /** Index into scopeRatesHz of the stored rate; the default if none or unknown. */
    inline int getScopeRateIndex (juce::ValueTree& pluginState)
    {
        const double hz = get (pluginState).getProperty (scopeRateHz, defaultScopeRateHz);

        for (size_t i = 0; i < scopeRatesHz.size(); ++i)
            if (juce::approximatelyEqual (scopeRatesHz[i], hz))
                return (int) i;

        for (size_t i = 0; i < scopeRatesHz.size(); ++i)
            if (juce::approximatelyEqual (scopeRatesHz[i], defaultScopeRateHz))
                return (int) i;

        return 0;
    }

    /** Index into scopeModeNames of the stored mode; Live if none or unknown. */
    inline int getScopeModeIndex (juce::ValueTree& pluginState)
    {
        return juce::jmax (0, scopeModeNames.indexOf (get (pluginState).getProperty (scopeMode).toString()));
    }
}
