/*  Wave Rider — tests and helpers for the factory presets
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/ParameterHelpers.h"

#include <PluginProcessor.h>
#include <catch2/catch_test_macros.hpp>
#include <presets/PresetFile.h>
#include <presets/PresetLibrary.h>
#include <presets/PresetState.h>

#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <utility>

// The factory set, docs/presets.md, "Factory set".

namespace
{
    using presets::Identity;


    /** Change this together with the files in presets/factory/. */
    constexpr size_t factoryPresetCount = 33;

    /** The author the writer puts on the presets it writes. */
    constexpr const char* factoryAuthor = "Sgorpi";

    /** Same tolerance as in PresetTests.cpp: the range mapping works in floats. */
    constexpr float normalisedTolerance = 1.0e-6f;

    //==============================================================================
    /*  The first drafts of the factory presets: the defaults plus these
        changes. A number is in real units, a bool is on or off, a string is
        the name of a choice. Slot 1 is on with Position 0 by default.

        Only a starting point for tuning by ear. The files in presets/factory/
        are the truth; these drafts are not updated to match them. */
    struct Draft
    {
        const char* name;
        const char* comment;
        std::vector<std::pair<const char*, juce::var>> settings;
    };

    const std::vector<Draft>& drafts()
    {
        static const std::vector<Draft> list {
            { "Soft Focus", "Rounds the edges off without delay against the dry.", { { "lookback", "5 ms" }, { "polyDegree", 2 }, { "polyWindowMs", 6 }, { "slot1PosMs", -3 }, { "slot1InjectLink", true } } },

            { "Warm Blur", "Dark and thick.", { { "polyDegree", 0 }, { "polyWindowMs", 1.5 }, { "evalDriveDb", 6 }, { "evalGritType", "Bias" }, { "evalGrit", 15 } } },

            { "Presence Push", "Subtle edge and air.", { { "polyDegree", 2 }, { "polyWindowMs", 3 }, { "slot1PosMs", 0.3 }, { "mix", 60 } } },

            { "Future Splatter", "Predictive distortion that follows how fast the input moves.", { { "polyDegree", 4 }, { "polyWindowMs", 1.5 }, { "slot1PosMs", 1.5 }, { "hardClipOn", true }, { "hardClipDb", -3 }, { "outputGainDb", -6 } } },

            { "Spray Ahead", "Bright, unstable splatter.", { { "polyDegree", 6 }, { "polyWindowMs", 0.8 }, { "slot1PosMs", 0.5 }, { "slot1GainDb", -6 }, { "slot2On", true }, { "slot2PosMs", 3 }, { "slot2GainDb", -12 }, { "mix", 70 }, { "totalDriveDb", 12 }, { "hardClipOn", true }, { "hardClipDb", -6 } } },

            { "Tidal Flange", "Slow flange shaped by the waveform.", { { "polyDegree", 6 }, { "polyWindowMs", 5 }, { "lfo1RateHz", 0.15 }, { "lfo1Shape", "Triangle" }, { "slot2On", true }, { "slot2PosMs", -2 }, { "slot2GainDb", -1 }, { "slot2Lfo1Depth", 3 } } },

            { "Comb Breaker", "Stepping combs.", { { "polyDegree", 7 }, { "polyWindowMs", 4 }, { "lfo2RateHz", 4 }, { "lfo2Shape", "Sample & Hold" }, { "slot2On", true }, { "slot2PosMs", -1 }, { "slot2GainDb", -3 }, { "slot3On", true }, { "slot3PosMs", -2.5 }, { "slot3Invert", true }, { "slot3GainDb", -3 }, { "slot3Lfo2Depth", 1 } } },

            { "Formant Drift", "Vowel-like drift.", { { "polyDegree", 5 }, { "slot1PosMs", 0.6 }, { "slot1Lfo1Depth", 1 }, { "lfo1RateHz", 0.1 }, { "outputGainDb", -3 } } },

            { "Seasick", "Wide vibrato.", { { "lfo1RateHz", 5 }, { "slot1InjectMs", 1.2 }, { "slot1InjectLfo1Depth", 5 } } },

            { "Doppler Pass", "A source passing by, back and forth.", { { "lfo2RateHz", 0.15 }, { "slot1InjectMs", 25 }, { "slot1InjectLfo2Depth", 100 } } },

            { "Chorus Tide", "Chorus.", { { "lfo1RateHz", 0.6 }, { "lfo2RateHz", 0.45 }, { "lfo2Shape", "Sine" }, { "slot1InjectMs", 8 }, { "slot1InjectLfo1Depth", 10 }, { "slot1GainDb", -3 }, { "slot2On", true }, { "slot2InjectMs", 12 }, { "slot2InjectLfo2Depth", -10 }, { "slot2GainDb", -3 }, { "mix", 50 } } },

            { "Note Comb", "Play a MIDI note: a comb tuned to it (notes above about 50 Hz).", { { "polyDegree", 8 }, { "polyWindowMs", 20 }, { "slot2On", true }, { "slot2Mode", "Note" }, { "slot2PosCycles", -1 }, { "slot2GainDb", -3 } } },

            { "Note Seer", "Play MIDI notes: the prediction follows the pitch.", { { "slot1Mode", "Note" }, { "slot1PosCycles", 0.25 }, { "glideMs", 150 }, { "outputGainDb", -6 } } },

            { "Swell Seer", "Play MIDI notes: each note splashes, then settles.", { { "slot1Mode", "Note" }, { "slot1PosCycles", 0.05 }, { "slot1EnvDepth", 5 }, { "envAttackMs", 5 }, { "envDecayMs", 400 }, { "envSustain", 20 }, { "envReleaseMs", 300 }, { "outputGainDb", -6 } } },

            { "Residue", "Clicks, noise and transients only.", { { "wetMode", "Residual" }, { "outputGainDb", 12 } } },

            { "Click Harvest", "Transient grit.", { { "wetMode", "Residual" }, { "polyDegree", 1 }, { "polyWindowMs", 5 }, { "totalDriveDb", 12 }, { "hardClipOn", true }, { "hardClipDb", -6 }, { "outputGainDb", 6 } } },

            { "Fold Tide", "Moving foldback.", { { "evalDriveDb", 12 }, { "evalGritType", "Foldback" }, { "evalGrit", 10 }, { "slot1PosMs", 0.5 }, { "slot1Lfo1Depth", 1 }, { "lfo1RateHz", 0.3 }, { "outputGainDb", -4 } } },

            { "Crushed Shell", "Lo-fi.", { { "evalDriveDb", 6 }, { "totalGritType", "Bit Crush" }, { "totalGrit", 60 } } },

            { "Brine Clip", "Thick and loud.", { { "evalGritType", "Bias" }, { "evalGrit", 30 }, { "totalDriveDb", 18 }, { "hardClipOn", true }, { "hardClipDb", -6 }, { "outputGainDb", -3 } } },
        };

        return list;
    }

    /** Sets one draft setting; fails the test on an unknown ID, an unknown
        choice name or a value outside the range. */
    void applySetting (PluginProcessor& plugin, const juce::String& paramId, const juce::var& value)
    {
        INFO (paramId << " = " << value.toString());
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);

        float real = 0.0f;

        if (value.isString())
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p);
            REQUIRE (choice != nullptr);
            const auto index = choice->choices.indexOf (value.toString());
            REQUIRE (index >= 0);
            real = (float) index;
        }
        else if (value.isBool())
        {
            REQUIRE (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr);
            real = (bool) value ? 1.0f : 0.0f;
        }
        else
        {
            real = (float) (double) value;
        }

        const auto& range = p->getNormalisableRange();
        REQUIRE (real >= range.start);
        REQUIRE (real <= range.end);

        p->setValueNotifyingHost (p->convertTo0to1 (real));
        CHECK (std::abs (plugin.apvts.getRawParameterValue (paramId)->load() - real) <= 1.0e-4f * juce::jmax (1.0f, std::abs (real)));
    }

    presets::Metadata meta (const juce::String& name, const juce::String& author, const juce::String& comment)
    {
        presets::Metadata m;
        m.name = name;
        m.author = author;
        m.comment = comment;
        return m;
    }

    juce::File fileFor (const juce::File& dir, const juce::String& name)
    {
        return dir.getChildFile (name + presets::fileExtension);
    }

    /** The normalised values of a plugin's preset parameters, in list order. */
    std::vector<float> heldValues (const PluginProcessor& plugin)
    {
        std::vector<float> values;

        for (auto* p : plugin.currentPreset.getParameters())
            values.push_back (p->getValue());

        return values;
    }

    std::vector<juce::XmlElement*> valueElements (juce::XmlElement& xml)
    {
        std::vector<juce::XmlElement*> elements;

        for (auto* p : xml.getChildWithTagNameIterator ("p"))
            elements.push_back (p);

        return elements;
    }

    /** A preset file as the writer writes it: through the current parameter
        list and the state migration, with the given metadata. IDs added
        since get their default, and removed IDs go.

        A value keeps its old text if that text loads to the same value, even
        if a shorter text exists. Reading a value back and writing the
        shortest text for it can move it by a float step, because the range
        mapping is not exact (architecture.md, "Value precision"). Without
        this, every run of the writer would move some values a little
        further, and the result would depend on the platform's rounding. */
    std::unique_ptr<juce::XmlElement> rewrite (const juce::XmlElement& xml, const presets::Metadata& metadata)
    {
        PluginProcessor plugin; // never processed, so the load applies at once
        REQUIRE (plugin.currentPreset.load (xml, Identity::factory (metadata.name)));
        const auto rewritten = plugin.currentPreset.createXml (metadata);
        const auto held = heldValues (plugin);

        // The first entry of an ID counts, as in presets::parse.
        std::map<juce::String, juce::String> oldTexts;

        for (auto* p : xml.getChildWithTagNameIterator ("p"))
            oldTexts.emplace (p->getStringAttribute ("id"), p->getStringAttribute ("v"));

        // The candidate has the current state version, so loading it
        // migrates nothing. Each value is parsed on its own, so one load
        // shows which old texts still give the same value.
        auto candidate = std::make_unique<juce::XmlElement> (*rewritten);
        const auto newElements = valueElements (*rewritten);
        const auto candidateElements = valueElements (*candidate);
        REQUIRE (candidateElements.size() == held.size());

        for (auto* p : candidateElements)
        {
            const auto found = oldTexts.find (p->getStringAttribute ("id"));

            if (found != oldTexts.end())
                p->setAttribute ("v", found->second);
        }

        PluginProcessor probe;
        REQUIRE (probe.currentPreset.load (*candidate, Identity::factory (metadata.name)));
        const auto probed = heldValues (probe);

        for (size_t i = 0; i < held.size(); ++i)
            if (!juce::exactlyEqual (probed[i], held[i]))
                candidateElements[i]->setAttribute ("v", newElements[i]->getStringAttribute ("v"));

        // A value with a new text, from a migration or a new ID, can still
        // land one float step off. The next run keeps that text.
        PluginProcessor check;
        REQUIRE (check.currentPreset.load (*candidate, Identity::factory (metadata.name)));
        const auto checked = heldValues (check);

        for (size_t i = 0; i < held.size(); ++i)
        {
            INFO (candidateElements[i]->getStringAttribute ("id"));
            REQUIRE (std::abs (checked[i] - held[i]) <= normalisedTolerance);
        }

        return candidate;
    }

    //==============================================================================
    std::vector<presets::Preset> parsedFactoryPresets (const PluginProcessor& plugin, const PresetLibrary& library)
    {
        std::vector<presets::Preset> result;

        for (const auto& entry : library.getFactoryPresets())
        {
            const auto xml = library.read (entry.identity);
            REQUIRE (xml != nullptr);
            auto parsed = presets::parse (*xml, plugin.currentPreset.getParameters());
            REQUIRE (parsed.has_value());
            result.push_back (std::move (*parsed));
        }

        return result;
    }

    /** White noise at full scale, or an exponential sine sweep from 20 Hz to
        20 kHz at full scale, with MIDI notes over the whole keyboard. */
    enum class Signal { noise,
        sweep };

    struct Result
    {
        bool finite = true;
        float peak = 0.0f;
        double rms = 0.0;
    };

    Result play (PluginProcessor& plugin, Signal signal, double sampleRate, double seconds)
    {
        constexpr int blockSize = 256;
        const auto total = (int) std::lround (seconds * sampleRate);
        const auto noteLength = (int) std::lround (0.2 * sampleRate);

        plugin.prepareToPlay (sampleRate, blockSize);

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        juce::Random random (7);
        Result result;
        double sumOfSquares = 0.0;
        double sweepPhase = 0.0;
        int note = 24, current = -1, previous = -1;

        for (int done = 0; done < total; done += blockSize)
        {
            const auto length = juce::jmin (blockSize, total - done);
            buffer.setSize (2, length, false, false, true);
            midi.clear();

            for (int i = 0; i < length; ++i)
            {
                const auto n = done + i;

                // A new note every 200 ms, overlapping the previous one by
                // half a note, walking up the keyboard (C1 .. C8) in fifths.
                if (n % noteLength == 0)
                {
                    previous = current;
                    current = note;
                    midi.addEvent (juce::MidiMessage::noteOn (1, current, (juce::uint8) 100), i);
                    note = 24 + (note - 24 + 7) % 85;
                }

                if (n % noteLength == noteLength / 2 && previous >= 0)
                {
                    midi.addEvent (juce::MidiMessage::noteOff (1, previous), i);
                    previous = -1;
                }

                for (int ch = 0; ch < 2; ++ch)
                {
                    float x = 0.0f;

                    if (signal == Signal::noise)
                    {
                        x = random.nextFloat() * 2.0f - 1.0f;
                    }
                    else
                    {
                        x = (float) std::sin (sweepPhase + (ch == 0 ? 0.0 : 0.5));
                    }

                    buffer.setSample (ch, i, x);
                }

                if (signal == Signal::sweep)
                {
                    const auto t = (double) n / (double) total;
                    const auto frequency = 20.0 * std::pow (1000.0, t);
                    sweepPhase += juce::MathConstants<double>::twoPi * frequency / sampleRate;
                }
            }

            plugin.processBlock (buffer, midi);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < length; ++i)
                {
                    const auto y = buffer.getSample (ch, i);

                    if (!std::isfinite (y))
                        result.finite = false;
                    else
                    {
                        result.peak = juce::jmax (result.peak, std::abs (y));
                        sumOfSquares += (double) y * y;
                    }
                }
        }

        plugin.releaseResources();
        result.rms = std::sqrt (sumOfSquares / (2.0 * total));
        return result;
    }
}

