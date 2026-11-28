/*  Wave Rider — the preset librarian row
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "../presets/PresetLibrary.h"
#include "PresetDialogs.h"

class PluginProcessor;

namespace ui
{
    /*  The librarian row at the top of the Global section:

            [◀] [ Tidal Flange*  ▾ ] [▶] [Save] [⋯]

        docs/presets.md, "Librarian controls", is the contract. The library
        does the file work and the processor the loading; this row turns
        clicks into those calls and shows the overlays through `host`.

        Every action is a public function, so the tests can drive the row
        without native file choosers or popup menus.
    */
    class PresetBar : public juce::Component,
                      private juce::Timer
    {
    public:
        PresetBar (PluginProcessor& processor, OverlayHost& host);
        ~PresetBar() override;

        void resized() override;

        /** Item IDs of the ⋯ menu. */
        enum MoreItem
        {
            saveAsItem = 1,
            renameItem,
            deleteItem,
            importItem,
            exportItem,
            showFolderItem,
            initItem
        };

        //==============================================================================
        // Actions

        void load (const presets::Identity& identity);
        void step (int delta);
        void loadInit();
        void save();
        void openSaveAs();
        void openRename();
        void openDelete();
        void openImport();
        void openExport();
        void showPresetFolder();

        /** What Import and Export do with the files the chooser gives. */
        void importFiles (const juce::Array<juce::File>& files);
        void exportTo (const juce::File& file);

        /** Opens a folder in the platform's file manager. Tests replace it. */
        std::function<void (const juce::File&)> openFolder = [] (const juce::File& folder) { folder.startAsProcess(); };

        //==============================================================================
        // Menus. The preset menu's item IDs are positions in getMenuEntries() + 1.

        juce::PopupMenu createPresetMenu();
        juce::PopupMenu createMoreMenu();
        void handlePresetMenuResult (int itemId);
        void handleMoreMenuResult (int itemId);
        const std::vector<PresetLibrary::Entry>& getMenuEntries() const noexcept { return menuEntries; }

        //==============================================================================
        /** The preset the row shows: the one being loaded while a load waits
            for the dip, else the processor's. */
        presets::Identity getShownIdentity() const;
        bool isShownModified() const;

        /** Polls the processor for the name and `*`; the timer calls it too. */
        void refresh();

        // For the tests.
        juce::Button& getNameBox() noexcept { return nameBox; }
        juce::Button& getPreviousButton() noexcept { return previousButton; }
        juce::Button& getNextButton() noexcept { return nextButton; }
        juce::Button& getSaveButton() noexcept { return saveButton; }
        juce::Button& getMoreButton() noexcept { return moreButton; }

    private:
        /** The name, with `*` in the accent colour while modified. Clicking
            it opens the preset menu. */
        class NameBox : public juce::Button
        {
        public:
            NameBox();
            void setShown (const juce::String& name, bool modified);
            void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

        private:
            juce::String name;
            bool modified = false;
        };

        /** A small button that draws a shape instead of text. */
        class IconButton : public juce::Button
        {
        public:
            enum class Icon
            {
                previous,
                next,
                more
            };

            IconButton (const juce::String& name, Icon icon);
            void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

        private:
            Icon icon;
        };

        void timerCallback() override { refresh(); }

        void showPresetMenu();
        void showMoreMenu();

        /** A note with only OK. */
        void notify (const juce::String& title, const juce::String& message);

        /** A question; `action` runs on the confirm button. */
        void ask (const juce::String& title, const juce::String& message, const juce::String& confirmText, std::function<void()> action);

        void finishSaveAs (const PresetNameDialog::Fields& fields);
        void finishRename (const presets::Identity& current, const juce::String& newName);

        /** The preset's folder, for a user preset; empty otherwise. */
        static juce::String folderOf (const presets::Identity& identity);

        PluginProcessor& processor;
        PresetLibrary& library;
        OverlayHost& host;

        IconButton previousButton { "Previous preset", IconButton::Icon::previous };
        NameBox nameBox;
        IconButton nextButton { "Next preset", IconButton::Icon::next };
        juce::TextButton saveButton { "Save" };
        IconButton moreButton { "More preset actions", IconButton::Icon::more };

        std::optional<presets::Identity> requested; // a load waiting for the dip
        std::vector<PresetLibrary::Entry> menuEntries; // as the last preset menu listed them
        std::unique_ptr<juce::FileChooser> chooser;
        std::unique_ptr<juce::TooltipWindow> menuTooltips; // the menu is a window of its own

        presets::Identity shownIdentity;
        bool shownModified = false;
        bool shownOnce = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBar)
    };
}
