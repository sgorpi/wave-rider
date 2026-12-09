/*  Wave Rider — tests for the current preset
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/ManualClock.h"
#include "helpers/ParameterFixture.h"
#include "helpers/ParameterHelpers.h"

#include <Parameters.h>
#include <catch2/catch_test_macros.hpp>
#include <presets/CurrentPreset.h>

#include <thread>

// The current preset on its own: no processor, no audio. The test plays the
// audio thread's part of the dip through the audio side, and steps the
// clock and the load timer by hand. docs/architecture.md, "Modified flag"
// and "Load transition (the dip)".

namespace
{
    using presets::Identity;
    using State = presets::Transition::State;

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512; // longer than a fade, so one block goes silent

    /** The text of a preset with the defaults, except Mix. */
    juce::String presetText (const juce::String& name, float mix)
    {
        ParameterFixture source;
        setParam (source, params::id::mix, mix);

        presets::Metadata metadata;
        metadata.name = name;
        metadata.author = "Factory";
        return presets::toText (*presets::toXml (presets::capture (source.getPresetParameters(), metadata), source.getPresetParameters()));
    }

    /** A temporary `<Documents>/Wave Rider` with a trash of its own, removed afterwards. */
    struct TempRoot
    {
        TempRoot()
        {
            folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("WaveRiderCurrentPresetTests", {});
            REQUIRE (folder.getChildFile ("Trash").createDirectory().wasOk());
        }

        ~TempRoot() { folder.deleteRecursively(); }

        juce::File folder;
    };

    struct Rig
    {
        Rig()
        {
            library.moveToTrash = [this] (const juce::File& f) {
                return f.moveFileTo (root.folder.getChildFile ("Trash").getChildFile (f.getFileName()));
            };
            current.onValuesReplaced = [this] { ++replaced; };
        }

        /** The audio thread starts: prepared, one block processed. */
        void startAudio()
        {
            audio.prepare (sampleRate);
            block();
        }

        /** One block of the audio thread's part of the dip. The sound forms at once. */
        void block()
        {
            audio.beginBlock();

            for (int i = 0; i < blockSize; ++i)
                audio.advance ([] (int) { return true; });
        }

        float mix() { return getParam (fixture, params::id::mix); }

        /** Mix is near `value`: the range mapping is not exact in the last bit. */
        bool mixIs (float value) { return std::abs (mix() - value) < 1.0e-3f; }

        TempRoot root;
        ParameterFixture fixture;
        PresetLibrary library { root.folder, { presetText ("Init", 100.0f), presetText ("Other", 40.0f), presetText ("Third", 60.0f) } };
        ManualClock clock;
        presets::CurrentPreset current { fixture.apvts, library, clock };
        presets::Transition::AudioSide audio = current.getAudioSide();
        int replaced = 0;
    };

    const auto init = Identity::factory ("Init");
    const auto other = Identity::factory ("Other");
    const auto third = Identity::factory ("Third");
}

//==============================================================================
TEST_CASE ("A new current preset is Init, unmodified", "[presets][current]")
{
    Rig rig;
    CHECK (rig.current.getIdentity() == init);
    CHECK_FALSE (rig.current.isModified());
    CHECK_FALSE (rig.current.isLoadPending());
    CHECK (rig.current.getLoadState() == State::idle);
    CHECK ((int) rig.current.getParameters().size() == numPresetParameters);
}

TEST_CASE ("Without audio a load applies at once", "[presets][current]")
{
    Rig rig;
    setParam (rig.fixture, params::id::mix, 70.0f);
    REQUIRE (rig.current.isModified());

    REQUIRE (rig.current.load (other));
    CHECK_FALSE (rig.current.isLoadPending());
    CHECK (rig.current.getIdentity() == other);
    CHECK_FALSE (rig.current.isModified());
    CHECK (rig.mixIs (40.0f));
    CHECK (rig.replaced == 1);
}