//==============================================================================
TEST_CASE ("Every factory preset is complete and signed", "[presets][factory]")
{
    const PluginProcessor plugin;
    const PresetLibrary library;
    const auto& parameters = plugin.currentPreset.getParameters();
    const auto& list = library.getFactoryPresets();

    CHECK (list.size() == factoryPresetCount);
    REQUIRE_FALSE (list.empty());
    CHECK (list.front().identity == Identity::factory (presets::initName));

    std::set<juce::String> names;

    for (const auto& entry : list)
    {
        INFO (entry.identity.name);
        const auto xml = library.read (entry.identity);
        REQUIRE (xml != nullptr);

        const auto metadata = presets::readMetadata (*xml);
        REQUIRE (metadata.has_value());
        CHECK (metadata->name == entry.identity.name);
        CHECK (metadata->author.isNotEmpty());
        CHECK (metadata->comment.isNotEmpty());
        CHECK (metadata->presetVersion == presets::presetVersion);
        CHECK (metadata->stateVersion == PluginProcessor::stateVersion);

        // One name per preset, whatever the case: the menu and ◀ ▶ go by name.
        CHECK (names.insert (entry.identity.name.toLowerCase()).second);

        // All 124 IDs in layout order, each a finite number inside its range
        // and on a step for choices, ints and bools: loading changes nothing.
        REQUIRE (xml->getNumChildElements() == numPresetParameters);
        const auto parsed = presets::parse (*xml, parameters);
        REQUIRE (parsed.has_value());
        size_t i = 0;

        for (auto* p : xml->getChildIterator())
        {
            INFO (p->getStringAttribute ("id"));
            CHECK (p->getStringAttribute ("id") == parameters[i]->paramID);

            const auto written = presets::parseValue (p->getStringAttribute ("v"));
            REQUIRE (written.has_value());
            CHECK (std::abs (parameters[i]->convertTo0to1 (*written) - parameters[i]->convertTo0to1 (parsed->values[i]))
                   <= normalisedTolerance);
            CHECK (std::abs (*written - parsed->values[i]) <= 1.0e-4f * juce::jmax (1.0f, std::abs (*written)));
            ++i;
        }
    }
}

