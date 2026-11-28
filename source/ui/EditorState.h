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

    inline const juce::StringArray scopeRateNames { "Very slow", "Slow", "Medium", "Fast" };
    inline constexpr std::array<int, 4> scopeRatesHz { 1, 5, 15, 30 };
    inline constexpr int defaultScopeRateHz = 15;

    /** The `Editor` child of the plugin state, created if missing. */
    inline juce::ValueTree get (juce::ValueTree& pluginState)
    {
        return pluginState.getOrCreateChildWithName (type, nullptr);
    }

    /** Index into scopeRatesHz of the stored rate; Medium if none or unknown. */
    inline int getScopeRateIndex (juce::ValueTree& pluginState)
    {
        const int hz = get (pluginState).getProperty (scopeRateHz, defaultScopeRateHz);

        for (size_t i = 0; i < scopeRatesHz.size(); ++i)
            if (scopeRatesHz[i] == hz)
                return (int) i;

        for (size_t i = 0; i < scopeRatesHz.size(); ++i)
            if (scopeRatesHz[i] == defaultScopeRateHz)
                return (int) i;

        return 0;
    }
}
