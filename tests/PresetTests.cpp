/*  Wave Rider — tests for the preset file format
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <PluginProcessor.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <presets/PresetFile.h>
#include <presets/PresetLibrary.h>
#include <presets/PresetState.h>

#include <cstring>
#include <map>

// Preset files and the library: docs/presets.md and docs/architecture.md, "Presets".

namespace
{
    using presets::Identity;

    constexpr int numPresetParameters = 102; // every parameter except bypass

    presets::Metadata meta (const juce::String& name = {}, const juce::String& author = {}, const juce::String& comment = {})
    {
        presets::Metadata m;
        m.name = name;
        m.author = author;
        m.comment = comment;
        return m;
    }

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    float getParam (PluginProcessor& plugin, const juce::String& paramId)
    {
        return plugin.apvts.getRawParameterValue (paramId)->load();
    }

    juce::MemoryBlock stateOf (PluginProcessor& plugin)
    {
        juce::MemoryBlock data;
        plugin.getStateInformation (data);
        return data;
    }

    void restore (PluginProcessor& plugin, const juce::MemoryBlock& data)
    {
        plugin.setStateInformation (data.getData(), (int) data.getSize());
    }

    std::map<juce::String, float> rawValues (PluginProcessor& plugin)
    {
        std::map<juce::String, float> values;

        for (auto* p : plugin.getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                values[withId->paramID] = getParam (plugin, withId->paramID);

        return values;
    }

    /** JUCE's range mapping works in floats and doesn't always round-trip in
        the last bit, for presets as for sessions. Values count as the same
        within this, in normalised terms (as in the Randomiser undo test). */
    constexpr float normalisedTolerance = 1.0e-6f;

    /** The largest normalised difference between two instances, and where. */
    std::pair<float, juce::String> largestDifference (PluginProcessor& a, PluginProcessor& b)
    {
        std::pair<float, juce::String> worst { 0.0f, {} };

        for (auto* p : a.getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            {
                // Through the raw values: a bool set to 0.49 reads 0.49 from
                // getValue(), but it is off.
                auto* ranged = a.apvts.getParameter (withId->paramID);
                const auto difference = std::abs (ranged->convertTo0to1 (getParam (a, withId->paramID))
                                                  - ranged->convertTo0to1 (getParam (b, withId->paramID)));

                if (difference > worst.first)
                    worst = { difference, withId->paramID };
            }

        return worst;
    }

    void checkSameSound (PluginProcessor& a, PluginProcessor& b)
    {
        const auto [difference, where] = largestDifference (a, b);
        INFO (where << " differs by " << difference);
        CHECK (difference <= normalisedTolerance);
    }

    /** Every parameter, bypass included, at a random legal value. */
    void randomiseAll (PluginProcessor& plugin, juce::Random& random)
    {
        for (auto* p : plugin.getParameters())
            p->setValueNotifyingHost (random.nextFloat());
    }

    juce::String presetText (const juce::String& name, const juce::String& body = {}, const juce::String& comment = {})
    {
        return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<WaveRiderPreset presetVersion=\"1\" stateVersion=\"" + juce::String (PluginProcessor::stateVersion) + "\" name=\""
               + name + "\" author=\"Test\" comment=\"" + comment + "\">" + body + "</WaveRiderPreset>\n";
    }

    std::unique_ptr<juce::XmlElement> presetXml (const juce::String& body)
    {
        auto xml = juce::parseXML (presetText ("Test", body));
        REQUIRE (xml != nullptr);
        return xml;
    }

    /** A temporary `<Documents>/Wave Rider`, removed afterwards. */
    struct TempRoot
    {
        TempRoot()
        {
            folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getNonexistentChildFile ("WaveRiderPresetTests", {});
            REQUIRE (folder.createDirectory().wasOk());
        }

        ~TempRoot() { folder.deleteRecursively(); }

        juce::File presets() const { return folder.getChildFile ("Presets"); }

        juce::File write (const juce::String& relative, const juce::String& text) const
        {
            const auto file = presets().getChildFile (relative);
            REQUIRE (file.getParentDirectory().createDirectory().wasOk());
            REQUIRE (file.replaceWithText (text));
            return file;
        }

        juce::File folder;
    };

    /** A library on a temporary root whose trash is a folder of its own. */
    struct TestLibrary
    {
        explicit TestLibrary (std::vector<juce::String> factory = { presetText ("Init") })
            : library (root.folder, factory)
        {
            library.moveToTrash = [this] (const juce::File& f) {
                trashed.add (f.getFileName());
                return f.moveFileTo (root.folder.getChildFile ("Trash").getChildFile (f.getFileName()));
            };
            REQUIRE (root.folder.getChildFile ("Trash").createDirectory().wasOk());
        }

        TempRoot root;
        PresetLibrary library;
        juce::StringArray trashed;
    };

    juce::StringArray namesOf (const std::vector<PresetLibrary::Entry>& entries)
    {
        juce::StringArray names;

        for (const auto& e : entries)
            names.add (e.identity.source == presets::Source::user ? e.identity.path : e.identity.name);

        return names;
    }
}