TEST_CASE ("No two factory presets are the same sound", "[presets][factory]")
{
    const PluginProcessor plugin;
    const PresetLibrary library;
    const auto& parameters = plugin.currentPreset.getParameters();
    const auto presetsList = parsedFactoryPresets (plugin, library);
    const auto& entries = library.getFactoryPresets();

    for (size_t a = 0; a < presetsList.size(); ++a)
        for (size_t b = a + 1; b < presetsList.size(); ++b)
        {
            float largest = 0.0f;

            for (size_t i = 0; i < parameters.size(); ++i)
                largest = juce::jmax (largest, std::abs (parameters[i]->convertTo0to1 (presetsList[a].values[i]) - parameters[i]->convertTo0to1 (presetsList[b].values[i])));

            INFO (entries[a].identity.name << " and " << entries[b].identity.name);
            CHECK (largest > 1.0e-3f);
        }
}

TEST_CASE ("Every factory preset loads unmodified", "[presets][factory]")
{
    const PresetLibrary library;

    for (const auto& entry : library.getFactoryPresets())
    {
        INFO (entry.identity.name);
        PluginProcessor plugin; // never processed, so the load applies at once
        REQUIRE (plugin.currentPreset.load (entry.identity));
        CHECK (plugin.currentPreset.getIdentity() == entry.identity);
        CHECK_FALSE (plugin.currentPreset.isModified());
        CHECK_FALSE (plugin.currentPreset.isLoadPending());
    }
}

