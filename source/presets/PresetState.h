/*  Wave Rider — which preset a session came from
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_data_structures/juce_data_structures.h>

/*  Which preset a session came from, kept as a `Preset` child of the plugin
    state. The sound itself always comes from the parameters in the state.
    The keys are saved in sessions, so treat them like parameter IDs.
    docs/presets.md, "What the session remembers".
*/
namespace presets
{
    enum class Source
    {
        factory,
        user
    };

    /** The current preset's identity. A factory preset is known by its name,
        a user preset by its path relative to the user preset folder. */
    struct Identity
    {
        Source source = Source::factory;
        juce::String name;
        juce::String path; // user presets only, with '/' separators

        static Identity factory (const juce::String& name) { return { Source::factory, name, {} }; }
        static Identity user (const juce::String& name, const juce::String& path) { return { Source::user, name, path }; }

        /** Same preset: factory by name, user by path. The name of a user
            preset is its file name, so it follows from the path. */
        bool refersTo (const Identity& other) const
        {
            if (source != other.source)
                return false;

            return source == Source::factory ? name == other.name : path == other.path;
        }

        bool operator== (const Identity&) const = default;
    };

    inline const juce::String initName { "Init" };

    namespace presetState
    {
        inline const juce::Identifier type { "Preset" };
        inline const juce::Identifier name { "name" };
        inline const juce::Identifier source { "source" }; // sourceFactory or sourceUser
        inline const juce::Identifier path { "path" };
        inline const juce::Identifier modified { "modified" }; // 0 or 1

        inline const juce::String sourceFactory { "factory" };
        inline const juce::String sourceUser { "user" };

        inline juce::ValueTree toValueTree (const Identity& identity, bool isModified)
        {
            juce::ValueTree tree (type);
            tree.setProperty (name, identity.name, nullptr);
            tree.setProperty (source, identity.source == Source::user ? sourceUser : sourceFactory, nullptr);

            if (identity.source == Source::user)
                tree.setProperty (path, identity.path, nullptr);

            tree.setProperty (modified, isModified ? 1 : 0, nullptr);
            return tree;
        }

        /** The identity and flag stored in a `Preset` child. A state without
            one shows as Init, modified. */
        struct Stored
        {
            Identity identity;
            bool modified = false;
        };

        inline Stored fromValueTree (const juce::ValueTree& tree)
        {
            if (! tree.hasType (type))
                return { Identity::factory (initName), true };

            Stored stored;
            stored.identity.name = tree.getProperty (name).toString();
            stored.identity.source = tree.getProperty (source).toString() == sourceUser ? Source::user : Source::factory;

            if (stored.identity.source == Source::user)
                stored.identity.path = tree.getProperty (path).toString();

            stored.modified = (int) tree.getProperty (modified, 0) != 0;
            return stored;
        }
    }
}
