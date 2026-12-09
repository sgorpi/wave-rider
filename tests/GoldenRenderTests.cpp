/*  Wave Rider — golden render: exact output against a stored reference
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/ManualClock.h"
#include "helpers/ParameterHelpers.h"

#include <PluginProcessor.h>
#include <catch2/catch_test_macros.hpp>
#include <dsp/ScopeSnapshot.h>

// A safety net for refactors that must not change the sound. `[.golden-write]`
// renders fixed cases and writes the raw output to build/golden-reference/;
// `[.golden]` renders them again and compares byte for byte. Any difference,
// even in the last bit, fails. See docs/development.md, "Golden render".

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int numChannels = 2;
    const std::array<int, 2> blockSizes { 512, 437 };

    juce::File referenceFolder()
    {
        // Next to the test binary, so it does not depend on the working folder.
        return juce::File::getSpecialLocation (juce::File::currentExecutableFile)
            .getParentDirectory()
            .getChildFile ("golden-reference");
    }

    //==============================================================================
    // The calls that later refactors move. Keep each in one place.

    void openScope (PluginProcessor& plugin) { plugin.getScope().addViewer(); }
    void closeScope (PluginProcessor& plugin) { plugin.getScope().removeViewer(); }
    ScopeExchange& scopeExchangeOf (PluginProcessor& plugin) { return plugin.getScope().getExchange(); }

    void loadPreset (PluginProcessor& plugin, const presets::Identity& identity)
    {
        REQUIRE (plugin.currentPreset.load (identity));
    }

    void serviceLoad (PluginProcessor& plugin) { plugin.currentPreset.service(); }

    //==============================================================================
    /** Seeded noise plus a log sine sweep, 30 Hz to 12 kHz over 2 s and
        back. Each channel has its own noise and sweep phase. */
    struct Input
    {
        explicit Input (int channel)
            : random (2026 + channel), phase (0.7 * channel)
        {
        }

        float next()
        {
            constexpr double sweepSeconds = 2.0, lo = 30.0, hi = 12000.0;
            const auto t = std::fmod ((double) n++ / sampleRate, 2.0 * sweepSeconds);
            const auto tri = t < sweepSeconds ? t / sweepSeconds : 2.0 - t / sweepSeconds;
            const auto hz = lo * std::pow (hi / lo, tri);
            phase += juce::MathConstants<double>::twoPi * hz / sampleRate;
            phase = std::fmod (phase, juce::MathConstants<double>::twoPi);

            const auto noise = random.nextFloat() * 2.0f - 1.0f;
            return (float) (0.35 * std::sin (phase)) + 0.15f * noise;
        }

        juce::Random random;
        double phase;
        juce::int64 n = 0;
    };

    /** Raw bytes, appended in native order. */
    struct Recording
    {
        template <typename T>
        void add (T value)
        {
            static_assert (std::is_trivially_copyable_v<T>);
            bytes.append (&value, sizeof (T));
        }

        juce::MemoryBlock bytes;
    };

    /** What happens at one block boundary: called with the sample position
        of the block about to run. */
    using Script = std::function<void (PluginProcessor&, juce::int64 position)>;

    /** A rendered case: the interleaved float32 output, and for the scope
        case the published snapshots with the byte offset of each. */
    struct Render
    {
        Recording audio;
        Recording scope;
        std::vector<size_t> snapshotOffsets;
    };

    void dumpSnapshot (Render& render, const ScopeSnapshot& s)
    {
        render.snapshotOffsets.push_back (render.scope.bytes.getSize());
        auto& r = render.scope;
        r.add ((juce::int32) render.snapshotOffsets.size());
        r.add ((juce::int32) s.numSamples);
        r.add ((juce::int32) s.futureSamples);
        r.add (s.sampleRate);
        r.add ((juce::int32) s.windowSamples);
        r.add ((juce::int32) s.degree);
        r.add ((juce::int32) s.lookbackSamples);

        for (const auto c : s.coefficients)
            r.add (c);

        for (const auto& slot : s.slots)
        {
            r.add ((juce::int32) (slot.on ? 1 : 0));
            r.add (slot.positionSamples);
            r.add (slot.injectSamples);
            r.add (slot.reachLow);
            r.add (slot.reachHigh);
            r.add (slot.injectReachLow);
            r.add (slot.injectReachHigh);
        }

        for (int i = 0; i < s.numSamples; ++i)
            r.add (s.samples[(size_t) i]);
    }

    /** Runs `plugin` for `seconds` in blocks of `blockSize`, calling the
        script before each block and handing it MIDI from `notes` (sample
        position, note number; velocity 0 is a note-off). */
    Render render (PluginProcessor& plugin, int blockSize, double seconds, const Script& script, const std::vector<std::pair<juce::int64, int>>& notes = {}, bool withScope = false)
    {
        const auto total = (juce::int64) std::llround (seconds * sampleRate);
        std::array<Input, numChannels> inputs { Input (0), Input (1) };
        juce::AudioBuffer<float> buffer (numChannels, blockSize);
        Render result;

        for (juce::int64 position = 0; position < total; position += blockSize)
        {
            const auto length = (int) std::min<juce::int64> (blockSize, total - position);
            buffer.setSize (numChannels, length, false, false, true);

            if (script)
                script (plugin, position);

            for (int i = 0; i < length; ++i)
                for (int ch = 0; ch < numChannels; ++ch)
                    buffer.setSample (ch, i, inputs[(size_t) ch].next());

            juce::MidiBuffer midi;

            for (const auto& [at, note] : notes)
                if (at >= position && at < position + length)
                    midi.addEvent (note > 0 ? juce::MidiMessage::noteOn (1, note, 0.8f)
                                            : juce::MidiMessage::noteOff (1, -note),
                        (int) (at - position));

            plugin.processBlock (buffer, midi);

            for (int i = 0; i < length; ++i)
                for (int ch = 0; ch < numChannels; ++ch)
                    result.audio.add (buffer.getSample (ch, i));

            if (withScope && scopeExchangeOf (plugin).fetch())
                dumpSnapshot (result, scopeExchangeOf (plugin).getReadBuffer());
        }

        return result;
    }

    juce::int64 at (double seconds) { return (juce::int64) std::llround (seconds * sampleRate); }

    /** True once, for the first block that starts at or after `seconds`. */
    bool reached (juce::int64 position, int blockSize, double seconds)
    {
        const auto t = at (seconds);
        return position >= t && position - blockSize < t;
    }

    //==============================================================================
    struct Case
    {
        juce::String name;
        std::function<Render (int blockSize)> run;
    };

    std::vector<Case> cases()
    {
        std::vector<Case> list;

        // Every factory preset for two seconds, with notes for the envelopes.
        const std::vector<std::pair<juce::int64, int>> notes {
            { at (0.25), 48 }, { at (0.6), 55 }, { at (1.0), -48 }, { at (1.2), -55 }, { at (1.4), 60 }, { at (1.8), -60 }
        };

        const PresetLibrary library;

        for (const auto& entry : library.getFactoryPresets())
        {
            list.push_back ({ "factory-" + entry.identity.name.replaceCharacter (' ', '-'),
                [identity = entry.identity, notes] (int blockSize) {
                    PluginProcessor plugin;
                    loadPreset (plugin, identity); // no audio yet: applies at once
                    plugin.prepareToPlay (sampleRate, blockSize);
                    return render (plugin, blockSize, 2.0, {}, notes);
                } });
        }

        // Degree, window, Lookback, bypass, Peak cut and Tame changes while playing.
        list.push_back ({ "scripted", [] (int blockSize) {
                             PluginProcessor plugin;
                             setParam (plugin, "slot1PosMs", 0.4f);
                             setParam (plugin, "slot2On", 1.0f);
                             setParam (plugin, "slot2PosMs", -1.5f);
                             setParam (plugin, "slot2InjectMs", 2.0f);
                             setParam (plugin, "slot2GainDb", -6.0f);
                             setParam (plugin, "slot2Lfo1Depth", 1.0f);
                             setParam (plugin, "lfo1RateHz", 3.0f);
                             plugin.prepareToPlay (sampleRate, blockSize);

                             // The degree fade (10 ms, 480 samples) outlasts a block of
                             // 437, so there the change at 0.309 s comes during it.
                             struct Event
                             {
                                 double seconds;
                                 const char* paramId;
                                 float value;
                             };

                             static const std::vector<Event> events {
                                 { 0.300, "polyDegree", 6.0f },
                                 { 0.309, "polyDegree", 2.0f },
                                 { 0.400, "polyDegree", 7.0f },
                                 { 0.500, "polyWindowMs", 8.0f },
                                 { 0.700, "lookback", 1.0f },
                                 { 0.900, "bypass", 1.0f },
                                 { 1.100, "bypass", 0.0f },
                                 { 1.300, "peakCutDb", -9.0f },
                                 { 1.300, "slot1Tame", 1.0f },
                                 { 1.300, "slot2Tame", 1.0f },
                                 { 1.500, "polyDegree", 4.0f },
                                 { 1.700, "polyWindowMs", 1.0f },
                             };

                             const Script script = [blockSize] (PluginProcessor& p, juce::int64 position) {
                                 for (const auto& e : events)
                                     if (reached (position, blockSize, e.seconds))
                                         setParam (p, e.paramId, e.value);
                             };

                             return render (plugin, blockSize, 2.0, script);
                         } });

        // Preset loads while playing: the dip, with the load serviced between blocks.
        list.push_back ({ "preset-load", [] (int blockSize) {
                             ManualClock clock; // the load never times out
                             PluginProcessor plugin { clock };
                             const auto& factory = plugin.presetLibrary.getFactoryPresets();
                             REQUIRE (factory.size() >= 3);
                             loadPreset (plugin, factory[0].identity);
                             plugin.prepareToPlay (sampleRate, blockSize);

                             const Script script = [blockSize, &factory] (PluginProcessor& p, juce::int64 position) {
                                 serviceLoad (p);

                                 if (reached (position, blockSize, 0.5))
                                     loadPreset (p, factory[1].identity);
                                 if (reached (position, blockSize, 1.2))
                                     loadPreset (p, factory[2].identity);
                                 if (reached (position, blockSize, 1.205))
                                     loadPreset (p, factory[1].identity); // replaces the waiting one
                             };

                             return render (plugin, blockSize, 2.0, script, { { at (0.1), 50 }, { at (1.5), -50 } });
                         } });

        // A scope opened partway, closed, and opened again.
        list.push_back ({ "scope", [] (int blockSize) {
                             PluginProcessor plugin;
                             setParam (plugin, "polyDegree", 5.0f);
                             setParam (plugin, "slot1PosMs", 0.5f);
                             setParam (plugin, "slot1Lfo1Depth", 0.5f);
                             setParam (plugin, "slot2On", 1.0f);
                             setParam (plugin, "slot2PosMs", -2.0f);
                             setParam (plugin, "slot2InjectMs", 1.0f);
                             setParam (plugin, "slot2InjectLfo1Depth", 0.5f);
                             setParam (plugin, "lfo1RateHz", 2.0f);
                             setParam (plugin, "lookback", 1.0f);
                             plugin.prepareToPlay (sampleRate, blockSize);

                             const Script script = [blockSize] (PluginProcessor& p, juce::int64 position) {
                                 if (reached (position, blockSize, 0.4))
                                     openScope (p);
                                 if (reached (position, blockSize, 1.0))
                                     closeScope (p);
                                 if (reached (position, blockSize, 1.2))
                                     openScope (p);
                                 if (reached (position, blockSize, 1.5))
                                     setParam (p, "polyDegree", 3.0f);
                             };

                             auto result = render (plugin, blockSize, 2.0, script, {}, true);
                             closeScope (plugin);
                             return result;
                         } });

        return list;
    }

    juce::File fileFor (const juce::String& caseName, int blockSize, const juce::String& part)
    {
        return referenceFolder().getChildFile (caseName + "-" + juce::String (blockSize) + part);
    }

    /** Byte-for-byte comparison. On a difference, reports where. */
    void compare (const juce::String& what, const juce::MemoryBlock& actual, const juce::File& file, const std::function<juce::String (size_t byte)>& describe)
    {
        INFO (what);

        if (!file.existsAsFile())
            FAIL ("No reference " << file.getFullPathName() << ". Write it with [.golden-write] (docs/development.md, \"Golden render\").");

        juce::MemoryBlock expected;
        REQUIRE (file.loadFileAsData (expected));

        const auto size = std::min (expected.getSize(), actual.getSize());
        const auto* a = static_cast<const char*> (actual.getData());
        const auto* e = static_cast<const char*> (expected.getData());
        const auto first = (size_t) (std::mismatch (a, a + size, e).first - a);

        if (first < size)
            FAIL_CHECK ("First difference: " << describe (first));

        if (expected.getSize() != actual.getSize())
            FAIL_CHECK ("Length " << actual.getSize() << " bytes, reference " << expected.getSize());
    }

    void runCases (bool write)
    {
        juce::ScopedNoDenormals noDenormals; // as a host's audio thread

        if (write)
            REQUIRE (referenceFolder().createDirectory());

        for (const auto& c : cases())
        {
            for (const auto blockSize : blockSizes)
            {
                const auto name = c.name + " at block size " + juce::String (blockSize);
                const auto result = c.run (blockSize);
                const auto audioFile = fileFor (c.name, blockSize, ".f32");
                const auto scopeFile = fileFor (c.name, blockSize, "-scope.bin");
                const auto hasScope = result.scope.bytes.getSize() > 0;

                if (write)
                {
                    REQUIRE (audioFile.replaceWithData (result.audio.bytes.getData(), result.audio.bytes.getSize()));

                    if (hasScope)
                        REQUIRE (scopeFile.replaceWithData (result.scope.bytes.getData(), result.scope.bytes.getSize()));

                    continue;
                }

                compare (name, result.audio.bytes, audioFile, [] (size_t byte) {
                    const auto value = byte / sizeof (float);
                    return "sample " + juce::String ((juce::int64) (value / numChannels)) + ", channel "
                           + juce::String ((int) (value % numChannels));
                });

                if (hasScope || scopeFile.existsAsFile())
                    compare (name + ", scope", result.scope.bytes, scopeFile, [&result] (size_t byte) {
                        const auto& offsets = result.snapshotOffsets;
                        const auto it = std::upper_bound (offsets.begin(), offsets.end(), byte);
                        const auto index = (int) (it - offsets.begin());
                        return "snapshot " + juce::String (index) + ", byte " + juce::String ((juce::int64) (byte - offsets[(size_t) juce::jmax (0, index - 1)]));
                    });
            }
        }
    }
}

TEST_CASE ("Golden render: write the reference", "[.golden-write]")
{
    runCases (true);
}

TEST_CASE ("Golden render: the output matches the reference exactly", "[.golden]")
{
    runCases (false);
}