TEST_CASE ("Rewriting a factory preset changes no value", "[presets][factory]")
{
    // The files are at the current state version, so the writer must give
    // back every value as it is, including after several runs.
    const PresetLibrary library;

    for (const auto& entry : library.getFactoryPresets())
    {
        INFO (entry.identity.name);
        const auto original = library.read (entry.identity);
        REQUIRE (original != nullptr);
        const auto metadata = presets::readMetadata (*original);
        REQUIRE (metadata.has_value());

        auto current = rewrite (*original, meta (metadata->name, metadata->author, metadata->comment));

        for (int run = 0; run < 3; ++run)
            current = rewrite (*current, meta (metadata->name, metadata->author, metadata->comment));

        const auto before = valueElements (*original);
        const auto after = valueElements (*current);
        REQUIRE (before.size() == after.size());

        for (size_t i = 0; i < before.size(); ++i)
        {
            INFO (before[i]->getStringAttribute ("id"));
            CHECK (after[i]->getStringAttribute ("id") == before[i]->getStringAttribute ("id"));
            CHECK (after[i]->getStringAttribute ("v") == before[i]->getStringAttribute ("v"));
        }
    }
}

TEST_CASE ("The factory writer keeps a text that is not the shortest", "[presets][factory]")
{
    // The range mapping rounds differently per platform, so the shortest
    // text for a value does too. A file written on one platform can hold a
    // longer text than another would write, and must still stay as it is.
    const PluginProcessor plugin;
    const auto metadata = meta ("Longer text", factoryAuthor, "");
    const auto original = plugin.currentPreset.createXml (metadata);
    const juce::String longerText ("7.4413160");
    juce::XmlElement* inject = nullptr;

    for (auto* p : valueElements (*original))
        if (p->getStringAttribute ("id") == "slot2InjectMs")
            inject = p;

    REQUIRE (inject != nullptr);
    inject->setAttribute ("v", longerText);

    const auto rewritten = rewrite (*original, metadata);

    for (auto* p : valueElements (*rewritten))
        if (p->getStringAttribute ("id") == "slot2InjectMs")
            CHECK (p->getStringAttribute ("v") == longerText);
}

