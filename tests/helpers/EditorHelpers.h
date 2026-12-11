/*  Wave Rider — test helpers to open the editor and find its controls
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <PluginEditor.h>
#include <PluginProcessor.h>
#include <catch2/catch_test_macros.hpp>

/** Opens the editor the way a host does, and closes it again at the end. */
struct OpenEditor
{
    explicit OpenEditor (PluginProcessor& p)
        : plugin (p),
          editor (dynamic_cast<PluginEditor*> (p.createEditorIfNeeded()))
    {
        REQUIRE (editor != nullptr);
    }

    ~OpenEditor()
    {
        plugin.editorBeingDeleted (editor);
        delete editor;
    }

    OpenEditor (const OpenEditor&) = delete;
    OpenEditor& operator= (const OpenEditor&) = delete;

    PluginProcessor& plugin;
    PluginEditor* editor;
};

/** The component with this ID at or below `root`, or nullptr. */
inline juce::Component* findById (juce::Component& root, const juce::String& id)
{
    if (root.getComponentID() == id)
        return &root;

    for (auto* child : root.getChildren())
        if (auto* found = findById (*child, id))
            return found;

    return nullptr;
}

/** Runs the message loop briefly, for async updates. */
inline void settle()
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
}
