/*  Wave Rider — factory and user preset library
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PresetLibrary.h"

#include "FactoryPresets.h"

#if JUCE_MAC
    #include <pwd.h>
    #include <unistd.h>
#endif

namespace
{
    using presets::Identity;
    using presets::Source;

    const juce::String settingsTag { "WaveRiderSettings" };
    const juce::Identifier lastAuthorAttr { "lastAuthor" };
    const juce::Identifier nameAttr { "name" };
    const juce::Identifier authorAttr { "author" };
    const juce::Identifier commentAttr { "comment" };

    bool naturalLess (const juce::String& a, const juce::String& b)
    {
        return a.compareNatural (b, false) < 0;
    }

    void sortNaturally (juce::Array<juce::File>& files)
    {
        std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) {
            return naturalLess (a.getFileNameWithoutExtension(), b.getFileNameWithoutExtension());
        });
    }

    /** Lists the visible files or folders in a folder, in natural order. On
        Windows, JUCE's ignoreHiddenFiles goes by the hidden attribute only, so
        names that start with "." are skipped here too, as on macOS and Linux. */
    juce::Array<juce::File> visibleChildren (const juce::File& folder, int whatToLookFor, const juce::String& wildcard)
    {
        auto children = folder.findChildFiles (whatToLookFor | juce::File::ignoreHiddenFiles,
            false,
            wildcard,
            juce::File::FollowSymlinks::noCycles);
        children.removeIf ([] (const juce::File& f) { return f.getFileName().startsWithChar ('.'); });
        sortNaturally (children);
        return children;
    }
}

PresetLibrary::PresetLibrary (juce::File rootFolder, const std::vector<juce::String>& factoryPresets)
    : root (std::move (rootFolder))
{
    struct Parsed
    {
        Entry entry;
        std::unique_ptr<juce::XmlElement> xml;
    };

    std::vector<Parsed> parsed;

    for (const auto& text : factoryPresets)
    {
        auto xml = juce::parseXML (text);

        if (xml == nullptr || ! presets::isPreset (*xml))
        {
            jassertfalse; // a broken file in presets/factory/
            continue;
        }

        const auto metadata = presets::readMetadata (*xml);
        parsed.push_back ({ Entry { Identity::factory (metadata->name), metadata->comment, {}, {} }, std::move (xml) });
    }

    // Init first, then the rest alphabetically.
    std::stable_sort (parsed.begin(), parsed.end(), [] (const Parsed& a, const Parsed& b) {
        const auto aInit = a.entry.identity.name == presets::initName;
        const auto bInit = b.entry.identity.name == presets::initName;

        if (aInit != bInit)
            return aInit;

        return naturalLess (a.entry.identity.name, b.entry.identity.name);
    });

    for (auto& p : parsed)
    {
        factory.push_back (p.entry);
        factoryXml.push_back (std::move (p.xml));
    }
}

juce::File PresetLibrary::defaultRootFolder()
{
#if JUCE_MAC
    // Inside the AUv3 sandbox, userDocumentsDirectory is the container's own
    // Documents. The real home keeps every format on the same folder.
    if (const auto* entry = getpwuid (getuid()); entry != nullptr && entry->pw_dir != nullptr)
        return juce::File (juce::String::fromUTF8 (entry->pw_dir)).getChildFile ("Documents").getChildFile ("Wave Rider");
#endif

    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Wave Rider");
}

std::vector<juce::String> PresetLibrary::builtInFactoryPresets()
{
    std::vector<juce::String> texts;

    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;

        if (const auto* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size))
            texts.push_back (juce::String::fromUTF8 (data, size));
    }

    return texts;
}

void PresetLibrary::setRootFolder (const juce::File& rootFolder)
{
    root = rootFolder;
}

bool PresetLibrary::isAvailable() const
{
    auto folder = getUserFolder();

    while (! folder.exists())
    {
        const auto parent = folder.getParentDirectory();

        if (parent == folder)
            return false;

        folder = parent;
    }

    return folder.isDirectory() && folder.hasWriteAccess();
}

bool PresetLibrary::createUserFolder() const
{
    return getUserFolder().createDirectory().wasOk() && getUserFolder().isDirectory();
}

//==============================================================================
void PresetLibrary::scan (const juce::File& folder, const juce::String& relative, std::vector<Entry>& out) const
{
    const auto files = visibleChildren (folder, juce::File::findFiles, "*" + presets::fileExtension);

    for (const auto& file : files)
    {
        const auto xml = presets::readFile (file);

        if (xml == nullptr || ! presets::isPreset (*xml))
            continue;

        const auto name = file.getFileNameWithoutExtension();
        out.push_back ({ Identity::user (name, relative + file.getFileName()),
            xml->getStringAttribute (commentAttr),
            relative.trimCharactersAtEnd ("/"),
            file });
    }

    const auto folders = visibleChildren (folder, juce::File::findDirectories, "*");

    for (const auto& sub : folders)
        scan (sub, relative + sub.getFileName() + "/", out);
}