TEST_CASE ("Every factory preset stays finite and below the ceiling", "[presets][factory][audio]")
{
    const PresetLibrary library;

    for (const auto& entry : library.getFactoryPresets())
        for (const auto sampleRate : { 44100.0, 96000.0 })
        {
            INFO (entry.identity.name << " at " << sampleRate << " Hz");

            {
                INFO ("full-scale noise with notes");
                PluginProcessor plugin;
                REQUIRE (plugin.currentPreset.load (entry.identity));
                const auto result = play (plugin, Signal::noise, sampleRate, 2.0);
                CHECK (result.finite);
                CHECK (result.peak <= PluginProcessor::safetyCeiling);

                // Not silent: every preset makes a sound out of noise.
                CHECK (juce::Decibels::gainToDecibels (result.rms) > -40.0);
            }

            {
                INFO ("full-scale sine sweep with notes");
                PluginProcessor plugin;
                REQUIRE (plugin.currentPreset.load (entry.identity));
                const auto result = play (plugin, Signal::sweep, sampleRate, 4.0);
                CHECK (result.finite);
                CHECK (result.peak <= PluginProcessor::safetyCeiling);
            }
        }
}

/*  Prints each factory preset's level on noise and on the sweep, against
    Init, as a help for balancing levels by ear:

      ./build/Tests "[.factorylevels]" */