TEST_CASE ("A preset that cannot be read changes nothing", "[presets][current]")
{
    Rig rig;
    CHECK_FALSE (rig.current.load (Identity::user ("Gone", "Gone.wrpreset")));
    CHECK (rig.current.getIdentity() == init);

    const auto notAPreset = juce::parseXML ("<Something/>");
    CHECK_FALSE (rig.current.load (*notAPreset, other));
    CHECK (rig.current.getIdentity() == init);
    CHECK (rig.replaced == 0);
}

TEST_CASE ("With audio running a load waits for silence", "[presets][current]")
{
    Rig rig;
    rig.startAudio();

    REQUIRE (rig.current.load (other));
    CHECK (rig.current.isLoadPending());

    // Nothing changes until the audio thread has gone silent.
    rig.current.service();
    CHECK (rig.current.isLoadPending());
    CHECK (rig.current.getIdentity() == init);
    CHECK (rig.mixIs (100.0f));
    CHECK (rig.replaced == 0);

    rig.block();
    CHECK (rig.current.getLoadState() == State::silent);

    rig.current.service();
    CHECK_FALSE (rig.current.isLoadPending());
    CHECK (rig.current.getIdentity() == other);
    CHECK_FALSE (rig.current.isModified());
    CHECK (rig.mixIs (40.0f));
    CHECK (rig.replaced == 1);

    // The audio thread snaps, forms and fades back in.
    rig.block();
    CHECK (rig.current.getLoadState() == State::idle);
}

TEST_CASE ("A second load before the first is applied replaces it", "[presets][current]")
{
    Rig rig;
    rig.startAudio();

    REQUIRE (rig.current.load (other));
    REQUIRE (rig.current.load (third));

    rig.block();
    rig.current.service();
    CHECK_FALSE (rig.current.isLoadPending());
    CHECK (rig.current.getIdentity() == third);
    CHECK (rig.mixIs (60.0f));
    CHECK (rig.replaced == 1);
}

TEST_CASE ("A waiting load applies after the timeout", "[presets][current]")
{
    Rig rig;
    rig.startAudio();
    REQUIRE (rig.current.load (other));

    // The audio thread stops: no block, so never silent.
    rig.clock.advance (presets::presetLoadTimeoutMs - 1.0);
    rig.current.service();
    CHECK (rig.current.isLoadPending());

    rig.clock.advance (1.0);
    rig.current.service();
    CHECK_FALSE (rig.current.isLoadPending());
    CHECK (rig.current.getIdentity() == other);
    CHECK (rig.mixIs (40.0f));
}

TEST_CASE ("A load applies at once when the audio has stopped", "[presets][current]")
{
    Rig rig;
    rig.startAudio();
    rig.clock.advance (presets::presetLoadTimeoutMs);

    REQUIRE (rig.current.load (other));
    CHECK_FALSE (rig.current.isLoadPending());
    CHECK (rig.current.getIdentity() == other);
}

TEST_CASE ("A load while bypassed applies at once", "[presets][current]")
{
    Rig rig;
    rig.startAudio();
    setParam (rig.fixture, params::id::bypass, 1.0f);

    REQUIRE (rig.current.load (other));
    CHECK_FALSE (rig.current.isLoadPending());
    CHECK (rig.current.getIdentity() == other);
    CHECK (rig.mixIs (40.0f));

    // Bypass is not part of a preset, so it is not an edit.
    CHECK_FALSE (rig.current.isModified());
}

TEST_CASE ("The shown preset is the one being loaded while a load waits", "[presets][current]")
{
    Rig rig;
    rig.startAudio();
    setParam (rig.fixture, params::id::mix, 70.0f);
    CHECK (rig.current.isShownModified());

    REQUIRE (rig.current.load (other));
    CHECK (rig.current.getIdentity() == init);
    CHECK (rig.current.isModified());
    CHECK (rig.current.getShownIdentity() == other);
    CHECK_FALSE (rig.current.isShownModified());

    rig.block();
    rig.current.service();
    CHECK (rig.current.getShownIdentity() == other);
    CHECK_FALSE (rig.current.isShownModified());
}