//==============================================================================
TEST_CASE ("A preset holds every parameter except bypass in layout order", "[presets]")
{
    PluginProcessor plugin;
    const auto& list = plugin.getPresetParameters();

    REQUIRE ((int) list.size() == numPresetParameters);

    size_t i = 0;

    for (auto* p : plugin.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        REQUIRE (ranged != nullptr);

        if (ranged->paramID == params::id::bypass)
            continue;

        CHECK (list[i++] == ranged);
    }

    const auto xml = plugin.createPresetXml (meta ("Name", "Author", "Comment"));
    CHECK (xml->getNumChildElements() == numPresetParameters);
    CHECK (xml->getFirstChildElement()->getStringAttribute ("id") == params::id::inputGainDb);
    CHECK (xml->getStringAttribute ("pluginVersion") == VERSION);
    CHECK (xml->getIntAttribute ("stateVersion") == PluginProcessor::stateVersion);
    CHECK (xml->getIntAttribute ("presetVersion") == presets::presetVersion);
}

TEST_CASE ("Preset values are written as short text that reads back exactly", "[presets]")
{
    CHECK (presets::formatValue (0.0f) == "0");
    CHECK (presets::formatValue (-0.0f) == "0");
    CHECK (presets::formatValue (20000.0f) == "20000");
    CHECK (presets::formatValue (0.15f) == "0.15");
    CHECK (presets::formatValue (-3.0f) == "-3");
    CHECK (presets::formatValue (1.0e-5f).containsOnly ("0123456789.e-"));

    juce::Random random (11);

    for (int i = 0; i < 100000; ++i)
    {
        // Random bit patterns over a wide range of magnitudes, finite only.
        auto bits = (juce::uint32) random.nextInt();
        float value;
        std::memcpy (&value, &bits, sizeof (value));

        if (! std::isfinite (value))
            continue;

        const auto text = presets::formatValue (value);
        const auto parsed = presets::parseValue (text);
        INFO (text);
        REQUIRE (parsed.has_value());
        REQUIRE (juce::exactlyEqual (*parsed, value));
        REQUIRE_FALSE (text.containsChar (','));
    }

    CHECK_FALSE (presets::parseValue ("nan").has_value());
    CHECK_FALSE (presets::parseValue ("inf").has_value());
    CHECK_FALSE (presets::parseValue ("-inf").has_value());
    CHECK_FALSE (presets::parseValue ("1e999").has_value());
    CHECK_FALSE (presets::parseValue ("").has_value());
    CHECK_FALSE (presets::parseValue ("abc").has_value());
    CHECK_FALSE (presets::parseValue ("1.5x").has_value());
    CHECK_FALSE (presets::parseValue ("1,5").has_value());
    CHECK_FALSE (presets::parseValue (".").has_value());
    CHECK_FALSE (presets::parseValue ("0x10").has_value());
    CHECK (*presets::parseValue (" -2.5 ") == -2.5f);
    CHECK (*presets::parseValue ("+.5e1") == 5.0f);
}

TEST_CASE ("Writing then parsing a preset gives back every value exactly", "[presets]")
{
    PluginProcessor plugin;
    const auto& list = plugin.getPresetParameters();

    for (int seed = 0; seed < 200; ++seed)
    {
        CAPTURE (seed);
        juce::Random random (seed);
        randomiseAll (plugin, random);

        const auto xml = plugin.createPresetXml (meta ("Round Trip", "Me", "A \"quoted\" & <odd> comment"));

        // Through the text of a file, as on disk.
        const auto reread = juce::parseXML (presets::toText (*xml));
        REQUIRE (reread != nullptr);
        const auto preset = presets::parse (*reread, list);
        REQUIRE (preset.has_value());

        CHECK (preset->metadata.name == "Round Trip");
        CHECK (preset->metadata.author == "Me");
        CHECK (preset->metadata.comment == "A \"quoted\" & <odd> comment");
        CHECK (preset->metadata.pluginVersion == VERSION);
        REQUIRE (preset->values.size() == list.size());

        // Each parsed value is the value written, within the range mapping's
        // precision.
        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto written = getParam (plugin, list[i]->paramID);
            INFO (list[i]->paramID << " = " << presets::formatValue (*list[i], written));
            REQUIRE (std::abs (list[i]->convertTo0to1 (preset->values[i]) - list[i]->convertTo0to1 (written)) <= normalisedTolerance);
        }

        // Loaded into a fresh instance, the parameters hold the same values,
        // bypass apart.
        PluginProcessor fresh;
        REQUIRE (fresh.loadPreset (*reread, Identity::factory ("Round Trip")));
        setParam (fresh, params::id::bypass, getParam (plugin, params::id::bypass));
        const auto [difference, where] = largestDifference (plugin, fresh);
        INFO (where << " differs by " << difference);
        REQUIRE (difference <= normalisedTolerance);
    }
}