void PresetLibrary::scanFolders (const juce::File& folder, const juce::String& relative, juce::StringArray& out) const
{
    const auto folders = visibleChildren (folder, juce::File::findDirectories, "*");

    for (const auto& sub : folders)
    {
        const auto path = relative + sub.getFileName();
        out.add (path);
        scanFolders (sub, path + "/", out);
    }
}

std::vector<PresetLibrary::Entry> PresetLibrary::getUserPresets() const
{
    std::vector<Entry> entries;

    if (getUserFolder().isDirectory())
        scan (getUserFolder(), {}, entries);

    return entries;
}

std::vector<PresetLibrary::Entry> PresetLibrary::getAllPresets() const
{
    auto entries = factory;
    auto user = getUserPresets();
    entries.insert (entries.end(), user.begin(), user.end());
    return entries;
}

juce::StringArray PresetLibrary::getUserSubfolders() const
{
    juce::StringArray folders;

    if (getUserFolder().isDirectory())
        scanFolders (getUserFolder(), {}, folders);

    return folders;
}

std::optional<PresetLibrary::Entry> PresetLibrary::find (const Identity& identity) const
{
    const auto entries = identity.source == Source::factory ? factory : getUserPresets();

    for (const auto& entry : entries)
        if (entry.identity.refersTo (identity))
            return entry;

    return std::nullopt;
}

std::optional<PresetLibrary::Entry> PresetLibrary::step (const Identity& current, int delta) const
{
    const auto entries = getAllPresets();

    if (entries.empty())
        return std::nullopt;

    const auto size = (int) entries.size();

    for (int i = 0; i < size; ++i)
        if (entries[(size_t) i].identity.refersTo (current))
            return entries[(size_t) (((i + delta) % size + size) % size)];

    return delta >= 0 ? entries.front() : entries.back();
}

//==============================================================================
juce::File PresetLibrary::fileOf (const Identity& identity) const
{
    if (identity.source != Source::user || identity.path.isEmpty())
        return {};

    const auto file = getUserFolder().getChildFile (identity.path);
    return isInsideUserFolder (file) ? file : juce::File();
}

bool PresetLibrary::isInsideUserFolder (const juce::File& file) const
{
    return file.isAChildOf (getUserFolder());
}

juce::String PresetLibrary::relativePath (const juce::File& file) const
{
    return file.getRelativePathFrom (getUserFolder()).replaceCharacter ('\\', '/');
}

std::unique_ptr<juce::XmlElement> PresetLibrary::read (const Identity& identity) const
{
    if (identity.source == Source::factory)
    {
        for (size_t i = 0; i < factory.size(); ++i)
            if (factory[i].identity.refersTo (identity))
                return std::make_unique<juce::XmlElement> (*factoryXml[i]);

        return nullptr;
    }

    const auto file = fileOf (identity);

    if (file == juce::File())
        return nullptr;

    auto xml = presets::readFile (file);

    if (xml == nullptr || ! presets::isPreset (*xml))
        return nullptr;

    return xml;
}

std::optional<presets::Metadata> PresetLibrary::readMetadata (const Identity& identity) const
{
    if (const auto xml = read (identity))
        return presets::readMetadata (*xml);

    return std::nullopt;
}

//==============================================================================
bool PresetLibrary::canSave (const Identity& current) const
{
    return current.source == Source::user && fileOf (current).existsAsFile();
}

bool PresetLibrary::save (const Identity& current, const juce::XmlElement& preset) const
{
    if (! canSave (current) || ! presets::isPreset (preset))
        return false;

    const auto file = fileOf (current);
    juce::XmlElement copy (preset);
    copy.setAttribute (nameAttr, current.name);

    if (const auto existing = presets::readFile (file); existing != nullptr && presets::isPreset (*existing))
    {
        copy.setAttribute (authorAttr, existing->getStringAttribute (authorAttr));
        copy.setAttribute (commentAttr, existing->getStringAttribute (commentAttr));
    }

    return presets::writeFile (file, copy);
}

juce::String PresetLibrary::legalName (const juce::String& typed)
{
    // A leading dot would make a hidden file, which the scan leaves out.
    return juce::File::createLegalFileName (typed.trim()).trim().trimCharactersAtStart (".").trim();
}

juce::File PresetLibrary::fileFor (const juce::String& name, const juce::String& folder) const
{
    const auto legal = legalName (name);

    if (legal.isEmpty())
        return {};

    const auto dir = folder.isEmpty() ? getUserFolder() : getUserFolder().getChildFile (folder);
    const auto file = dir.getChildFile (legal + presets::fileExtension);
    return isInsideUserFolder (file) ? file : juce::File();
}

