/*  Wave Rider — migration of stored parameter values between state versions
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "StateMigration.h"

#include "Parameters.h"

#include <array>
#include <cmath>

namespace stateMigration
{
    namespace
    {
        // The tree layout of juce::AudioProcessorValueTreeState.
        const juce::Identifier paramType { "PARAM" };
        const juce::Identifier idKey { "id" };
        const juce::Identifier valueKey { "value" };

        /** Version 2 sorts the LFO divisions by length. Old index → new index. */
        constexpr std::array<int, 16> divisionV1ToV2 { 0, 1, 2, 4, 7, 10, 13, 15, 3, 5, 8, 11, 6, 9, 12, 14 };

        void remapDivision (Values& values, const char* paramId)
        {
            const auto found = values.find (paramId);

            if (found == values.end() || ! std::isfinite (found->second))
                return;

            const auto old = juce::jlimit (0, (int) divisionV1ToV2.size() - 1, (int) std::lround (found->second));
            found->second = divisionV1ToV2[(size_t) old];
        }

        /** Version 2 halves the unit of the position depths (100 % was 50 ms
            or 4 cycles, now 25 ms or 2 cycles). The depth doubles, so the
            same modulation results; above 50 % it is clamped to 100 % and
            loses reach. */
        void doubleDepth (Values& values, const juce::String& paramId)
        {
            const auto found = values.find (paramId);

            if (found == values.end() || ! std::isfinite (found->second))
                return;

            found->second = juce::jlimit (-100.0, 100.0, 2.0 * found->second);
        }

        void fromVersion1 (Values& values)
        {
            remapDivision (values, params::id::lfo1Division);
            remapDivision (values, params::id::lfo2Division);

            // The position range is halved as well. Positions outside the new
            // range are clamped by the caller, like any out-of-range value.
            for (int n = 1; n <= params::numSlots; ++n)
                for (const auto* suffix : { params::slot::lfo1Depth, params::slot::lfo2Depth, params::slot::envDepth })
                    doubleDepth (values, params::slotId (n, suffix));
        }
    }

    void migrate (Values& values, int fromVersion)
    {
        if (fromVersion <= 1)
            fromVersion1 (values);
    }

    void migrate (juce::ValueTree& apvtsState, int fromVersion)
    {
        if (fromVersion >= currentVersion)
            return;

        Values values;

        for (const auto& child : apvtsState)
            if (child.hasType (paramType))
                values[child[idKey].toString()] = (double) child[valueKey];

        migrate (values, fromVersion);

        for (auto child : apvtsState)
        {
            if (! child.hasType (paramType))
                continue;

            const auto found = values.find (child[idKey].toString());

            if (found != values.end() && ! juce::exactlyEqual ((double) child[valueKey], found->second))
                child.setProperty (valueKey, found->second, nullptr);
        }
    }
}
