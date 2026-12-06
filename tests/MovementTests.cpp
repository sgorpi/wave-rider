/*  Wave Rider — tests for MIDI note tracking and slot movement
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/ModSources.h>

#include <map>

using Catch::Approx;

// MIDI note tracking, glide, envelope, LFOs and slot modulation.

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr double a4Period = sampleRate / 440.0; // 109.09 samples

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    juce::MidiBuffer noteOnAt (int note, int sample = 0)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), sample);
        return midi;
    }

    juce::MidiBuffer noteOffAt (int note, int sample = 0)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOff (1, note), sample);
        return midi;
    }

    juce::AudioBuffer<float> makeNoise (int numChannels, int numSamples, juce::int64 seed = 99)
    {
        juce::AudioBuffer<float> buffer (numChannels, numSamples);
        juce::Random random (seed);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                buffer.setSample (ch, i, random.nextFloat() * 1.6f - 0.8f);

        return buffer;
    }

    // Runs silence through the plugin. `midi` goes into the first block.
    void run (PluginProcessor& plugin, int numSamples, juce::MidiBuffer midi = {}, int blockSize = 64)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);

        for (int done = 0; done < numSamples; done += blockSize)
        {
            const auto n = juce::jmin (blockSize, numSamples - done);
            juce::AudioBuffer<float> block (buffer.getArrayOfWritePointers(), 2, n);
            block.clear();
            plugin.processBlock (block, midi);
            midi.clear();
        }
    }

    juce::AudioBuffer<float> processInBlocks (PluginProcessor& plugin, const juce::AudioBuffer<float>& input, int blockSize, const std::function<juce::MidiBuffer (int)>& midiForBlock = {})
    {
        juce::AudioBuffer<float> output;
        output.makeCopyOf (input);

        for (int done = 0, index = 0; done < input.getNumSamples(); done += blockSize, ++index)
        {
            const auto n = juce::jmin (blockSize, input.getNumSamples() - done);
            juce::AudioBuffer<float> block (output.getArrayOfWritePointers(), output.getNumChannels(), done, n);
            auto midi = midiForBlock ? midiForBlock (index) : juce::MidiBuffer();
            plugin.processBlock (block, midi);
        }

        return output;
    }

    double position (const PluginProcessor& plugin, int slot = 0)
    {
        return plugin.getSlotFrame (slot).positionSamples;
    }

    struct FixedTempo : juce::AudioPlayHead
    {
        explicit FixedTempo (double bpmToUse) : bpm (bpmToUse) {}

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            return info;
        }

        double bpm;
    };

    struct NoTempo : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override { return PositionInfo(); }
    };

    // Samples between the rising zero crossings of slot 1's position, seen
    // with a resolution of `step` samples.
    std::vector<int> risingCrossings (PluginProcessor& plugin, int numSamples, int step)
    {
        std::vector<int> crossings;
        double previous = position (plugin);

        for (int done = 0; done < numSamples; done += step)
        {
            run (plugin, step, {}, step);
            const auto now = position (plugin);

            if (previous < 0.0 && now >= 0.0)
                crossings.push_back (done + step);

            previous = now;
        }

        return crossings;
    }
}

//==============================================================================
TEST_CASE ("Note stack: the last note wins and released notes fall back", "[movement][notes]")
{
    NoteStack stack;
    CHECK (stack.top() == -1);

    stack.noteOn (60);
    stack.noteOn (64);
    stack.noteOn (67);
    CHECK (stack.top() == 67);

    CHECK (stack.noteOff (67));
    CHECK (stack.top() == 64);

    // A released note in the middle leaves the top alone.
    stack.noteOn (72);
    CHECK (stack.noteOff (64));
    CHECK (stack.top() == 72);
    CHECK (stack.getNumHeld() == 2);

    // Pressing a held note again moves it to the top without a second entry.
    stack.noteOn (60);
    CHECK (stack.top() == 60);
    CHECK (stack.getNumHeld() == 2);

    CHECK_FALSE (stack.noteOff (11));

    stack.clear();
    CHECK (stack.isEmpty());
}

TEST_CASE ("Note stack: a seventeenth note drops the oldest", "[movement][notes]")
{
    NoteStack stack;

    for (int note = 40; note < 40 + NoteStack::capacity + 1; ++note)
        stack.noteOn (note);

    CHECK (stack.getNumHeld() == NoteStack::capacity);
    CHECK (stack.top() == 40 + NoteStack::capacity);
    CHECK_FALSE (stack.noteOff (40)); // the oldest is gone
    CHECK (stack.noteOff (41));
}

TEST_CASE ("The tracked note starts at 220 Hz and survives the release", "[movement][notes]")
{
    ModSources mod;
    mod.prepare (sampleRate);
    mod.setSettings ({});

    CHECK (mod.advance().periodSamples == Approx (sampleRate / 220.0));

    ModSources::Settings settings;
    settings.glideMs = 0.0f;
    mod.setSettings (settings);

    mod.noteOn (69);
    CHECK (mod.advance().periodSamples == Approx (a4Period));

    mod.noteOn (81);
    CHECK (mod.advance().periodSamples == Approx (a4Period / 2.0));

    // Back to the note that is still held, then nothing held: the period stays.
    mod.noteOff (81);
    CHECK (mod.advance().periodSamples == Approx (a4Period));
    mod.noteOff (69);
    CHECK (mod.advance().periodSamples == Approx (a4Period));

    // A new sample rate keeps the note.
    mod.prepare (96000.0);
    CHECK (mod.advance().periodSamples == Approx (96000.0 / 440.0));
}

TEST_CASE ("MIDI bytes: note on, note off, velocity 0, All Notes Off, All Sound Off", "[movement][notes]")
{
    ModSources mod;
    mod.prepare (sampleRate);
    mod.setSettings ({});

    const auto send = [&mod] (int status, int d1, int d2) {
        const juce::uint8 bytes[] = { (juce::uint8) status, (juce::uint8) d1, (juce::uint8) d2 };
        mod.handleMidi (bytes, 3);
    };

    send (0x93, 60, 100); // any channel
    CHECK (mod.getNotes().top() == 60);
    send (0x90, 60, 0); // note on with velocity 0 is a note off
    CHECK (mod.getNotes().isEmpty());

    send (0x90, 60, 100);
    send (0x90, 62, 100);
    send (0x80, 62, 64);
    CHECK (mod.getNotes().top() == 60);

    send (0x90, 64, 100);
    send (0xb0, 123, 0);
    CHECK (mod.getNotes().isEmpty());
    CHECK (mod.getEnvelope().getStage() == Envelope::Stage::idle); // released at level 0

    send (0x90, 64, 100);
    mod.advance();
    send (0xb0, 120, 0);
    CHECK (mod.getNotes().isEmpty());
    CHECK (mod.getEnvelope().getStage() == Envelope::Stage::release);

    // Other controllers and short messages change nothing.
    send (0x90, 64, 100);
    send (0xb0, 1, 127);
    const juce::uint8 clock[] = { 0xf8 };
    mod.handleMidi (clock, 1);
    CHECK (mod.getNotes().top() == 64);
}

//==============================================================================
TEST_CASE ("Note mode: one cycle of A4 at 48 kHz is 109.09 samples", "[movement][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1Mode", 1.0f);
    setParam (plugin, "slot1PosCycles", 1.0f);
    setParam (plugin, "glideMs", 0.0f);
    plugin.prepareToPlay (sampleRate, 64);

    // Before any note: A3.
    run (plugin, 64);
    CHECK (position (plugin) == Approx (sampleRate / 220.0));

    run (plugin, 64, noteOnAt (69));
    CHECK (position (plugin) == Approx (109.0909).margin (1.0e-3));

    // With no glide a new note is there within the position smoothing time.
    run (plugin, 960, noteOnAt (81));
    CHECK (position (plugin) == Approx (109.0909 / 2.0).margin (1.0e-3));

    // Cycles scale it, and negative cycles look into the past.
    setParam (plugin, "slot1PosCycles", -1.5f);
    run (plugin, 1024);
    CHECK (position (plugin) == Approx (-1.5 * 109.0909 / 2.0).margin (1.0e-3));

    // The other slots are still in Free mode.
    CHECK (position (plugin, 1) == 0.0);
}

TEST_CASE ("A note acts on the sample it arrives at", "[movement][processor]")
{
    const auto input = makeNoise (2, 512);
    const auto at = GENERATE (0, 1, 137, 511);
    CAPTURE (at);

    const auto render = [&input] (int noteSample) {
        PluginProcessor plugin;
        setParam (plugin, "slot1Mode", 1.0f);
        setParam (plugin, "glideMs", 0.0f);
        plugin.prepareToPlay (sampleRate, 512);
        return processInBlocks (plugin, input, 512, [noteSample] (int) { return noteSample >= 0 ? noteOnAt (100, noteSample) : juce::MidiBuffer(); });
    };

    const auto without = render (-1);
    const auto with = render (at);

    int firstDifference = -1;

    for (int i = 0; i < input.getNumSamples() && firstDifference < 0; ++i)
        if (! juce::exactlyEqual (without.getSample (0, i), with.getSample (0, i)))
            firstDifference = i;

    CHECK (firstDifference == at);
}

TEST_CASE ("Glide: half-way through a 500 ms glide the position is between the two notes", "[movement][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1Mode", 1.0f);
    setParam (plugin, "slot1PosCycles", 1.0f);
    setParam (plugin, "glideMs", 500.0f);
    plugin.prepareToPlay (sampleRate, 64);

    const auto from = sampleRate / 220.0;
    const auto to = a4Period;

    run (plugin, 12000, noteOnAt (69)); // 250 ms

    const auto p = position (plugin);
    CHECK (p < from - 10.0);
    CHECK (p > to + 10.0);

    // One-pole with a 500 ms time constant.
    CHECK (p == Approx (to + (from - to) * std::exp (-0.5)).margin (0.05));

    // It arrives in the end.
    run (plugin, 48000 * 5);
    CHECK (position (plugin) == Approx (to).margin (0.01));
}

TEST_CASE ("Switching between Free and Note glides over 20 ms", "[movement][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1PosMs", 10.0f); // 480 samples
    setParam (plugin, "slot1PosCycles", -1.0f); // -218.18 samples at A3
    plugin.prepareToPlay (sampleRate, 1);
    run (plugin, 16, {}, 1);

    const auto freePosition = position (plugin);
    const auto notePosition = -sampleRate / 220.0;
    CHECK (freePosition == Approx (480.0).margin (0.01));

    setParam (plugin, "slot1Mode", 1.0f);

    const auto maxStep = std::abs (notePosition - freePosition) / 960.0;
    double previous = freePosition;
    double worstStep = 0.0;

    for (int i = 0; i < 960; ++i)
    {
        run (plugin, 1, {}, 1);
        worstStep = juce::jmax (worstStep, std::abs (position (plugin) - previous));
        previous = position (plugin);
    }

    CHECK (worstStep <= maxStep * 1.01);
    CHECK (position (plugin) == Approx (notePosition).margin (1.0e-6));

    // Both parameters kept their values.
    setParam (plugin, "slot1Mode", 0.0f);
    run (plugin, 960, {}, 1);
    CHECK (position (plugin) == Approx (freePosition).margin (1.0e-6));
}

//==============================================================================
TEST_CASE ("Envelope stages last as long as their parameters say", "[movement][envelope]")
{
    Envelope env;
    env.prepare (sampleRate);
    env.setParameters (10.0f, 100.0f, 0.25f, 200.0f);

    const auto samplesUntil = [&env] (Envelope::Stage stage) {
        int n = 0;

        while (env.getStage() != stage && n < 1000000)
        {
            env.advance();
            ++n;
        }

        return n;
    };

    CHECK (env.advance() == 0.0f);

    env.noteOn();
    CHECK (samplesUntil (Envelope::Stage::decay) == Approx (480).margin (1));
    CHECK (env.getLevel() == 1.0f);
    CHECK (samplesUntil (Envelope::Stage::sustain) == Approx (4800).margin (1));
    CHECK (env.getLevel() == 0.25f);

    for (int i = 0; i < 1000; ++i)
        CHECK (env.advance() == 0.25f);

    env.noteOff();
    CHECK (samplesUntil (Envelope::Stage::idle) == Approx (9600).margin (2));
    CHECK (env.getLevel() == 0.0f);

    // A release from the middle of the attack takes the full release time too.
    env.noteOn();
    for (int i = 0; i < 240; ++i)
        env.advance();
    env.noteOff();
    CHECK (samplesUntil (Envelope::Stage::idle) == Approx (9600).margin (2));
}

TEST_CASE ("Envelope: stays within 0 .. 1 and a retrigger does not jump", "[movement][envelope]")
{
    Envelope env;
    env.prepare (sampleRate);
    env.setParameters (5.0f, 50.0f, 0.5f, 100.0f);

    juce::Random random (7);
    float previous = 0.0f;
    float worstStep = 0.0f;

    for (int i = 0; i < 200000; ++i)
    {
        if (random.nextInt (700) == 0)
            env.noteOn();
        else if (random.nextInt (900) == 0)
            env.noteOff();

        if (i == 100000)
            env.setParameters (5.0f, 50.0f, 0.9f, 100.0f);

        const auto v = env.advance();
        REQUIRE (v >= 0.0f);
        REQUIRE (v <= 1.0f);
        worstStep = juce::jmax (worstStep, std::abs (v - previous));
        previous = v;
    }

    // The fastest stage is the 5 ms attack: 1 / 240 per sample.
    CHECK (worstStep <= 1.01f / 240.0f);
}

TEST_CASE ("Every note-on retriggers the envelope; it releases with the last note", "[movement][envelope]")
{
    ModSources mod;
    mod.prepare (sampleRate);
    mod.setSettings ({}); // attack 5 ms, decay 200 ms, sustain 50 %, release 300 ms

    const auto advance = [&mod] (int n) {
        for (int i = 0; i < n; ++i)
            mod.advance();
    };

    mod.noteOn (60);
    advance (24000);
    CHECK (mod.getEnvelope().getStage() == Envelope::Stage::sustain);

    mod.noteOn (64);
    CHECK (mod.getEnvelope().getStage() == Envelope::Stage::attack);
    advance (24000);

    // One of two notes released: still sustaining.
    mod.noteOff (64);
    advance (100);
    CHECK (mod.getEnvelope().getStage() == Envelope::Stage::sustain);
    CHECK (mod.getValues().env[0] == 0.5f);

    mod.noteOff (60);
    CHECK (mod.getEnvelope().getStage() == Envelope::Stage::release);
    advance (14400 + 2);
    CHECK (mod.getEnvelope().getStage() == Envelope::Stage::idle);
    CHECK (mod.getValues().env[0] == 0.0f);
}

TEST_CASE ("Envelope depth moves the position: 100 % is 25 ms in Free mode", "[movement][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1EnvDepth", 100.0f);
    setParam (plugin, "slot2On", 1.0f);
    setParam (plugin, "slot2EnvDepth", -50.0f);
    setParam (plugin, "slot2PosMs", 5.0f);
    setParam (plugin, "envAttackMs", 10.0f);
    setParam (plugin, "envDecayMs", 100.0f);
    setParam (plugin, "envSustain", 50.0f);
    setParam (plugin, "envReleaseMs", 200.0f);
    plugin.prepareToPlay (sampleRate, 64);

    run (plugin, 64);
    CHECK (position (plugin) == 0.0);

    // End of the attack: the note arrives 32 samples into the block.
    run (plugin, 512, noteOnAt (60, 32), 512);
    CHECK (position (plugin) == Approx (1200.0).margin (1200.0 * 0.005));
    CHECK (position (plugin, 1) == Approx (240.0 - 600.0).margin (1200.0 * 0.005));

    // Sustain.
    run (plugin, 4800 + 64);
    CHECK (position (plugin) == Approx (600.0).margin (0.01));
    CHECK (position (plugin, 1) == Approx (240.0 - 300.0).margin (0.01));

    // Half-way through the release, then its end.
    run (plugin, 4800, noteOffAt (60), 4800);
    CHECK (position (plugin) == Approx (300.0).margin (0.5));
    run (plugin, 4800 + 64);
    CHECK (position (plugin) == 0.0);
}

//==============================================================================
TEST_CASE ("LFO divisions in quarter notes", "[movement][lfo]")
{
    const auto names = params::lfoDivisionChoices();
    REQUIRE (names.size() == 16);

    const std::map<juce::String, double> expected {
        { "4 bars", 16.0 }, { "2 bars", 8.0 }, { "1 bar", 4.0 }, { "1/2", 2.0 },
        { "1/4", 1.0 }, { "1/8", 0.5 }, { "1/16", 0.25 }, { "1/32", 0.125 },
        { "1/2 dotted", 3.0 }, { "1/4 dotted", 1.5 }, { "1/8 dotted", 0.75 }, { "1/16 dotted", 0.375 },
        { "1/2 triplet", 4.0 / 3.0 }, { "1/4 triplet", 2.0 / 3.0 }, { "1/8 triplet", 1.0 / 3.0 }, { "1/16 triplet", 1.0 / 6.0 }
    };
    REQUIRE (expected.size() == 16);

    for (int i = 0; i < 16; ++i)
    {
        INFO (names[i]);
        REQUIRE (expected.contains (names[i]));
        CHECK (ModSources::divisionQuarterNotes (i) == Approx (expected.at (names[i])));
    }

    SECTION ("the list runs from slow to fast")
    {
        for (int i = 1; i < 16; ++i)
        {
            INFO (names[i - 1] << " before " << names[i]);
            CHECK (ModSources::divisionQuarterNotes (i) < ModSources::divisionQuarterNotes (i - 1));
        }
    }

    ModSources::LfoSettings lfo;
    lfo.rateHz = 3.0f;
    lfo.sync = true;
    lfo.division = names.indexOf ("1/4");
    CHECK (ModSources::lfoRateHz (lfo, 120.0) == Approx (2.0));
    CHECK (ModSources::lfoRateHz (lfo, 0.0) == Approx (3.0)); // no tempo: the Hz rate
    lfo.sync = false;
    CHECK (ModSources::lfoRateHz (lfo, 120.0) == Approx (3.0));
}

TEST_CASE ("A synced LFO at 120 BPM and 1/4 has a period of 0.5 s", "[movement][lfo][processor]")
{
    PluginProcessor plugin;
    FixedTempo tempo (120.0);
    plugin.setPlayHead (&tempo);

    setParam (plugin, "lfo1Sync", 1.0f);
    setParam (plugin, "lfo1Division", (float) params::lfoDivisionChoices().indexOf ("1/4"));
    setParam (plugin, "lfo1RateHz", 7.0f); // ignored while synced
    setParam (plugin, "slot1Lfo1Depth", 100.0f);
    plugin.prepareToPlay (sampleRate, 16);

    const auto crossings = risingCrossings (plugin, 48000 * 3, 16);
    REQUIRE (crossings.size() >= 5);

    for (size_t i = 1; i < crossings.size(); ++i)
        CHECK (crossings[i] - crossings[i - 1] == Approx (24000).margin (16));

    plugin.setPlayHead (nullptr);
}

TEST_CASE ("A synced LFO follows the tempo and falls back to Hz without one", "[movement][lfo][processor]")
{
    struct Case
    {
        int head; // 0 = none, 1 = a play head without tempo, 2 = 90 BPM
        const char* division;
        int period;
    };

    // 90 BPM: 1/8 dotted = 0.75 quarter notes = 0.5 s; 1/4 triplet = 2/3 of 2/3 s.
    const auto c = GENERATE (Case { 0, "1/4", 12000 }, Case { 1, "1/4", 12000 }, Case { 2, "1/8 dotted", 24000 }, Case { 2, "1/4 triplet", 21333 });
    CAPTURE (c.head, c.division);

    PluginProcessor plugin;
    FixedTempo tempo (90.0);
    NoTempo noTempo;
    plugin.setPlayHead (c.head == 0 ? nullptr : (c.head == 1 ? static_cast<juce::AudioPlayHead*> (&noTempo) : &tempo));

    setParam (plugin, "lfo1Sync", 1.0f);
    setParam (plugin, "lfo1Division", (float) params::lfoDivisionChoices().indexOf (c.division));
    setParam (plugin, "lfo1RateHz", 4.0f);
    setParam (plugin, "slot1Lfo1Depth", 100.0f);
    plugin.prepareToPlay (sampleRate, 16);

    const auto crossings = risingCrossings (plugin, 48000 * 2, 16);
    REQUIRE (crossings.size() >= 3);

    for (size_t i = 1; i < crossings.size(); ++i)
        CHECK (crossings[i] - crossings[i - 1] == Approx (c.period).margin (16));

    plugin.setPlayHead (nullptr);
}

TEST_CASE ("LFO shapes stay within -1 .. +1 and have the right form", "[movement][lfo]")
{
    const auto shape = GENERATE (0, 1, 2, 3, 4, 5);
    const auto rate = GENERATE (0.01, 1.0, 50.0);
    CAPTURE (shape, rate);

    Lfo lfo;
    lfo.setShape (shape);
    lfo.prepare (sampleRate, 3);
    lfo.setRate (rate);

    float lo = 0.0f, hi = 0.0f;

    for (int i = 0; i < 96000; ++i)
    {
        const auto v = lfo.advance();
        lo = juce::jmin (lo, v);
        hi = juce::jmax (hi, v);
    }

    CHECK (lo >= -1.0f);
    CHECK (hi <= 1.0f);

    // Bipolar: at a rate with whole cycles in the run, both halves are used.
    if (rate >= 1.0 && shape != Lfo::sampleAndHold)
    {
        CHECK (lo < -0.9f);
        CHECK (hi > 0.9f);
    }
}

TEST_CASE ("LFO shape values at quarter phases", "[movement][lfo]")
{
    const auto at = [] (int shape, double phase) { return Lfo::valueAt (shape, phase, 0.3f); };

    CHECK (at (Lfo::sine, 0.0) == Approx (0.0f).margin (1e-6));
    CHECK (at (Lfo::sine, 0.25) == Approx (1.0f));
    CHECK (at (Lfo::sine, 0.75) == Approx (-1.0f));

    CHECK (at (Lfo::triangle, 0.0) == Approx (0.0f).margin (1e-6));
    CHECK (at (Lfo::triangle, 0.25) == Approx (1.0f));
    CHECK (at (Lfo::triangle, 0.5) == Approx (0.0f).margin (1e-6));
    CHECK (at (Lfo::triangle, 0.75) == Approx (-1.0f));

    CHECK (at (Lfo::sawUp, 0.0) == Approx (-1.0f));
    CHECK (at (Lfo::sawUp, 0.75) == Approx (0.5f));
    CHECK (at (Lfo::sawDown, 0.0) == Approx (1.0f));
    CHECK (at (Lfo::sawDown, 0.75) == Approx (-0.5f));

    CHECK (at (Lfo::square, 0.25) == 1.0f);
    CHECK (at (Lfo::square, 0.75) == -1.0f);

    CHECK (at (Lfo::sampleAndHold, 0.1) == 0.3f);
    CHECK (at (Lfo::sampleAndHold, 0.9) == 0.3f);
}

TEST_CASE ("Sample & Hold changes value once per cycle", "[movement][lfo]")
{
    Lfo lfo;
    lfo.setShape (Lfo::sampleAndHold);
    lfo.prepare (sampleRate, 11);
    lfo.setRate (10.0); // 4800 samples per cycle

    std::vector<float> cycleValues;

    for (int cycle = 0; cycle < 50; ++cycle)
    {
        float atQuarter = 0.0f;
        int changes = 0;
        float previous = 0.0f;

        for (int i = 0; i < 4800; ++i)
        {
            const auto v = lfo.advance();

            // After the 1 ms jump limit the value holds until the cycle ends.
            if (i == 1200)
                atQuarter = v;

            if (i > 1200 && ! juce::exactlyEqual (v, previous))
                ++changes;

            previous = v;
        }

        CHECK (changes == 0);
        cycleValues.push_back (atQuarter);
    }

    int distinct = 0;

    for (size_t i = 1; i < cycleValues.size(); ++i)
        if (! juce::exactlyEqual (cycleValues[i], cycleValues[i - 1]))
            ++distinct;

    CHECK (distinct == 49);
}

TEST_CASE ("LFO jumps are spread over 1 ms", "[movement][lfo]")
{
    const auto shape = GENERATE ((int) Lfo::square, (int) Lfo::sawUp, (int) Lfo::sawDown, (int) Lfo::sampleAndHold);
    CAPTURE (shape);

    Lfo lfo;
    lfo.setShape (shape);
    lfo.prepare (sampleRate, 5);
    lfo.setRate (20.0);

    float previous = lfo.advance();
    float worst = 0.0f;

    for (int i = 0; i < 48000; ++i)
    {
        const auto v = lfo.advance();
        worst = juce::jmax (worst, std::abs (v - previous));
        previous = v;
    }

    CHECK (worst <= 2.0f / 48.0f * 1.001f);
}

TEST_CASE ("LFO depth: 100 % is 25 ms in Free mode and 2 cycles in Note mode", "[movement][processor]")
{
    PluginProcessor plugin;

    // A square LFO that stays in its first, positive half for the whole test.
    setParam (plugin, "lfo1Shape", 4.0f);
    setParam (plugin, "lfo1RateHz", 0.01f);
    setParam (plugin, "lfo2Shape", 4.0f);
    setParam (plugin, "lfo2RateHz", 0.01f);

    setParam (plugin, "slot1PosMs", 2.0f);
    setParam (plugin, "slot1Lfo1Depth", 50.0f);
    setParam (plugin, "slot1InjectLink", 1.0f);

    setParam (plugin, "slot2Mode", 1.0f);
    setParam (plugin, "slot2PosCycles", 1.0f);
    setParam (plugin, "slot2Lfo1Depth", 50.0f);
    setParam (plugin, "slot2Lfo2Depth", -25.0f);

    plugin.prepareToPlay (sampleRate, 64);
    run (plugin, 64);

    CHECK (position (plugin, 0) == Approx (96.0 + 600.0).margin (0.05));
    CHECK (position (plugin, 1) == Approx ((1.0 + 1.0 - 0.5) * sampleRate / 220.0).margin (0.05));

    // Link follows the modulated position.
    CHECK (plugin.getSlotFrame (0).injectSamples == position (plugin, 0));

    // A depth change is smoothed over 20 ms.
    setParam (plugin, "slot1Lfo1Depth", -100.0f);
    run (plugin, 64);
    CHECK (position (plugin, 0) > 96.0 - 1200.0 + 500.0);
    run (plugin, 960);
    CHECK (position (plugin, 0) == Approx (96.0 - 1200.0).margin (0.05));
}

//==============================================================================
TEST_CASE ("With all depths at 0 and Free mode, the sources do not touch the audio", "[movement][processor]")
{
    const auto input = makeNoise (2, 48000);

    const auto render = [&input] (bool busy) {
        PluginProcessor plugin;
        FixedTempo tempo (133.0);

        setParam (plugin, "slot1PosMs", 0.37f);
        setParam (plugin, "slot2On", 1.0f);
        setParam (plugin, "slot2PosMs", -1.2f);
        setParam (plugin, "slot2InjectMs", 3.3f);
        setParam (plugin, "slot3On", 1.0f);
        setParam (plugin, "slot3InjectLink", 1.0f);
        setParam (plugin, "slot3PosMs", 4.0f);

        if (busy)
        {
            plugin.setPlayHead (&tempo);
            setParam (plugin, "glideMs", 300.0f);
            setParam (plugin, "lfo1RateHz", 31.0f);
            setParam (plugin, "lfo1Shape", 5.0f);
            setParam (plugin, "lfo2Sync", 1.0f);
            setParam (plugin, "lfo2Shape", 4.0f);
            setParam (plugin, "lfo2Division", (float) params::lfoDivisionChoices().indexOf ("1/32"));
            setParam (plugin, "envAttackMs", 1.0f);
            setParam (plugin, "envSustain", 100.0f);

            for (int n = 1; n <= 4; ++n)
            {
                const auto id = "slot" + juce::String (n);
                setParam (plugin, id + "PosCycles", 3.0f);

                // The inject depths at 0 leave the offset alone too.
                setParam (plugin, id + "InjectLfo1Depth", 0.0f);
                setParam (plugin, id + "InjectLfo2Depth", 0.0f);
                setParam (plugin, id + "InjectEnvDepth", 0.0f);
            }
        }

        plugin.prepareToPlay (sampleRate, 480);

        auto output = processInBlocks (plugin, input, 480, [busy] (int block) {
            juce::MidiBuffer midi;

            if (busy && block % 7 == 1)
                midi.addEvent (juce::MidiMessage::noteOn (1, 40 + block, 0.5f), 100 + block);

            if (busy && block % 7 == 4)
                midi.addEvent (juce::MidiMessage::noteOff (1, 40 + block - 3), 17);

            return midi;
        });

        plugin.setPlayHead (nullptr);
        return output;
    };

    const auto quiet = render (false);
    const auto busy = render (true);

    bool identical = true;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < input.getNumSamples(); ++i)
            identical = identical && juce::exactlyEqual (quiet.getSample (ch, i), busy.getSample (ch, i));

    CHECK (identical);
    CHECK (quiet.getMagnitude (0, 48000) > 0.1f);
}

TEST_CASE ("Modulated and note-tracked slots stay finite and under the ceiling", "[movement][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "polyDegree", 8.0f);
    setParam (plugin, "polyWindowMs", 0.1f);
    setParam (plugin, "lfo1RateHz", 50.0f);
    setParam (plugin, "lfo1Shape", 4.0f);
    setParam (plugin, "lfo2RateHz", 37.0f);
    setParam (plugin, "lfo2Shape", 5.0f);
    setParam (plugin, "envAttackMs", 0.1f);

    for (int n = 1; n <= 4; ++n)
    {
        const auto id = "slot" + juce::String (n);
        setParam (plugin, id + "On", 1.0f);
        setParam (plugin, id + "Mode", (float) (n % 2));
        setParam (plugin, id + "PosCycles", n > 2 ? 4.0f : -4.0f);
        setParam (plugin, id + "PosMs", 50.0f);
        setParam (plugin, id + "Lfo1Depth", 100.0f);
        setParam (plugin, id + "Lfo2Depth", -100.0f);
        setParam (plugin, id + "EnvDepth", 100.0f);
        setParam (plugin, id + "InjectLink", (float) (n / 3));
    }

    plugin.prepareToPlay (sampleRate, 256);

    const auto input = makeNoise (2, 48000);
    const auto output = processInBlocks (plugin, input, 256, [] (int block) {
        // The lowest and the highest note in turn.
        return block % 20 == 0 ? noteOnAt (block % 40 == 0 ? 0 : 127, 3) : juce::MidiBuffer();
    });

    bool finite = true;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < output.getNumSamples(); ++i)
            finite = finite && std::isfinite (output.getSample (ch, i));

    CHECK (finite);
    CHECK (output.getMagnitude (0, output.getNumSamples()) <= PluginProcessor::safetyCeiling);
}

TEST_CASE ("processBlock does not allocate with MIDI, a play head and modulation", "[movement][processor]")
{
    PluginProcessor plugin;
    FixedTempo tempo (120.0);
    plugin.setPlayHead (&tempo);

    setParam (plugin, "lfo1Sync", 1.0f);
    setParam (plugin, "slot1Lfo1Depth", 30.0f);
    setParam (plugin, "slot1EnvDepth", 30.0f);
    setParam (plugin, "slot2On", 1.0f);
    setParam (plugin, "slot2Mode", 1.0f);
    plugin.prepareToPlay (sampleRate, 512);

    auto buffer = makeNoise (2, 512);

    // Built before counting; a long SysEx message is in there as well.
    juce::MidiBuffer midi;
    midi.ensureSize (4096);
    const juce::uint8 sysex[64] = { 0x7d };
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 10);
    midi.addEvent (juce::MidiMessage::createSysExMessage (sysex, 64), 20);
    midi.addEvent (juce::MidiMessage::noteOn (2, 72, 1.0f), 200);
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 300);
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 500);

    int allocations = 0;

    for (int block = 0; block < 20; ++block)
    {
        const AllocationCounter counter;
        plugin.processBlock (buffer, midi);
        allocations += counter.count();
    }

    CHECK (allocations == 0);
    plugin.setPlayHead (nullptr);
}

TEST_CASE ("prepareToPlay releases held notes but keeps the tracked note", "[movement][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1Mode", 1.0f);
    setParam (plugin, "slot1PosCycles", 1.0f);
    plugin.prepareToPlay (sampleRate, 64);
    run (plugin, 4800, noteOnAt (69));
    CHECK (plugin.getModSources().getNotes().top() == 69);

    plugin.prepareToPlay (96000.0, 64);
    CHECK (plugin.getModSources().getNotes().isEmpty());
    CHECK (plugin.getModSources().getEnvelope().getStage() == Envelope::Stage::idle);

    run (plugin, 64);
    CHECK (position (plugin) == Approx (96000.0 / 440.0).margin (1.0e-6));
}
