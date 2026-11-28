/*  Wave Rider — the preset librarian row
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PresetBar.h"

#include "../PluginProcessor.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    namespace
    {
        const juce::String ellipsis { juce::CharPointer_UTF8 ("\xe2\x80\xa6") };

        /** A preset in the menu, as a custom item only so that it can carry
            the preset's comment as its tooltip; PopupMenu items have none. */
        class PresetMenuItem : public juce::PopupMenu::CustomComponent,
                               public juce::SettableTooltipClient
        {
        public:
            PresetMenuItem (const juce::String& itemText, const juce::String& comment)
                : juce::PopupMenu::CustomComponent (true),
                  text (itemText)
            {
                setTooltip (comment);
            }

            void getIdealSize (int& idealWidth, int& idealHeight) override
            {
                getLookAndFeel().getIdealPopupMenuItemSize (text, false, -1, idealWidth, idealHeight);
            }

            void paint (juce::Graphics& g) override
            {
                const auto* menuItem = getItem();
                getLookAndFeel().drawPopupMenuItem (g, getLocalBounds(), false, true, isItemHighlighted(), menuItem != nullptr && menuItem->isTicked, false, text, {}, nullptr, nullptr);
            }

        private:
            juce::String text;
        };

        /** "1 preset", "3 presets". */
        juce::String countOf (int n, const juce::String& noun)
        {
            return juce::String (n) + " " + noun + (n == 1 ? "" : "s");
        }

        juce::String quoted (const juce::String& name)
        {
            return "'" + name + "'";
        }
    }

    //==============================================================================
    PresetBar::NameBox::NameBox()
        : juce::Button ("Preset")
    {
        setWantsKeyboardFocus (false);
    }

    void PresetBar::NameBox::setShown (const juce::String& newName, bool isModified)
    {
        name = newName;
        modified = isModified;
        setTitle ("Preset: " + name + (modified ? " (modified)" : ""));
        repaint();
    }

    void PresetBar::NameBox::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        const auto accent = OceanLookAndFeel::accentOf (*this);

        auto fill = colours::controlFill;

        if (isDown)
            fill = fill.brighter (0.12f);
        else if (isHighlighted)
            fill = fill.brighter (0.06f);

        g.setColour (fill);
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (isHighlighted || isDown ? accent.withAlpha (0.7f) : colours::controlOutline);
        g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

        // A chevron on the right, as on the drop-downs.
        const auto arrowSize = 8.0f;
        const auto centre = juce::Point<float> ((float) getWidth() - arrowSize - 4.0f, (float) getHeight() / 2.0f);
        juce::Path chevron;
        chevron.startNewSubPath (centre.x - arrowSize / 2.0f, centre.y - arrowSize / 4.0f);
        chevron.lineTo (centre.x, centre.y + arrowSize / 4.0f);
        chevron.lineTo (centre.x + arrowSize / 2.0f, centre.y - arrowSize / 4.0f);
        g.setColour (colours::dimText);
        g.strokePath (chevron, juce::PathStrokeType (1.5f));

        // The name, then `*` in the accent. A long name is cut short, never the `*`.
        const juce::Font font (juce::FontOptions (14.0f).withStyle ("Bold"));
        auto textArea = getLocalBounds().withTrimmedLeft (8).withTrimmedRight (20);
        const auto starWidth = modified ? juce::GlyphArrangement::getStringWidthInt (font, "*") + 2 : 0;
        const auto nameWidth = juce::jmin (textArea.getWidth() - starWidth, juce::GlyphArrangement::getStringWidthInt (font, name) + 1);

        g.setFont (font);
        g.setColour (colours::text);
        g.drawText (name, textArea.removeFromLeft (nameWidth), juce::Justification::centredLeft, true);

        if (modified)
        {
            g.setColour (accent);
            g.drawText ("*", textArea.removeFromLeft (starWidth), juce::Justification::centredLeft, false);
        }
    }

    //==============================================================================
    PresetBar::IconButton::IconButton (const juce::String& buttonName, Icon iconToDraw)
        : juce::Button (buttonName),
          icon (iconToDraw)
    {
        setWantsKeyboardFocus (false);
    }

    void PresetBar::IconButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
    {
        getLookAndFeel().drawButtonBackground (g, *this, colours::controlFill, isHighlighted, isDown);

        const auto area = getLocalBounds().toFloat();
        const auto centre = area.getCentre();
        g.setColour (isEnabled() ? colours::text : colours::dimText);

        if (icon == Icon::more)
        {
            constexpr auto dot = 3.0f;
            constexpr auto spacing = 5.5f;

            for (int i = -1; i <= 1; ++i)
                g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre (centre.translated ((float) i * spacing, 0.0f)));

            return;
        }

        const auto size = juce::jmin (area.getWidth(), area.getHeight()) * 0.34f;
        const auto direction = icon == Icon::next ? 1.0f : -1.0f;
        juce::Path triangle;
        triangle.addTriangle (centre.x + direction * size * 0.55f, centre.y,
            centre.x - direction * size * 0.45f, centre.y - size * 0.6f,
            centre.x - direction * size * 0.45f, centre.y + size * 0.6f);
        g.fillPath (triangle);
    }

    //==============================================================================
    PresetBar::PresetBar (PluginProcessor& p, OverlayHost& overlayHost)
        : processor (p),
          library (p.presetLibrary),
          host (overlayHost)
    {
        previousButton.setTooltip ("Previous preset");
        nextButton.setTooltip ("Next preset");
        saveButton.setTooltip ("Saves over the current user preset. On a factory preset, asks for a name.");
        saveButton.setWantsKeyboardFocus (false);
        moreButton.setTooltip ("Save As, Rename, Delete, Import, Export");

        previousButton.onClick = [this] { step (-1); };
        nextButton.onClick = [this] { step (1); };
        nameBox.onClick = [this] { showPresetMenu(); };
        saveButton.onClick = [this] { save(); };
        moreButton.onClick = [this] { showMoreMenu(); };

        for (auto* c : std::initializer_list<juce::Component*> { &previousButton, &nameBox, &nextButton, &saveButton, &moreButton })
            addAndMakeVisible (c);

        refresh();
        startTimerHz (10);
    }

    PresetBar::~PresetBar()
    {
        stopTimer();
        menuTooltips.reset();
    }

    void PresetBar::resized()
    {
        auto area = getLocalBounds();
        constexpr int iconWidth = 24;

        moreButton.setBounds (area.removeFromRight (28));
        area.removeFromRight (4);
        saveButton.setBounds (area.removeFromRight (50));
        area.removeFromRight (8);
        previousButton.setBounds (area.removeFromLeft (iconWidth));
        area.removeFromLeft (3);
        nextButton.setBounds (area.removeFromRight (iconWidth));
        area.removeFromRight (3);
        nameBox.setBounds (area);
    }

    //==============================================================================
    presets::Identity PresetBar::getShownIdentity() const
    {
        if (requested.has_value() && processor.isPresetLoadPending())
            return *requested;

        return processor.getPresetIdentity();
    }

    bool PresetBar::isShownModified() const
    {
        return ! (requested.has_value() && processor.isPresetLoadPending()) && processor.isPresetModified();
    }

    void PresetBar::refresh()
    {
        if (requested.has_value() && ! processor.isPresetLoadPending())
            requested.reset();

        const auto identity = getShownIdentity();
        const auto modified = isShownModified();
        const auto identityChanged = ! shownOnce || ! (identity == shownIdentity);

        if (! identityChanged && modified == shownModified)
            return;

        if (identityChanged)
        {
            const auto entry = library.find (identity);
            const auto comment = entry.has_value() ? entry->comment : juce::String();
            nameBox.setTooltip (comment.isNotEmpty() ? comment : juce::String ("Click for the preset list."));
        }

        shownOnce = true;
        shownIdentity = identity;
        shownModified = modified;
        nameBox.setShown (identity.name, modified);
    }

    //==============================================================================
    void PresetBar::load (const presets::Identity& identity)
    {
        if (! processor.loadPreset (identity))
        {
            notify ("Preset not loaded", quoted (identity.name) + " could not be read. Its file may have been moved, renamed or changed.");
            return;
        }

        // With audio running the processor still shows the old preset until
        // the dip is silent; the row shows the new one straight away.
        if (processor.isPresetLoadPending())
            requested = identity;
        else
            requested.reset();

        refresh();
    }

    void PresetBar::step (int delta)
    {
        if (const auto entry = library.step (getShownIdentity(), delta))
            load (entry->identity);
    }

    void PresetBar::loadInit()
    {
        load (presets::Identity::factory (presets::initName));
    }

    void PresetBar::save()
    {
        // The processor's identity, not the shown one: it goes with the values.
        const auto current = processor.getPresetIdentity();

        if (! library.canSave (current))
        {
            openSaveAs();
            return;
        }

        presets::Metadata metadata;
        metadata.name = current.name;

        if (library.save (current, *processor.createPresetXml (metadata)))
            processor.presetSaved (current);
        else
            notify ("Preset not saved", "Could not write " + quoted (current.name) + " to the preset folder.");

        refresh();
    }

    juce::String PresetBar::folderOf (const presets::Identity& identity)
    {
        if (identity.source != presets::Source::user)
            return {};

        return identity.path.upToLastOccurrenceOf ("/", false, false);
    }

    void PresetBar::openSaveAs()
    {
        const auto current = processor.getPresetIdentity();

        PresetNameDialog::Fields fields;
        fields.name = current.name;
        fields.author = library.getLastAuthor();
        fields.folder = folderOf (current);

        if (const auto metadata = library.readMetadata (current))
            fields.comment = metadata->comment;

        auto dialog = std::make_unique<PresetNameDialog> (PresetNameDialog::Mode::saveAs, fields, library.getUserSubfolders());
        auto* d = dialog.get();

        d->onCancel = [this, d] { host.closeOverlay (*d); };
        d->onConfirm = [this, d] (const PresetNameDialog::Fields& chosen) {
            if (library.wouldReplace (chosen.name, chosen.folder))
            {
                ask ("Replace preset", quoted (PresetLibrary::legalName (chosen.name)) + " exists. Replace?", "Replace", [this, d, chosen] {
                    host.closeOverlay (*d);
                    finishSaveAs (chosen);
                });
                return;
            }

            host.closeOverlay (*d);
            finishSaveAs (chosen);
        };

        host.showOverlay (std::move (dialog));
    }

    void PresetBar::finishSaveAs (const PresetNameDialog::Fields& fields)
    {
        const auto xml = processor.createPresetXml ({});

        if (const auto identity = library.saveAs (*xml, fields.name, fields.author, fields.comment, fields.folder))
            processor.presetSaved (*identity);
        else
            notify ("Preset not saved", "Could not write " + quoted (PresetLibrary::legalName (fields.name)) + " to the preset folder.");

        refresh();
    }

    void PresetBar::openRename()
    {
        const auto current = processor.getPresetIdentity();

        if (! library.canSave (current))
            return;

        PresetNameDialog::Fields fields;
        fields.name = current.name;

        auto dialog = std::make_unique<PresetNameDialog> (PresetNameDialog::Mode::rename, fields, juce::StringArray());
        auto* d = dialog.get();

        d->onCancel = [this, d] { host.closeOverlay (*d); };
        d->onConfirm = [this, d, current] (const PresetNameDialog::Fields& chosen) {
            const auto newName = PresetLibrary::legalName (chosen.name);

            if (newName == current.name)
            {
                host.closeOverlay (*d);
                return;
            }

            if (library.renameWouldReplace (current, newName))
            {
                ask ("Replace preset", quoted (newName) + " exists. Replace?", "Replace", [this, d, current, newName] {
                    host.closeOverlay (*d);
                    finishRename (current, newName);
                });
                return;
            }

            host.closeOverlay (*d);
            finishRename (current, newName);
        };

        host.showOverlay (std::move (dialog));
    }

    void PresetBar::finishRename (const presets::Identity& current, const juce::String& newName)
    {
        if (const auto identity = library.rename (current, newName))
            processor.presetRenamed (*identity);
        else
            notify ("Preset not renamed", "Could not rename " + quoted (current.name) + ".");

        refresh();
    }

    void PresetBar::openDelete()
    {
        const auto current = processor.getPresetIdentity();

        if (! library.canSave (current))
            return;

        ask ("Delete preset", "Delete " + quoted (current.name) + "?", "Delete", [this, current] {
            // The sound stays loaded and the name keeps showing; Save then acts as Save As.
            if (! library.remove (current))
                notify ("Preset not deleted", "Could not delete " + quoted (current.name) + ".");

            refresh();
        });
    }

    void PresetBar::openImport()
    {
        chooser = std::make_unique<juce::FileChooser> ("Import presets",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
            "*" + presets::fileExtension);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
            [safe = juce::Component::SafePointer<PresetBar> (this)] (const juce::FileChooser& fc) {
                if (safe != nullptr)
                    safe->importFiles (fc.getResults());
            });
    }

    void PresetBar::importFiles (const juce::Array<juce::File>& files)
    {
        if (files.isEmpty())
            return;

        const auto summary = library.importFiles (files);
        auto text = countOf (summary.imported, "preset") + " imported";

        if (summary.skipped > 0)
            text << ", " << summary.skipped << " skipped. Skipped files are not Wave Rider presets";

        text << ".";

        if (summary.imported > 0)
            text << " They are at the top of the User list.";

        notify ("Import", text);
    }

    void PresetBar::openExport()
    {
        const auto current = processor.getPresetIdentity();
        const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                               .getChildFile (PresetLibrary::legalName (current.name) + presets::fileExtension);

        chooser = std::make_unique<juce::FileChooser> ("Export preset", start, "*" + presets::fileExtension);

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe = juce::Component::SafePointer<PresetBar> (this)] (const juce::FileChooser& fc) {
                const auto file = fc.getResult();

                if (safe != nullptr && file != juce::File())
                    safe->exportTo (file);
            });
    }

    void PresetBar::exportTo (const juce::File& file)
    {
        // The current sound under the current name, modified or not. The
        // current preset and its `*` stay as they are.
        const auto current = processor.getPresetIdentity();

        presets::Metadata metadata;
        metadata.name = current.name;
        metadata.author = library.getLastAuthor();

        if (current.source == presets::Source::user)
        {
            if (const auto stored = library.readMetadata (current))
            {
                metadata.author = stored->author;
                metadata.comment = stored->comment;
            }
        }

        if (! library.exportTo (file, *processor.createPresetXml (metadata)))
            notify ("Preset not exported", "Could not write " + file.getFullPathName() + ".");
    }

    void PresetBar::showPresetFolder()
    {
        if (library.createUserFolder())
            openFolder (library.getUserFolder());
        else
            notify ("Presets folder unavailable", "Could not create " + library.getUserFolder().getFullPathName() + ".");
    }

    //==============================================================================
    juce::PopupMenu PresetBar::createPresetMenu()
    {
        menuEntries = library.getAllPresets();
        const auto current = getShownIdentity();

        juce::PopupMenu menu;

        // Adds entry `i`; true if it is the current preset.
        const auto addEntry = [this, &current] (juce::PopupMenu& m, size_t i) {
            const auto& entry = menuEntries[i];
            const auto ticked = entry.identity.refersTo (current);

            juce::PopupMenu::Item item;
            item.itemID = (int) i + 1;
            item.text = entry.identity.name;
            item.isTicked = ticked;
            item.customComponent = new PresetMenuItem (entry.identity.name, entry.comment);
            m.addItem (std::move (item));
            return ticked;
        };

        // Adds the files of `folder`, then a submenu per subfolder, consuming
        // entries from `i` on. The library lists them in exactly that order.
        // True if the current preset is among them.
        std::function<bool (juce::PopupMenu&, const juce::String&, size_t&)> addFolder;
        addFolder = [this, &addEntry, &addFolder] (juce::PopupMenu& m, const juce::String& folder, size_t& i) {
            bool containsCurrent = false;

            while (i < menuEntries.size() && menuEntries[i].folder == folder)
                containsCurrent = addEntry (m, i++) || containsCurrent;

            const auto isBelow = [&folder] (const juce::String& f) {
                return folder.isEmpty() ? f.isNotEmpty() : f.startsWith (folder + "/");
            };

            while (i < menuEntries.size() && isBelow (menuEntries[i].folder))
            {
                const auto rest = folder.isEmpty() ? menuEntries[i].folder : menuEntries[i].folder.substring (folder.length() + 1);
                const auto child = rest.upToFirstOccurrenceOf ("/", false, false);
                const auto childFolder = folder.isEmpty() ? child : folder + "/" + child;

                juce::PopupMenu sub;
                const auto ticked = addFolder (sub, childFolder, i);
                m.addSubMenu (child, sub, true, juce::Image(), ticked);
                containsCurrent = containsCurrent || ticked;
            }

            return containsCurrent;
        };

        menu.addSectionHeader ("Factory");
        size_t i = 0;

        while (i < menuEntries.size() && menuEntries[i].identity.source == presets::Source::factory)
            addEntry (menu, i++);

        menu.addSectionHeader ("User");

        if (i == menuEntries.size())
            menu.addItem ((int) menuEntries.size() + 1, "No user presets yet", false);
        else
            addFolder (menu, {}, i);

        return menu;
    }

    void PresetBar::handlePresetMenuResult (int itemId)
    {
        const auto index = (size_t) (itemId - 1);

        if (itemId <= 0 || index >= menuEntries.size())
            return;

        load (menuEntries[index].identity);
    }

    juce::PopupMenu PresetBar::createMoreMenu()
    {
        const auto current = processor.getPresetIdentity();
        const auto available = library.isAvailable();
        const auto isUserFile = library.canSave (current);

        juce::PopupMenu menu;

        if (! available)
        {
            menu.addSectionHeader ("Presets folder unavailable");
            menu.addSeparator();
        }

        menu.addItem (saveAsItem, "Save As" + ellipsis);
        menu.addItem (renameItem, "Rename" + ellipsis, isUserFile);
        menu.addItem (deleteItem, "Delete" + ellipsis, isUserFile);
        menu.addSeparator();
        menu.addItem (importItem, "Import" + ellipsis);
        menu.addItem (exportItem, "Export" + ellipsis);
        menu.addItem (showFolderItem, "Show preset folder", available);
        menu.addSeparator();
        menu.addItem (initItem, presets::initName);
        return menu;
    }

    void PresetBar::handleMoreMenuResult (int itemId)
    {
        switch (itemId)
        {
            case saveAsItem: openSaveAs(); break;
            case renameItem: openRename(); break;
            case deleteItem: openDelete(); break;
            case importItem: openImport(); break;
            case exportItem: openExport(); break;
            case showFolderItem: showPresetFolder(); break;
            case initItem: loadInit(); break;
            default: break;
        }
    }

    void PresetBar::showPresetMenu()
    {
        auto menu = createPresetMenu();
        menu.setLookAndFeel (&getLookAndFeel());

        // The menu is a window of its own, which the editor's tooltip window
        // doesn't serve; this one shows the comments while the menu is open.
        menuTooltips = std::make_unique<juce::TooltipWindow> (nullptr, 500);
        menuTooltips->setLookAndFeel (&getLookAndFeel());

        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetComponent (&nameBox)
                                .withMinimumWidth (nameBox.getWidth())
                                .withDeletionCheck (*this),
            [safe = juce::Component::SafePointer<PresetBar> (this)] (int result) {
                if (safe == nullptr)
                    return;

                safe->menuTooltips.reset();
                safe->handlePresetMenuResult (result);
            });
    }

    void PresetBar::showMoreMenu()
    {
        auto menu = createMoreMenu();
        menu.setLookAndFeel (&getLookAndFeel());

        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetComponent (&moreButton)
                                .withDeletionCheck (*this),
            [safe = juce::Component::SafePointer<PresetBar> (this)] (int result) {
                if (safe != nullptr)
                    safe->handleMoreMenuResult (result);
            });
    }

    //==============================================================================
    void PresetBar::notify (const juce::String& title, const juce::String& message)
    {
        auto dialog = std::make_unique<MessageDialog> (title, message, "OK");
        auto* d = dialog.get();
        d->onConfirm = [this, d] { host.closeOverlay (*d); };
        host.showOverlay (std::move (dialog));
    }

    void PresetBar::ask (const juce::String& title, const juce::String& message, const juce::String& confirmText, std::function<void()> action)
    {
        auto dialog = std::make_unique<MessageDialog> (title, message, confirmText, "Cancel");
        auto* d = dialog.get();
        d->onCancel = [this, d] { host.closeOverlay (*d); };
        d->onConfirm = [this, d, action = std::move (action)] {
            host.closeOverlay (*d);
            action();
        };
        host.showOverlay (std::move (dialog));
    }
}