TEST_CASE ("Missing unknown out-of-range and broken values follow the loading rules", "[presets]")
{
    PluginProcessor plugin;
    const auto& list = plugin.getPresetParameters();

    const auto preset = presets::parse (*presetXml (
                                            "<p id=\"inputGainDb\" v=\"6\"/>"
                                            "<p id=\"someFutureParameter\" v=\"3\"/>"
                                            "<p id=\"outputGainDb\" v=\"1000\"/>"
                                            "<p id=\"mix\" v=\"-5\"/>"
                                            "<p id=\"glideMs\" v=\"nan\"/>"
                                            "<p id=\"preFilterHz\" v=\"inf\"/>"
                                            "<p id=\"envSustain\" v=\"lots\"/>"
                                            "<p id=\"polyDegree\" v=\"4.6\"/>"
                                            "<p id=\"lfo1Shape\" v=\"99\"/>"
                                            "<p id=\"slot2On\" v=\"0.7\"/>"
                                            "<p id=\"slot3On\"/>"),
        list);
    REQUIRE (preset.has_value());
    REQUIRE ((int) preset->values.size() == numPresetParameters);

    std::map<juce::String, float> values;

    for (size_t i = 0; i < list.size(); ++i)
        values[list[i]->paramID] = preset->values[i];

    auto defaultOf = [&] (const juce::String& id) { return presets::defaultRealValue (*plugin.apvts.getParameter (id)); };
    auto rangeOf = [&] (const juce::String& id) { return plugin.apvts.getParameter (id)->getNormalisableRange(); };

    CHECK (values["inputGainDb"] == 6.0f);
    CHECK (values["outputGainDb"] == rangeOf ("outputGainDb").end); // clamped
    CHECK (values["mix"] == rangeOf ("mix").start); // clamped
    CHECK (values["glideMs"] == defaultOf ("glideMs")); // not finite
    CHECK (values["preFilterHz"] == defaultOf ("preFilterHz")); // not finite
    CHECK (values["envSustain"] == defaultOf ("envSustain")); // not a number
    CHECK (values["polyDegree"] == 5.0f); // rounded
    CHECK (values["lfo1Shape"] == rangeOf ("lfo1Shape").end); // clamped choice index
    CHECK (values["slot2On"] == 1.0f); // rounded bool
    CHECK (values["slot3On"] == defaultOf ("slot3On")); // no value at all

    // Everything not in the file has its default.
    for (auto* p : list)
    {
        static const juce::StringArray given { "inputGainDb", "outputGainDb", "mix", "polyDegree", "lfo1Shape", "slot2On" };

        if (! given.contains (p->paramID))
        {
            INFO (p->paramID);
            CHECK (values[p->paramID] == presets::defaultRealValue (*p));
        }
    }
}

TEST_CASE ("Bypass is never written or read", "[presets]")
{
    PluginProcessor plugin;
    setParam (plugin, params::id::bypass, 1.0f);

    const auto xml = plugin.createPresetXml (meta ("B"));

    for (auto* p : xml->getChildIterator())
        CHECK (p->getStringAttribute ("id") != params::id::bypass);

    setParam (plugin, params::id::bypass, 0.0f);
    REQUIRE (plugin.loadPreset (*presetXml ("<p id=\"bypass\" v=\"1\"/>"), Identity::factory ("B")));
    CHECK (getParam (plugin, params::id::bypass) == 0.0f);

    setParam (plugin, params::id::bypass, 1.0f);
    REQUIRE (plugin.loadPreset (*presetXml ("<p id=\"bypass\" v=\"0\"/>"), Identity::factory ("B")));
    CHECK (getParam (plugin, params::id::bypass) == 1.0f);
}

TEST_CASE ("A file that is not a preset is rejected and changes nothing", "[presets]")
{
    PluginProcessor plugin;
    setParam (plugin, "inputGainDb", 3.0f);
    setParam (plugin, "mix", 40.0f);
    REQUIRE (plugin.isPresetModified());
    const auto before = rawValues (plugin);
    const auto identity = plugin.getPresetIdentity();

    const auto foreign = juce::parseXML ("<WaveRiderState><p id=\"inputGainDb\" v=\"-10\"/></WaveRiderState>");
    REQUIRE (foreign != nullptr);
    CHECK_FALSE (presets::parse (*foreign, plugin.getPresetParameters()).has_value());
    CHECK_FALSE (presets::readMetadata (*foreign).has_value());
    CHECK_FALSE (plugin.loadPreset (*foreign, Identity::factory ("Foreign")));

    // A file that is not XML at all, through the library.
    TestLibrary t;
    plugin.presetLibrary.setRootFolder (t.root.folder);
    t.root.write ("Broken.wrpreset", "this is not xml");
    CHECK_FALSE (plugin.loadPreset (Identity::user ("Broken", "Broken.wrpreset")));
    CHECK_FALSE (plugin.loadPreset (Identity::user ("Gone", "Gone.wrpreset")));

    CHECK (rawValues (plugin) == before);
    CHECK (plugin.getPresetIdentity() == identity);
    CHECK (plugin.isPresetModified());
}