TEST_CASE ("Print the factory preset levels", "[.factorylevels]")
{
    const PresetLibrary library;
    std::cout << "\n                      noise rms  peak   sweep rms  peak   (dB, rms against Init)\n";
    double initNoise = 0.0, initSweep = 0.0;

    for (const auto& entry : library.getFactoryPresets())
    {
        Result results[2];

        for (const auto signal : { Signal::noise, Signal::sweep })
        {
            PluginProcessor plugin;
            REQUIRE (plugin.currentPreset.load (entry.identity));
            results[signal == Signal::noise ? 0 : 1] = play (plugin, signal, 48000.0, 4.0);
        }

        const auto db = [] (double gain) { return juce::Decibels::gainToDecibels (gain, -200.0); };

        if (entry.identity.name == presets::initName)
        {
            initNoise = results[0].rms;
            initSweep = results[1].rms;
        }

        std::cout << juce::String (entry.identity.name).paddedRight (' ', 20)
                  << juce::String (db (results[0].rms / initNoise), 1).paddedLeft (' ', 11)
                  << juce::String (db (results[0].peak), 1).paddedLeft (' ', 6)
                  << juce::String (db (results[1].rms / initSweep), 1).paddedLeft (' ', 12)
                  << juce::String (db (results[1].peak), 1).paddedLeft (' ', 6) << "\n";
    }
}

//==============================================================================
/*  Writes the factory presets into WAVE_RIDER_FACTORY_DIR:

      WAVE_RIDER_FACTORY_DIR=$PWD/presets/factory ./build/Tests "[.writefactory]"

    - Init.wrpreset is always written from the defaults.
    - Every other .wrpreset there is read and written again through the
      current parameter list, keeping its name, author and comment: IDs added
      since get their default, removed IDs go, and the values are formatted
      the way PresetFile writes them. A value whose text still loads the
      same keeps it, so running the writer again changes nothing. The file is named after the preset's
      `name`, so a preset renamed inside the file gets its file renamed too.
    - With WAVE_RIDER_FACTORY_DRAFTS=1, the drafts above are written first,
      replacing any file of the same name. Only for starting over: it
      overwrites a tuned preset with its draft.

    Rebuild afterwards: the factory presets are compiled in. */
TEST_CASE ("Write the factory presets", "[.writefactory]")
{
    const auto dirName = juce::SystemStats::getEnvironmentVariable ("WAVE_RIDER_FACTORY_DIR", {});
    REQUIRE (dirName.isNotEmpty());
    const juce::File dir (dirName);
    REQUIRE (dir.isDirectory());

    if (juce::SystemStats::getEnvironmentVariable ("WAVE_RIDER_FACTORY_DRAFTS", {}) == "1")
    {
        for (const auto& draft : drafts())
        {
            INFO (draft.name);
            PluginProcessor plugin;

            for (const auto& [paramId, value] : draft.settings)
                applySetting (plugin, paramId, value);

            const auto xml = plugin.currentPreset.createXml (meta (draft.name, factoryAuthor, draft.comment));
            REQUIRE (presets::writeFile (fileFor (dir, draft.name), *xml));
        }
    }

    for (const auto& file : dir.findChildFiles (juce::File::findFiles, false, "*" + presets::fileExtension))
    {
        INFO (file.getFullPathName());
        const auto xml = presets::readFile (file);
        REQUIRE (xml != nullptr);
        const auto metadata = presets::readMetadata (*xml);
        REQUIRE (metadata.has_value());
        REQUIRE (metadata->name.isNotEmpty());

        if (metadata->name == presets::initName)
            continue;

        const auto rewritten = rewrite (*xml, meta (metadata->name, metadata->author, metadata->comment));
        const auto target = fileFor (dir, metadata->name);
        REQUIRE (presets::writeFile (target, *rewritten));

        if (target != file)
            REQUIRE (file.deleteFile());
    }

    PluginProcessor plugin;
    const auto init = plugin.currentPreset.createXml (meta (presets::initName, factoryAuthor, "Start here."));
    REQUIRE (presets::writeFile (fileFor (dir, presets::initName), *init));
}
