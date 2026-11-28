/*  Wave Rider — factory and user preset library
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "PresetFile.h"
#include "PresetState.h"

#include <functional>

/*  Factory and user presets: listing, order, and the file operations of the
    librarian. Message thread only. It never touches parameters: it reads
    and writes preset XML, and the processor turns that into values.

    docs/presets.md is the contract (folders, order, behaviour);
    docs/architecture.md, "Presets", says how it is built.
*/
class PresetLibrary
{
public:
    struct Entry
    {
        presets::Identity identity;
        juce::String comment; // for the menu's tooltip
        juce::String folder; // user presets: relative subfolder with '/', empty at the top level
        juce::File file; // user presets only
    };

    struct ImportSummary
    {
        int imported = 0;
        int skipped = 0;
    };

    /** `rootFolder` is `<Documents>/Wave Rider`; `factoryPresets` are the
        texts of the factory .wrpreset files. */
    explicit PresetLibrary (juce::File rootFolder = defaultRootFolder(),
        const std::vector<juce::String>& factoryPresets = builtInFactoryPresets());

    /** `<Documents>/Wave Rider`, with the real home directory on macOS so
        that the sandboxed AUv3 uses the same folder as the other formats. */
    static juce::File defaultRootFolder();

    /** The texts of the presets compiled in from presets/factory/. */
    static std::vector<juce::String> builtInFactoryPresets();

    void setRootFolder (const juce::File& rootFolder);
    juce::File getRootFolder() const { return root; }
    juce::File getUserFolder() const { return root.getChildFile ("Presets"); }
    juce::File getSettingsFile() const { return root.getChildFile ("settings.xml"); }

    /** False if the user folder can't be created or written. Creates nothing. */
    bool isAvailable() const;

    /** Creates the user folder if needed. False if that fails. */
    bool createUserFolder() const;

    /** Moving a file to the OS trash. Tests replace it so that they don't
        fill the real trash. Returns false if the file was not moved. */
    std::function<bool (const juce::File&)> moveToTrash = [] (const juce::File& f) { return f.moveToTrash(); };

    //==============================================================================
    // Listing. Every call that involves user presets rescans the folder.

    const std::vector<Entry>& getFactoryPresets() const { return factory; }

    /** User presets in menu order, files that aren't presets left out. */
    std::vector<Entry> getUserPresets() const;

    /** Factory then user presets, in the order of presets.md, "Order". */
    std::vector<Entry> getAllPresets() const;

    /** The existing user subfolders, relative with '/', in menu order. */
    juce::StringArray getUserSubfolders() const;

    std::optional<Entry> find (const presets::Identity& identity) const;

    /** The preset `delta` steps (+1 or -1) from `current`, wrapping around.
        If `current` is not in the list, +1 gives Init and -1 the last. */
    std::optional<Entry> step (const presets::Identity& current, int delta) const;

    //==============================================================================
    // Reading

    /** The preset element of an entry, or nullptr if it is gone or broken. */
    std::unique_ptr<juce::XmlElement> read (const presets::Identity& identity) const;

    std::optional<presets::Metadata> readMetadata (const presets::Identity& identity) const;

    //==============================================================================
    // Writing. `preset` is a WaveRiderPreset element with the values to save.

    /** True if Save can overwrite the current preset: a user preset whose
        file still exists. Otherwise Save acts as Save As. */
    bool canSave (const presets::Identity& current) const;

    /** Overwrites the current user preset, keeping the author and comment
        in its file. */
    bool save (const presets::Identity& current, const juce::XmlElement& preset) const;

    /** The file Save As would write; `folder` is a relative subfolder. */
    juce::File fileFor (const juce::String& name, const juce::String& folder) const;

    /** The name a preset gets from what was typed: legal for a file name. */
    static juce::String legalName (const juce::String& typed);

    /** True if Save As with this name and folder would replace a file. */
    bool wouldReplace (const juce::String& name, const juce::String& folder) const;

    /** Writes `preset` as `name` into `folder` (which must exist; empty is
        the top level), replacing any file of that name. The name, author
        and comment attributes are set from the arguments, and lastAuthor
        is updated. Returns the new preset's identity. */
    std::optional<presets::Identity> saveAs (const juce::XmlElement& preset,
        const juce::String& name,
        const juce::String& author,
        const juce::String& comment,
        const juce::String& folder);

    /** True if renaming `current` to `newName` would replace another file. */
    bool renameWouldReplace (const presets::Identity& current, const juce::String& newName) const;

    /** Renames a user preset's file and its name attribute, replacing any
        file of the new name. Returns the new identity. */
    std::optional<presets::Identity> rename (const presets::Identity& current, const juce::String& newName) const;

    /** Moves a user preset to the trash, or deletes it where there is none. */
    bool remove (const presets::Identity& current) const;

    /** Copies preset files into the top level of the user folder, named by
        their name attribute, with " (2)", " (3)" ... if the name is taken.
        Files that aren't presets are skipped. Nothing is replaced. */
    ImportSummary importFiles (const juce::Array<juce::File>& files) const;

    /** Writes `preset` to any file, adding the extension if it has none. */
    bool exportTo (const juce::File& file, const juce::XmlElement& preset) const;

    //==============================================================================
    // Settings shared by all formats and hosts, in settings.xml.

    juce::String getLastAuthor() const;
    bool setLastAuthor (const juce::String& author) const;

private:
    void scan (const juce::File& folder, const juce::String& relative, std::vector<Entry>& out) const;
    void scanFolders (const juce::File& folder, const juce::String& relative, juce::StringArray& out) const;
    juce::File fileOf (const presets::Identity& identity) const;
    bool isInsideUserFolder (const juce::File& file) const;
    juce::String relativePath (const juce::File& file) const;

    juce::File root;
    std::vector<Entry> factory;
    std::vector<std::unique_ptr<juce::XmlElement>> factoryXml; // same order as `factory`

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetLibrary)
};