TEST_CASE ("The factory Init preset is the defaults", "[presets]")
{
    PluginProcessor plugin;
    const auto& list = plugin.getPresetParameters();
    const PresetLibrary library;

    REQUIRE_FALSE (library.getFactoryPresets().empty());
    CHECK (library.getFactoryPresets().front().identity == Identity::factory ("Init"));

    const auto xml = library.read (Identity::factory ("Init"));
    REQUIRE (xml != nullptr);

    const auto metadata = presets::readMetadata (*xml);
    CHECK (metadata->name == "Init");
    CHECK (metadata->author == "Sgorpi");
    CHECK (metadata->comment == "Start here.");

    // Complete, in layout order, and equal to the parameters' defaults.
    REQUIRE (xml->getNumChildElements() == numPresetParameters);
    size_t i = 0;

    for (auto* p : xml->getChildIterator())
    {
        INFO (p->getStringAttribute ("id"));
        CHECK (p->getStringAttribute ("id") == list[i]->paramID);
        CHECK (std::abs (list[i]->convertTo0to1 (*presets::parseValue (p->getStringAttribute ("v"))) - list[i]->getDefaultValue())
               <= normalisedTolerance);
        ++i;
    }

    // A new instance is Init, unmodified, and loading Init changes nothing.
    CHECK (plugin.getPresetIdentity() == Identity::factory ("Init"));
    CHECK_FALSE (plugin.isPresetModified());

    setParam (plugin, "mix", 10.0f);
    REQUIRE (plugin.loadInit());
    PluginProcessor untouched;
    checkSameSound (plugin, untouched);
    CHECK_FALSE (plugin.isPresetModified());
}

// Init.wrpreset and the rest of the factory set are written by
// "Write the factory presets" in FactoryPresetTests.cpp.

//==============================================================================
TEST_CASE ("Presets are listed and stepped through in order", "[presets][library]")
{
    TestLibrary t ({ presetText ("Flange 10"), presetText ("flange 2"), presetText ("Init"), presetText ("Alpha", {}, "First") });

    for (const auto* path : { "Preset 10.wrpreset", "b.wrpreset", "Preset 9.wrpreset", "A.wrpreset",
             "Bass/Gnarly.wrpreset", "Bass/Deep/Sub.wrpreset", "ambient/Pad.wrpreset" })
        t.root.write (path, presetText ("ignored, the file name counts", {}, juce::String (path) + " comment"));

    t.root.write ("Junk.wrpreset", "not xml");
    t.root.write ("Other.wrpreset", "<SomethingElse/>");
    t.root.write ("notes.txt", presetText ("Notes"));
    t.root.write (".Hidden.wrpreset", presetText ("Hidden"));
    REQUIRE (t.root.presets().getChildFile ("Empty").createDirectory().wasOk());

    const juce::StringArray expected { "Init", "Alpha", "flange 2", "Flange 10",
        "A.wrpreset", "b.wrpreset", "Preset 9.wrpreset", "Preset 10.wrpreset",
        "ambient/Pad.wrpreset", "Bass/Gnarly.wrpreset", "Bass/Deep/Sub.wrpreset" };

    const auto all = t.library.getAllPresets();
    CHECK (namesOf (all) == expected);

    // Names, folders and comments.
    CHECK (all[4].identity == Identity::user ("A", "A.wrpreset"));
    CHECK (all[4].folder.isEmpty());
    CHECK (all[10].identity.name == "Sub");
    CHECK (all[10].folder == "Bass/Deep");
    CHECK (all[10].comment == "Bass/Deep/Sub.wrpreset comment");
    CHECK (all[1].comment == "First");
    CHECK (t.library.getUserSubfolders() == juce::StringArray { "ambient", "Bass", "Bass/Deep", "Empty" });

    // Forwards through the whole list and around.
    auto current = Identity::factory ("Init");

    for (int i = 1; i <= expected.size(); ++i)
    {
        const auto next = t.library.step (current, +1);
        REQUIRE (next.has_value());
        CHECK (namesOf ({ *next })[0] == expected[i % expected.size()]);
        current = next->identity;
    }

    // And backwards.
    for (int i = expected.size() - 1; i >= 0; --i)
    {
        const auto previous = t.library.step (current, -1);
        REQUIRE (previous.has_value());
        CHECK (namesOf ({ *previous })[0] == expected[i]);
        current = previous->identity;
    }

    // A current preset that isn't in the list.
    const auto gone = Identity::user ("Gone", "Gone.wrpreset");
    CHECK (t.library.step (gone, +1)->identity == Identity::factory ("Init"));
    CHECK (t.library.step (gone, -1)->identity.path == "Bass/Deep/Sub.wrpreset");
    CHECK (t.library.step ({ presets::Source::factory, "", "" }, +1)->identity == Identity::factory ("Init"));

    // The folder is rescanned: a new file appears without a new library.
    t.root.write ("Bass/Deep/Zz.wrpreset", presetText ("Zz"));
    CHECK (t.library.step (gone, -1)->identity.path == "Bass/Deep/Zz.wrpreset");
}