TEST_CASE ("Step goes on from the shown preset", "[presets][current]")
{
    Rig rig;
    rig.startAudio();

    // Two steps before the first is applied: the second starts from the first.
    const auto first = rig.current.step (1);
    CHECK (first.target == other);
    CHECK_FALSE (first.failed);
    REQUIRE (rig.current.isLoadPending());

    const auto second = rig.current.step (1);
    CHECK (second.target == third);
    CHECK (rig.current.getShownIdentity() == third);

    rig.block();
    rig.current.service();
    CHECK (rig.current.getIdentity() == third);

    // Wraps around.
    rig.clock.advance (presets::presetLoadTimeoutMs); // no audio: at once
    CHECK (rig.current.step (1).target == init);
    CHECK (rig.current.getIdentity() == init);
    CHECK (rig.current.step (-1).target == third);
}

TEST_CASE ("The modified flag", "[presets][current][modified]")
{
    Rig rig;

    SECTION ("an edit sets it and it is sticky")
    {
        setParam (rig.fixture, params::id::mix, 70.0f);
        CHECK (rig.current.isModified());
        setParam (rig.fixture, params::id::mix, 100.0f);
        CHECK (rig.current.isModified());
    }

    SECTION ("a load clears it, and the loaded values echoed back do not set it")
    {
        setParam (rig.fixture, params::id::mix, 70.0f);
        REQUIRE (rig.current.load (other));
        CHECK_FALSE (rig.current.isModified());

        setParam (rig.fixture, params::id::mix, 40.0f);
        CHECK_FALSE (rig.current.isModified());
    }
}

TEST_CASE ("Save, Save As, Rename and Delete", "[presets][current][library]")
{
    Rig rig;
    setParam (rig.fixture, params::id::mix, 30.0f);

    // Save As makes a user preset the current one, unmodified.
    REQUIRE (rig.current.saveAs ("Mine", "Me", "A comment", {}));
    const auto mine = Identity::user ("Mine", "Mine.wrpreset");
    CHECK (rig.current.getIdentity() == mine);
    CHECK_FALSE (rig.current.isModified());

    const auto valueIn = [&rig] (const Identity& identity) {
        const auto xml = rig.library.read (identity);
        REQUIRE (xml != nullptr);
        const auto preset = presets::parse (*xml, rig.current.getParameters());
        REQUIRE (preset.has_value());
        const auto& parameters = rig.current.getParameters();

        for (size_t i = 0; i < parameters.size(); ++i)
            if (parameters[i]->paramID == params::id::mix)
                return preset->values[i];

        FAIL ("no mix");
        return 0.0f;
    };

    CHECK (std::abs (valueIn (mine) - 30.0f) < 1.0e-3f);

    SECTION ("save writes the values and clears the flag, keeping author and comment")
    {
        setParam (rig.fixture, params::id::mix, 35.0f);
        REQUIRE (rig.current.isModified());

        REQUIRE (rig.current.save());
        CHECK_FALSE (rig.current.isModified());
        CHECK (rig.current.getIdentity() == mine);
        CHECK (std::abs (valueIn (mine) - 35.0f) < 1.0e-3f);

        const auto metadata = rig.library.readMetadata (mine);
        REQUIRE (metadata.has_value());
        CHECK (metadata->author == "Me");
        CHECK (metadata->comment == "A comment");
    }

    SECTION ("rename keeps the flag as it was")
    {
        setParam (rig.fixture, params::id::mix, 35.0f);
        REQUIRE (rig.current.rename ("Renamed"));
        CHECK (rig.current.getIdentity() == Identity::user ("Renamed", "Renamed.wrpreset"));
        CHECK (rig.current.isModified());

        // The file holds the saved sound, not the edit.
        CHECK (std::abs (valueIn (rig.current.getIdentity()) - 30.0f) < 1.0e-3f);
    }

    SECTION ("delete keeps the sound and the name")
    {
        REQUIRE (rig.current.remove());
        CHECK_FALSE (rig.library.canSave (mine));
        CHECK (rig.current.getIdentity() == mine);
        CHECK (rig.mixIs (30.0f));
    }

    SECTION ("export writes the current sound under the current name")
    {
        setParam (rig.fixture, params::id::mix, 35.0f);
        const auto file = rig.root.folder.getChildFile ("Exported.wrpreset");
        REQUIRE (rig.current.exportTo (file));

        const auto xml = presets::readFile (file);
        REQUIRE (xml != nullptr);
        const auto metadata = presets::readMetadata (*xml);
        REQUIRE (metadata.has_value());
        CHECK (metadata->name == "Mine");
        CHECK (metadata->author == "Me");
        CHECK (metadata->comment == "A comment");

        // The current preset and its flag stay.
        CHECK (rig.current.getIdentity() == mine);
        CHECK (rig.current.isModified());
    }
}