bool PresetLibrary::wouldReplace (const juce::String& name, const juce::String& folder) const
{
    const auto file = fileFor (name, folder);
    return file != juce::File() && file.exists();
}

std::optional<Identity> PresetLibrary::saveAs (const juce::XmlElement& preset,
    const juce::String& name,
    const juce::String& author,
    const juce::String& comment,
    const juce::String& folder)
{
    const auto file = fileFor (name, folder);

    if (file == juce::File() || ! presets::isPreset (preset))
        return std::nullopt;

    // The plugin never creates subfolders; only the top level is made here.
    if (folder.isNotEmpty() && ! file.getParentDirectory().isDirectory())
        return std::nullopt;

    if (! createUserFolder())
        return std::nullopt;

    const auto legal = legalName (name);
    juce::XmlElement copy (preset);
    copy.setAttribute (nameAttr, legal);
    copy.setAttribute (authorAttr, author);
    copy.setAttribute (commentAttr, comment);

    if (! presets::writeFile (file, copy))
        return std::nullopt;

    setLastAuthor (author);
    return Identity::user (legal, relativePath (file));
}

bool PresetLibrary::renameWouldReplace (const Identity& current, const juce::String& newName) const
{
    const auto file = fileOf (current);
    const auto legal = legalName (newName);

    if (file == juce::File() || legal.isEmpty())
        return false;

    const auto target = file.getSiblingFile (legal + presets::fileExtension);
    return target != file && target.exists();
}

std::optional<Identity> PresetLibrary::rename (const Identity& current, const juce::String& newName) const
{
    const auto file = fileOf (current);
    const auto legal = legalName (newName);

    if (file == juce::File() || ! file.existsAsFile() || legal.isEmpty())
        return std::nullopt;

    auto xml = presets::readFile (file);

    if (xml == nullptr || ! presets::isPreset (*xml))
        return std::nullopt;

    xml->setAttribute (nameAttr, legal);

    // moveFileTo replaces an existing target, and on a case-insensitive
    // file system it handles a rename that only changes the case.
    const auto target = file.getSiblingFile (legal + presets::fileExtension);

    if (! file.moveFileTo (target))
        return std::nullopt;

    presets::writeFile (target, *xml);
    return Identity::user (legal, relativePath (target));
}

bool PresetLibrary::remove (const Identity& current) const
{
    const auto file = fileOf (current);

    if (file == juce::File() || ! file.existsAsFile())
        return false;

    if (! moveToTrash (file) || file.exists())
        file.deleteFile();

    return ! file.exists();
}

PresetLibrary::ImportSummary PresetLibrary::importFiles (const juce::Array<juce::File>& files) const
{
    ImportSummary summary;

    for (const auto& source : files)
    {
        const auto xml = presets::readFile (source);

        if (xml == nullptr || ! presets::isPreset (*xml) || ! createUserFolder())
        {
            ++summary.skipped;
            continue;
        }

        auto name = legalName (xml->getStringAttribute (nameAttr));

        if (name.isEmpty())
            name = legalName (source.getFileNameWithoutExtension());

        if (name.isEmpty())
            name = "Imported";

        auto target = getUserFolder().getChildFile (name + presets::fileExtension);

        for (int n = 2; target.exists(); ++n)
            target = getUserFolder().getChildFile (name + " (" + juce::String (n) + ")" + presets::fileExtension);

        if (source.copyFileTo (target))
            ++summary.imported;
        else
            ++summary.skipped;
    }

    return summary;
}

bool PresetLibrary::exportTo (const juce::File& file, const juce::XmlElement& preset) const
{
    if (file == juce::File() || ! presets::isPreset (preset))
        return false;

    const auto target = file.hasFileExtension ("") ? file.withFileExtension (presets::fileExtension) : file;
    return presets::writeFile (target, preset);
}

//==============================================================================
juce::String PresetLibrary::getLastAuthor() const
{
    if (const auto xml = juce::parseXML (getSettingsFile()); xml != nullptr && xml->hasTagName (settingsTag))
        return xml->getStringAttribute (lastAuthorAttr);

    return {};
}

bool PresetLibrary::setLastAuthor (const juce::String& author) const
{
    if (! root.createDirectory().wasOk())
        return false;

    // Keep any other settings a later version may have written.
    auto xml = juce::parseXML (getSettingsFile());

    if (xml == nullptr || ! xml->hasTagName (settingsTag))
        xml = std::make_unique<juce::XmlElement> (settingsTag);

    xml->setAttribute (lastAuthorAttr, author);
    return xml->writeTo (getSettingsFile());
}