TEST_CASE ("Without a user folder only the factory presets are listed", "[presets][library]")
{
    TestLibrary t;
    CHECK (namesOf (t.library.getAllPresets()) == juce::StringArray { "Init" });
    CHECK (t.library.getUserSubfolders().isEmpty());
    CHECK (t.library.isAvailable());
    CHECK_FALSE (t.root.presets().exists()); // nothing created by looking

    CHECK (t.library.step (Identity::factory ("Init"), +1)->identity == Identity::factory ("Init"));
}

TEST_CASE ("Save As writes a user preset and replaces only on purpose", "[presets][library]")
{
    TestLibrary t;
    PluginProcessor plugin;
    setParam (plugin, "mix", 30.0f);
    const auto xml = plugin.createPresetXml (meta ("ignored"));

    CHECK_FALSE (t.library.wouldReplace ("Tidal", {}));
    const auto saved = t.library.saveAs (*xml, "  Tidal  ", "Me", "A comment", {});
    REQUIRE (saved.has_value());
    CHECK (*saved == Identity::user ("Tidal", "Tidal.wrpreset"));
    CHECK (t.library.getLastAuthor() == "Me");

    const auto onDisk = presets::readFile (t.root.presets().getChildFile ("Tidal.wrpreset"));
    REQUIRE (onDisk != nullptr);
    CHECK (onDisk->getStringAttribute ("name") == "Tidal");
    CHECK (onDisk->getStringAttribute ("author") == "Me");
    CHECK (onDisk->getStringAttribute ("comment") == "A comment");

    // A collision is reported, and Save As (after the user's Replace) replaces.
    CHECK (t.library.wouldReplace ("Tidal", {}));
    setParam (plugin, "mix", 70.0f);
    REQUIRE (t.library.saveAs (*plugin.createPresetXml (meta()), "Tidal", "You", "", {}).has_value());
    CHECK (t.library.getUserPresets().size() == 1);
    CHECK (t.library.getLastAuthor() == "You");

    PluginProcessor loaded;
    loaded.presetLibrary.setRootFolder (t.root.folder);
    REQUIRE (loaded.loadPreset (*saved));
    CHECK (getParam (loaded, "mix") == 70.0f);

    // Names are made legal for file names.
    const auto odd = t.library.saveAs (*xml, "A/B: \"C\"?", "Me", "", {});
    REQUIRE (odd.has_value());
    CHECK (odd->name == PresetLibrary::legalName ("A/B: \"C\"?"));
    CHECK (t.library.find (*odd).has_value());
    CHECK_FALSE (t.library.saveAs (*xml, " / ", "Me", "", {}).has_value());
    CHECK_FALSE (t.library.saveAs (*xml, "...", "Me", "", {}).has_value());

    // Into an existing subfolder only; the plugin never creates one.
    CHECK_FALSE (t.library.saveAs (*xml, "Deep", "Me", "", "Bass").has_value());
    REQUIRE (t.root.presets().getChildFile ("Bass").createDirectory().wasOk());
    const auto inFolder = t.library.saveAs (*xml, "Deep", "Me", "", "Bass");
    REQUIRE (inFolder.has_value());
    CHECK (inFolder->path == "Bass/Deep.wrpreset");
    CHECK_FALSE (t.library.saveAs (*xml, "Escape", "Me", "", "../..").has_value());

    // Not a preset element.
    CHECK_FALSE (t.library.saveAs (juce::XmlElement ("Other"), "Other", "Me", "", {}).has_value());
}

TEST_CASE ("Save overwrites a user preset and keeps its author and comment", "[presets][library]")
{
    TestLibrary t;
    PluginProcessor plugin;
    plugin.presetLibrary.setRootFolder (t.root.folder);

    const auto saved = t.library.saveAs (*plugin.createPresetXml (meta()), "Mine", "Author", "Comment", {});
    REQUIRE (saved.has_value());
    REQUIRE (plugin.loadPreset (*saved));

    setParam (plugin, "inputGainDb", -6.0f);
    REQUIRE (t.library.canSave (*saved));
    REQUIRE (t.library.save (*saved, *plugin.createPresetXml (meta ("Other", "Other", "Other"))));

    const auto metadata = t.library.readMetadata (*saved);
    CHECK (metadata->name == "Mine");
    CHECK (metadata->author == "Author");
    CHECK (metadata->comment == "Comment");

    PluginProcessor fresh;
    fresh.presetLibrary.setRootFolder (t.root.folder);
    REQUIRE (fresh.loadPreset (*saved));
    CHECK (getParam (fresh, "inputGainDb") == -6.0f);

    // Not on a factory preset or a file that is gone: Save acts as Save As.
    CHECK_FALSE (t.library.canSave (Identity::factory ("Init")));
    CHECK_FALSE (t.library.save (Identity::factory ("Init"), *plugin.createPresetXml (meta())));
    CHECK_FALSE (t.library.canSave (Identity::user ("Gone", "Gone.wrpreset")));
    CHECK_FALSE (t.library.save (Identity::user ("Gone", "Gone.wrpreset"), *plugin.createPresetXml (meta())));
    CHECK_FALSE (t.root.presets().getChildFile ("Gone.wrpreset").exists());
}