TEST_CASE ("Save on a factory preset writes nothing", "[presets][current][library]")
{
    Rig rig;
    setParam (rig.fixture, params::id::mix, 30.0f);
    CHECK_FALSE (rig.current.save());
    CHECK (rig.current.isModified());
}

TEST_CASE ("A state restore sets the identity and flag and supersedes a waiting load", "[presets][current][state]")
{
    Rig rig;
    rig.startAudio();
    const auto kept = Identity::user ("Kept", "Kept.wrpreset");

    SECTION ("on its own")
    {
        rig.current.restoreState (presets::presetState::toValueTree (kept, true));
        CHECK (rig.current.getIdentity() == kept);
        CHECK (rig.current.isModified());
        CHECK (rig.replaced == 1);
    }

    SECTION ("over a load that waits")
    {
        REQUIRE (rig.current.load (other));
        rig.current.restoreState (presets::presetState::toValueTree (kept, false));
        CHECK (rig.replaced == 1);

        rig.block();
        rig.current.service();
        CHECK_FALSE (rig.current.isLoadPending());
        CHECK (rig.current.getIdentity() == kept);
        CHECK_FALSE (rig.current.isModified());
        CHECK (rig.mixIs (100.0f));
        CHECK (rig.replaced == 1);

        // Edits count against the restored values.
        setParam (rig.fixture, params::id::mix, 100.0f);
        CHECK_FALSE (rig.current.isModified());
        setParam (rig.fixture, params::id::mix, 50.0f);
        CHECK (rig.current.isModified());
    }

    SECTION ("without a Preset child: Init, modified")
    {
        rig.current.restoreState ({});
        CHECK (rig.current.getIdentity() == init);
        CHECK (rig.current.isModified());
    }
}

TEST_CASE ("A restore off the message thread calls onValuesReplaced later on it", "[presets][current][state]")
{
    Rig rig;

    std::thread host ([&rig] { rig.current.restoreState (presets::presetState::toValueTree (other, false)); });
    host.join();

    CHECK (rig.current.getIdentity() == other);
    CHECK (rig.replaced == 0);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    CHECK (rig.replaced == 1);
}

TEST_CASE ("writeState stores the identity and flag in one Preset child", "[presets][current][state]")
{
    Rig rig;
    setParam (rig.fixture, params::id::mix, 70.0f);

    auto state = rig.fixture.apvts.copyState();
    rig.current.writeState (state);
    rig.current.writeState (state);

    REQUIRE (state.getNumChildren() > 0);
    int children = 0;

    for (const auto& child : state)
        children += child.hasType (presets::presetState::type) ? 1 : 0;

    CHECK (children == 1);
    const auto stored = presets::presetState::fromValueTree (state.getChildWithName (presets::presetState::type));
    CHECK (stored.identity == init);
    CHECK (stored.modified);
}