TEST_CASE ("Rename changes the file and the name inside it", "[presets][library]")
{
    TestLibrary t;
    PluginProcessor plugin;
    const auto xml = plugin.createPresetXml (meta());
    REQUIRE (t.root.presets().getChildFile ("Sub").createDirectory().wasOk());

    const auto first = t.library.saveAs (*xml, "First", "A", "Kept", "Sub");
    const auto other = t.library.saveAs (*xml, "Other", "A", "", "Sub");
    REQUIRE (first.has_value());
    REQUIRE (other.has_value());

    CHECK_FALSE (t.library.renameWouldReplace (*first, "Second"));
    const auto renamed = t.library.rename (*first, "Second");
    REQUIRE (renamed.has_value());
    CHECK (*renamed == Identity::user ("Second", "Sub/Second.wrpreset"));
    CHECK_FALSE (t.root.presets().getChildFile ("Sub/First.wrpreset").exists());
    CHECK (t.library.readMetadata (*renamed)->name == "Second");
    CHECK (t.library.readMetadata (*renamed)->comment == "Kept");

    // Only the case changes.
    const auto recased = t.library.rename (*renamed, "SECOND");
    REQUIRE (recased.has_value());
    CHECK (t.library.readMetadata (*recased)->name == "SECOND");
    CHECK (t.library.getUserPresets().size() == 2);

    // Onto an existing name, after the user's Replace.
    CHECK (t.library.renameWouldReplace (*recased, "Other"));
    REQUIRE (t.library.rename (*recased, "Other").has_value());
    CHECK (t.library.getUserPresets().size() == 1);
    CHECK (t.library.readMetadata (*other)->comment == "Kept");

    CHECK_FALSE (t.library.rename (Identity::factory ("Init"), "X").has_value());
    CHECK_FALSE (t.library.rename (*other, "").has_value());
}

TEST_CASE ("Delete moves a user preset to the trash", "[presets][library]")
{
    TestLibrary t;
    PluginProcessor plugin;
    const auto saved = t.library.saveAs (*plugin.createPresetXml (meta()), "Doomed", "A", "", {});
    REQUIRE (saved.has_value());

    REQUIRE (t.library.remove (*saved));
    CHECK (t.trashed == juce::StringArray { "Doomed.wrpreset" });
    CHECK (t.root.folder.getChildFile ("Trash/Doomed.wrpreset").existsAsFile());
    CHECK_FALSE (t.root.presets().getChildFile ("Doomed.wrpreset").exists());
    CHECK (t.library.getUserPresets().empty());
    CHECK_FALSE (t.library.canSave (*saved));

    CHECK_FALSE (t.library.remove (*saved));
    CHECK_FALSE (t.library.remove (Identity::factory ("Init")));

    // Where there is no trash, the file is deleted for good.
    const auto again = t.library.saveAs (*plugin.createPresetXml (meta()), "Doomed", "A", "", {});
    t.library.moveToTrash = [] (const juce::File&) { return false; };
    REQUIRE (t.library.remove (*again));
    CHECK_FALSE (t.root.presets().getChildFile ("Doomed.wrpreset").exists());
}

TEST_CASE ("Import copies presets under their own names and never replaces", "[presets][library]")
{
    TestLibrary t;
    TempRoot elsewhere;
    const auto outside = elsewhere.folder;

    auto make = [&] (const juce::String& fileName, const juce::String& text) {
        const auto f = outside.getChildFile (fileName);
        REQUIRE (f.replaceWithText (text));
        return f;
    };

    t.root.write ("Shared.wrpreset", presetText ("Shared"));

    juce::Array<juce::File> files {
        make ("whatever.wrpreset", presetText ("Shared", {}, "one")),
        make ("again.wrpreset", presetText ("Shared", {}, "two")),
        make ("named by file.wrpreset", presetText ("")),
        make ("bad.wrpreset", "<NotAPreset/>"),
        make ("worse.wrpreset", "not xml at all"),
        outside.getChildFile ("missing.wrpreset"),
    };

    const auto summary = t.library.importFiles (files);
    CHECK (summary.imported == 3);
    CHECK (summary.skipped == 3);

    CHECK (namesOf (t.library.getUserPresets())
           == juce::StringArray { "named by file.wrpreset", "Shared.wrpreset", "Shared (2).wrpreset", "Shared (3).wrpreset" });
    CHECK (t.library.find (Identity::user ("Shared (2)", "Shared (2).wrpreset"))->comment == "one");
    CHECK (t.library.find (Identity::user ("Shared (3)", "Shared (3).wrpreset"))->comment == "two");
    CHECK (t.library.find (Identity::user ("Shared", "Shared.wrpreset"))->comment.isEmpty());
}

TEST_CASE ("Export writes the current sound anywhere", "[presets][library]")
{
    TestLibrary t;
    TempRoot elsewhere;
    PluginProcessor plugin;
    setParam (plugin, "mix", 25.0f);
    const auto identity = plugin.getPresetIdentity();
    const auto modified = plugin.isPresetModified();

    const auto target = elsewhere.folder.getChildFile ("Shared sound");
    REQUIRE (t.library.exportTo (target, *plugin.createPresetXml (meta ("Shared sound", "Me", ""))));

    const auto written = elsewhere.folder.getChildFile ("Shared sound.wrpreset");
    REQUIRE (written.existsAsFile());
    CHECK (juce::String (written.loadFileAsString()).startsWith ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"));

    PluginProcessor fresh;
    REQUIRE (fresh.loadPreset (*presets::readFile (written), Identity::factory ("x")));
    CHECK (getParam (fresh, "mix") == 25.0f);

    CHECK (plugin.getPresetIdentity() == identity);
    CHECK (plugin.isPresetModified() == modified);
    CHECK_FALSE (t.root.presets().exists());
}

TEST_CASE ("The last author is shared through the settings file", "[presets][library]")
{
    TestLibrary t;
    CHECK (t.library.getLastAuthor().isEmpty());
    REQUIRE (t.library.setLastAuthor ("Sgorpi"));

    const PresetLibrary other (t.root.folder, {});
    CHECK (other.getLastAuthor() == "Sgorpi");

    // Other settings in the file are kept.
    const auto settings = t.root.folder.getChildFile ("settings.xml");
    REQUIRE (settings.replaceWithText ("<WaveRiderSettings lastAuthor=\"A\" future=\"1\"/>"));
    REQUIRE (t.library.setLastAuthor ("B"));
    const auto xml = juce::parseXML (settings);
    CHECK (xml->getStringAttribute ("lastAuthor") == "B");
    CHECK (xml->getStringAttribute ("future") == "1");
}

TEST_CASE ("An unwritable root is reported as unavailable", "[presets][library]")
{
    // A folder can't be created below an ordinary file, on any system.
    const juce::TemporaryFile blocker;
    REQUIRE (blocker.getFile().replaceWithText ("not a folder"));
    const PresetLibrary library (blocker.getFile().getChildFile ("Wave Rider"), {});
    CHECK_FALSE (library.isAvailable());
    CHECK (library.getAllPresets().empty());
}

//==============================================================================
TEST_CASE ("A parameter change sets the modified flag but a load or an echo does not", "[presets][modified]")
{
    TestLibrary t;
    PluginProcessor plugin;
    plugin.presetLibrary.setRootFolder (t.root.folder);
    CHECK_FALSE (plugin.isPresetModified());

    SECTION ("an edit sets it and it is sticky")
    {
        setParam (plugin, "slot2GainDb", -6.0f);
        CHECK (plugin.isPresetModified());
        setParam (plugin, "slot2GainDb", 0.0f);
        CHECK (plugin.isPresetModified());
    }

    SECTION ("Lookback counts; bypass does not")
    {
        setParam (plugin, params::id::bypass, 1.0f);
        CHECK_FALSE (plugin.isPresetModified());
        setParam (plugin, params::id::lookback, 2.0f);
        CHECK (plugin.isPresetModified());
    }

    SECTION ("Randomise sets it")
    {
        plugin.randomiser.apply();
        CHECK (plugin.isPresetModified());
    }

    SECTION ("a load clears it, and the host echoing the loaded values does not set it")
    {
        juce::Random random (5);
        randomiseAll (plugin, random);
        const auto saved = t.library.saveAs (*plugin.createPresetXml (meta()), "Random", "A", "", {});
        REQUIRE (saved.has_value());
        REQUIRE (plugin.loadInit());
        CHECK_FALSE (plugin.isPresetModified());

        REQUIRE (plugin.loadPreset (*saved));
        CHECK_FALSE (plugin.isPresetModified());
        CHECK (plugin.getPresetIdentity() == *saved);

        for (auto* p : plugin.getPresetParameters())
            p->setValueNotifyingHost (p->getValue());

        CHECK_FALSE (plugin.isPresetModified());

        setParam (plugin, "mix", getParam (plugin, "mix") * 0.5f + 1.0f);
        CHECK (plugin.isPresetModified());
    }

    SECTION ("a save clears it")
    {
        setParam (plugin, "mix", 12.0f);
        const auto saved = t.library.saveAs (*plugin.createPresetXml (meta()), "Twelve", "A", "", {});
        REQUIRE (saved.has_value());
        plugin.presetSaved (*saved);
        CHECK_FALSE (plugin.isPresetModified());
        CHECK (plugin.getPresetIdentity() == *saved);

        setParam (plugin, "mix", 12.0f);
        CHECK_FALSE (plugin.isPresetModified());
        setParam (plugin, "mix", 13.0f);
        CHECK (plugin.isPresetModified());
    }
}

TEST_CASE ("Loading a preset clears the randomiser undo", "[presets]")
{
    PluginProcessor plugin;
    plugin.randomiser.apply();
    REQUIRE (plugin.randomiser.canUndo());

    REQUIRE (plugin.loadInit());
    CHECK_FALSE (plugin.randomiser.canUndo());
}

TEST_CASE ("The preset name and flag survive a state round trip", "[presets][state]")
{
    TestLibrary t;
    PluginProcessor plugin;
    plugin.presetLibrary.setRootFolder (t.root.folder);
    REQUIRE (t.root.presets().getChildFile ("Bass").createDirectory().wasOk());

    const auto saved = t.library.saveAs (*plugin.createPresetXml (meta()), "Gnarly", "A", "", "Bass");
    REQUIRE (saved.has_value());
    REQUIRE (plugin.loadPreset (*saved));

    const auto modified = GENERATE (false, true);
    CAPTURE (modified);

    if (modified)
        setParam (plugin, "mix", 33.0f);

    const auto data = stateOf (plugin);

    // The keys as presets.md lists them.
    const auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
    REQUIRE (xml != nullptr);
    const auto* child = xml->getChildByName ("Preset");
    REQUIRE (child != nullptr);
    CHECK (child->getStringAttribute ("name") == "Gnarly");
    CHECK (child->getStringAttribute ("source") == "user");
    CHECK (child->getStringAttribute ("path") == "Bass/Gnarly.wrpreset");
    CHECK (child->getIntAttribute ("modified") == (modified ? 1 : 0));

    SECTION ("in a new instance")
    {
        PluginProcessor restored;
        restore (restored, data);
        CHECK (restored.getPresetIdentity() == *saved);
        CHECK (restored.isPresetModified() == modified);
        checkSameSound (restored, plugin);

        // Edits after the restore count against the restored values.
        setParam (restored, "mix", getParam (restored, "mix"));
        CHECK (restored.isPresetModified() == modified);
        setParam (restored, "mix", 1.0f);
        CHECK (restored.isPresetModified());

        // And it saves the same again.
        CHECK (stateOf (restored).getSize() > 0);
    }

    SECTION ("back into the same instance after other changes")
    {
        REQUIRE (plugin.loadInit());
        setParam (plugin, "inputGainDb", 5.0f);
        restore (plugin, data);
        CHECK (plugin.getPresetIdentity() == *saved);
        CHECK (plugin.isPresetModified() == modified);
    }

    SECTION ("the preset child is not left in the live state")
    {
        PluginProcessor restored;
        restore (restored, data);
        CHECK_FALSE (restored.apvts.state.getChildWithName ("Preset").isValid());
    }
}

TEST_CASE ("A factory preset is remembered by name", "[presets][state]")
{
    PluginProcessor plugin;
    REQUIRE (plugin.loadInit());

    PluginProcessor restored;
    restore (restored, stateOf (plugin));
    CHECK (restored.getPresetIdentity() == Identity::factory ("Init"));
    CHECK_FALSE (restored.isPresetModified());

    const auto xml = juce::AudioProcessor::getXmlFromBinary (stateOf (plugin).getData(), (int) stateOf (plugin).getSize());
    CHECK_FALSE (xml->getChildByName ("Preset")->hasAttribute ("path"));
}

TEST_CASE ("A state without a Preset child shows as Init modified", "[presets][state]")
{
    PluginProcessor plugin;
    setParam (plugin, "mix", 20.0f);

    auto xml = juce::AudioProcessor::getXmlFromBinary (stateOf (plugin).getData(), (int) stateOf (plugin).getSize());
    REQUIRE (xml != nullptr);
    xml->removeChildElement (xml->getChildByName ("Preset"), true);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);

    PluginProcessor restored;
    REQUIRE (restored.loadInit());
    restore (restored, old);
    CHECK (restored.getPresetIdentity() == Identity::factory ("Init"));
    CHECK (restored.isPresetModified());
    CHECK (getParam (restored, "mix") == 20.0f);
}

TEST_CASE ("The session sound comes from its parameters even after the preset file changed", "[presets][state]")
{
    TestLibrary t;
    PluginProcessor plugin;
    plugin.presetLibrary.setRootFolder (t.root.folder);

    setParam (plugin, "inputGainDb", 3.0f);
    const auto saved = t.library.saveAs (*plugin.createPresetXml (meta()), "Edited Later", "A", "", {});
    REQUIRE (saved.has_value());
    REQUIRE (plugin.loadPreset (*saved));
    const auto data = stateOf (plugin);

    // Someone edits the file, then renames it away.
    PluginProcessor editor;
    setParam (editor, "inputGainDb", -12.0f);
    setParam (editor, "slot3On", 1.0f);
    REQUIRE (t.library.save (*saved, *editor.createPresetXml (meta())));

    SECTION ("edited")
    {
        PluginProcessor restored;
        restored.presetLibrary.setRootFolder (t.root.folder);
        restore (restored, data);
        checkSameSound (restored, plugin);
        CHECK (restored.getPresetIdentity() == *saved);
        CHECK_FALSE (restored.isPresetModified());
    }

    SECTION ("edited and renamed")
    {
        REQUIRE (t.library.rename (*saved, "Somewhere Else").has_value());
        PluginProcessor restored;
        restored.presetLibrary.setRootFolder (t.root.folder);
        restore (restored, data);
        checkSameSound (restored, plugin);
        CHECK (restored.getPresetIdentity().name == "Edited Later");
        CHECK_FALSE (restored.presetLibrary.canSave (restored.getPresetIdentity())); // Save acts as Save As
    }
}
