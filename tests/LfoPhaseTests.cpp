/*  Wave Rider — tests for LFO phase, sync and restart
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <Parameters.h>
#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/ModSources.h>

using Catch::Approx;

// LFO phase offset, the phase tied to the host transport, and
// the note restart. See architecture.md, "LFO phase and the transport".

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int slewSamples = 48; // Lfo::jumpSeconds at 48 kHz: any jump is done after this

    double frac (double x) { return x - std::floor (x); }

    /** A host transport that a test moves by hand. It advances by the
        samples of each block, integrating the tempo per sample, like a host
        with tempo automation. */
    struct FakeHost : juce::AudioPlayHead
    {
        bool playing = true;
        double bpm = 120.0;
        double bpmPerSample = 0.0; // a tempo ramp inside the host
        double ppq = 0.0;
        juce::int64 time = 0;
        double ppqJitter = 0.0; // added to the reported ppq, like a host's rounding

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setIsPlaying (playing);
            info.setBpm (bpm);
            info.setPpqPosition (ppq + ppqJitter);
            info.setTimeInSamples (time);
            info.setTimeInSeconds ((double) time / sampleRate);
            return info;
        }

        ModSources::Transport transport() const
        {
            ModSources::Transport t;
            t.playing = playing;
            t.bpm = bpm;
            t.ppq = ppq + ppqJitter;
            t.timeInSamples = time;
            return t;
        }

        void locate (double seconds)
        {
            time = juce::roundToInt (seconds * sampleRate);
            ppq = seconds * bpm / 60.0;
        }

        void advance (int numSamples)
        {
            if (! playing)
                return;

            for (int i = 0; i < numSamples; ++i)
            {
                ppq += bpm / (60.0 * sampleRate);
                bpm += bpmPerSample;
            }

            time += numSamples;
        }
    };

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    // Runs one block of silence through the plugin and moves the host on.
    void runBlock (PluginProcessor& plugin, FakeHost& host, int numSamples, juce::MidiBuffer midi = {})
    {
        juce::AudioBuffer<float> buffer (2, numSamples);
        buffer.clear();
        plugin.processBlock (buffer, midi);
        host.advance (numSamples);
    }

    float lfo1 (const PluginProcessor& plugin)
    {
        return plugin.getModSources().getValues().lfo[0];
    }

    ModSources::Settings lfoSettings (int shape, bool sync, int division, float rateHz, float phaseDegrees = 0.0f, int restart = ModSources::song)
    {
        ModSources::Settings s;
        auto& lfo = s.lfos[0];
        lfo.shape = shape;
        lfo.sync = sync;
        lfo.division = division;
        lfo.rateHz = rateHz;
        lfo.phaseDegrees = phaseDegrees;
        lfo.restart = restart;
        return s;
    }

    /** A ModSources at `settings`, with the phase offset already at its
        target. */
    void prepare (ModSources& mod, const ModSources::Settings& settings)
    {
        mod.prepare (sampleRate);
        mod.setSettings (settings);
        mod.reset();
    }

    /** One block: settings with the host's transport, then `numSamples`
        advances. Returns LFO 1 at the first sample. */
    float block (ModSources& mod, ModSources::Settings settings, FakeHost& host, int numSamples, std::vector<float>* out = nullptr)
    {
        settings.transport = host.transport();
        mod.setSettings (settings);

        float first = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto v = mod.advance().lfo[0];

            if (i == 0)
                first = v;

            if (out != nullptr)
                out->push_back (v);
        }

        host.advance (numSamples);
        return first;
    }

    const int quarter = params::lfoDivisionChoices().indexOf ("1/4");
    const int sixteenth = params::lfoDivisionChoices().indexOf ("1/16");
}

//==============================================================================
TEST_CASE ("The Restart choices match ModSources", "[lfophase]")
{
    const auto choices = params::lfoRestartChoices();
    REQUIRE (choices.size() == ModSources::numRestarts);
    CHECK (choices[ModSources::song] == "Song");
    CHECK (choices[ModSources::everyNote] == "Every note");
    CHECK (choices[ModSources::firstNote] == "First note");
}

TEST_CASE ("Switching Sync on at different moments gives the same LFO afterwards", "[lfophase][processor]")
{
    // The LFO phase must not depend on when Sync was switched on.
    PluginProcessor early, late;
    FakeHost earlyHost, lateHost;
    early.setPlayHead (&earlyHost);
    late.setPlayHead (&lateHost);

    for (auto* plugin : { &early, &late })
    {
        setParam (*plugin, "lfo1RateHz", 3.3f); // a free-running phase that differs from the song
        setParam (*plugin, "lfo1Division", (float) quarter);
        plugin->prepareToPlay (sampleRate, 64);
    }

    constexpr int blockSize = 64;
    int compared = 0;

    for (int b = 0; b < 600; ++b)
    {
        if (b == 10)
            setParam (early, "lfo1Sync", 1.0f);

        if (b == 237)
            setParam (late, "lfo1Sync", 1.0f);

        runBlock (early, earlyHost, blockSize);
        runBlock (late, lateHost, blockSize);

        if (b == 100)
            CHECK (std::abs (lfo1 (early) - lfo1 (late)) > 0.01f); // the test means something

        if (b > 237 + 1)
        {
            CHECK (lfo1 (early) == lfo1 (late));
            ++compared;
        }
    }

    CHECK (compared > 300);

    early.setPlayHead (nullptr);
    late.setPlayHead (nullptr);
}

TEST_CASE ("A synced LFO is locked to the song position at every block", "[lfophase]")
{
    const auto shape = GENERATE ((int) Lfo::sine, (int) Lfo::triangle);
    const auto degrees = GENERATE (0.0f, 45.0f, 300.0f);
    CAPTURE (shape, degrees);

    const auto settings = lfoSettings (shape, true, quarter, 1.0f, degrees);
    ModSources mod;
    prepare (mod, settings);

    juce::Random random (17);
    FakeHost host;
    host.ppq = 1234.5678;
    host.time = 9876543;

    for (int b = 0; b < 400; ++b)
    {
        // The host's rounding: the block-start position wanders a little
        // around the integrated one.
        host.ppqJitter = (random.nextDouble() - 0.5) * 1.0e-4;

        const auto ppq = host.ppq + host.ppqJitter;
        const auto first = block (mod, settings, host, 16 + random.nextInt (1000));

        if (b > 2) // after the first snap and its slew (3 blocks of at least 16 samples)
        {
            const auto expected = Lfo::valueAt (shape, frac (ppq / 1.0 + degrees / 360.0), 0.0f);
            CHECK (first == Approx (expected).margin (1.0e-5));
        }
    }
}

TEST_CASE ("A synced LFO follows the song position through a tempo change", "[lfophase]")
{
    const auto settings = lfoSettings (Lfo::sine, true, sixteenth, 1.0f);
    ModSources mod;
    prepare (mod, settings);

    // 120 BPM falling to 90 BPM over 2 s inside the host. The plugin only
    // sees the tempo at each block start, so on its own it would drift.
    FakeHost host;
    host.bpmPerSample = -30.0 / (2.0 * sampleRate);

    constexpr int blockSize = 2048;
    double worstDrift = 0.0;

    for (int b = 0; b < 60; ++b)
    {
        if (host.bpm <= 90.0)
            host.bpmPerSample = 0.0;

        auto s = settings;
        s.transport = host.transport();
        mod.setSettings (s);

        // At the block start the phase is the song position.
        CHECK (mod.getLfo (0).getPhase() == Approx (host.ppq / 0.25).margin (1.0e-9));

        for (int i = 0; i < blockSize; ++i)
            mod.advance();

        host.advance (blockSize);
        worstDrift = juce::jmax (worstDrift, std::abs (mod.getLfo (0).getPhase() - host.ppq / 0.25));
    }

    // Integrating the block-start tempo does drift during the ramp, and the
    // lock at each block corrects it.
    CHECK (worstDrift > 1.0e-4);
    CHECK (host.bpm < 91.0);
}

TEST_CASE ("Hz mode: playing the same passage again gives the same LFO", "[lfophase]")
{
    // Same instance, played twice from 10 s. In between: stopped
    // free-running, other rates, and playing somewhere else.
    auto settings = lfoSettings (Lfo::triangle, false, quarter, 2.0f, 30.0f);
    ModSources mod;
    prepare (mod, settings);

    FakeHost host;
    std::vector<float> first, second;

    host.locate (10.0);

    for (int b = 0; b < 750; ++b)
        block (mod, settings, host, 64, &first);

    // Stop, change the rate, free-run, play elsewhere at another rate.
    host.playing = false;
    settings.lfos[0].rateHz = 0.37f;

    for (int b = 0; b < 333; ++b)
        block (mod, settings, host, 64);

    host.playing = true;
    host.locate (42.0);
    settings.lfos[0].rateHz = 7.1f;

    for (int b = 0; b < 100; ++b)
        block (mod, settings, host, 64);

    host.playing = false;

    for (int b = 0; b < 77; ++b)
        block (mod, settings, host, 64);

    // Back to the first passage, with the first rate.
    settings.lfos[0].rateHz = 2.0f;
    host.playing = true;
    host.locate (10.0);

    for (int b = 0; b < 750; ++b)
        block (mod, settings, host, 64, &second);

    REQUIRE (first.size() == second.size());

    // The output state at the play start differs; after the 1 ms slew it does not.
    int different = 0;

    for (size_t i = slewSamples; i < first.size(); ++i)
        if (! juce::exactlyEqual (first[i], second[i]))
            ++different;

    CHECK (different == 0);
}

TEST_CASE ("Hz mode: a Rate change while playing does not scrub the phase", "[lfophase]")
{
    auto settings = lfoSettings (Lfo::sine, false, quarter, 1.0f);
    ModSources mod;
    prepare (mod, settings);

    FakeHost host;
    host.locate (60.0);

    std::vector<float> out;
    constexpr int blockSize = 64;

    // 1 → 2 Hz over one second, 60 s into the song.
    for (int done = 0; done < 3 * (int) sampleRate; done += blockSize)
    {
        settings.lfos[0].rateHz = (float) juce::jlimit (1.0, 2.0, 1.0 + (done - sampleRate) / sampleRate);
        block (mod, settings, host, blockSize, &out);
    }

    const auto maxSlope = juce::MathConstants<double>::twoPi * 2.0 / sampleRate;
    double worst = 0.0;

    for (size_t i = slewSamples + 1; i < out.size(); ++i)
        worst = juce::jmax (worst, (double) std::abs (out[i] - out[i - 1]));

    CHECK (worst <= maxSlope * 1.01);
}

TEST_CASE ("Hz mode: a host relocation resyncs the phase", "[lfophase]")
{
    const auto rate = 1.3f;
    const auto degrees = 60.0f;
    const auto settings = lfoSettings (Lfo::sine, false, quarter, rate, degrees);
    ModSources mod;
    prepare (mod, settings);

    FakeHost host;
    host.locate (10.0);

    for (int b = 0; b < 200; ++b)
        block (mod, settings, host, 128);

    SECTION ("a jump back")
    {
        host.locate (3.0);
    }

    SECTION ("a loop wrap, the time alone")
    {
        host.time = juce::roundToInt (3.0 * sampleRate);
    }

    SECTION ("transport restart at the same place")
    {
        host.playing = false;
        block (mod, settings, host, 128);
        host.playing = true;
        host.time = juce::roundToInt (3.0 * sampleRate);
    }

    const auto songPhase = (double) host.time / sampleRate * rate;

    auto s = settings;
    s.transport = host.transport();
    mod.setSettings (s);
    CHECK (mod.getLfo (0).getPhase() == Approx (songPhase).margin (1.0e-9));

    float v = 0.0f;

    for (int i = 0; i <= slewSamples; ++i)
        v = mod.advance().lfo[0];

    const auto inc = rate / sampleRate;
    CHECK (v == Approx (Lfo::valueAt (Lfo::sine, frac (songPhase + slewSamples * inc + degrees / 360.0), 0.0f)).margin (1.0e-5));
}

TEST_CASE ("A continuous transport never resyncs in Hz mode", "[lfophase]")
{
    // A host one sample off is not a jump; a Rate change shows any resync.
    auto settings = lfoSettings (Lfo::sine, false, quarter, 1.0f);
    ModSources mod;
    prepare (mod, settings);

    FakeHost host;
    host.locate (30.0);
    block (mod, settings, host, 256);

    settings.lfos[0].rateHz = 1.7f;
    double expected = mod.getLfo (0).getPhase();

    juce::Random random (3);

    for (int b = 0; b < 200; ++b)
    {
        host.time += random.nextInt (3) - 1; // -1, 0 or +1
        const auto n = 1 + random.nextInt (700);
        block (mod, settings, host, n);
        expected += n * 1.7 / sampleRate;
    }

    CHECK (mod.getLfo (0).getPhase() == Approx (expected).margin (1.0e-8));
}

TEST_CASE ("With the transport stopped the LFO runs free and snaps to the song on play", "[lfophase]")
{
    const auto sync = GENERATE (false, true);
    CAPTURE (sync);

    const auto rate = 3.0f;
    const auto settings = lfoSettings (Lfo::sine, sync, quarter, rate, 90.0f);
    ModSources mod;
    prepare (mod, settings);

    FakeHost host;
    host.playing = false;
    host.locate (5.123);

    // 120 BPM, 1/4 = 2 Hz when synced.
    const auto hz = sync ? 2.0 : (double) rate;
    const auto before = mod.getLfo (0).getPhase();

    for (int b = 0; b < 100; ++b)
        block (mod, settings, host, 100);

    CHECK (mod.getLfo (0).getPhase() - before == Approx (10000 * hz / sampleRate).margin (1.0e-9));

    host.playing = true;
    const auto songPhase = sync ? host.ppq : host.time / sampleRate * hz;

    std::vector<float> out;
    block (mod, settings, host, 100, &out);

    // Within 1 ms the output has reached the song's phase.
    const auto expected = Lfo::valueAt (Lfo::sine, frac (songPhase + slewSamples * hz / sampleRate + 0.25), 0.0f);
    CHECK (out[slewSamples] == Approx (expected).margin (1.0e-5));
}

TEST_CASE ("Phase offset: Sine at 90 degrees is a cosine and Saw Up at 180 starts at 0", "[lfophase]")
{
    Lfo lfo;
    lfo.prepare (sampleRate, 7);

    SECTION ("sine")
    {
        lfo.setShape (Lfo::sine);
        lfo.setPhaseOffset (0.25);
        lfo.reset();
        lfo.setRate (5.0);

        double worst = 0.0;

        for (int i = 0; i < 48000; ++i)
            worst = juce::jmax (worst, std::abs (lfo.advance() - std::cos (juce::MathConstants<double>::twoPi * 5.0 * i / sampleRate)));

        CHECK (worst < 1.0e-4);
    }

    SECTION ("saw up")
    {
        lfo.setShape (Lfo::sawUp);
        lfo.setPhaseOffset (0.5);
        lfo.reset();
        lfo.setRate (1.0);

        CHECK (lfo.advance() == Approx (0.0f).margin (1.0e-6));
    }

    SECTION ("a moved offset glides over 20 ms")
    {
        lfo.setShape (Lfo::sine);
        lfo.setPhaseOffset (0.0);
        lfo.reset();
        lfo.setRate (0.01);
        lfo.advance();

        lfo.setPhaseOffset (0.25);

        float previous = lfo.advance();
        float worst = 0.0f;

        for (int i = 0; i < 2000; ++i)
        {
            const auto v = lfo.advance();
            worst = juce::jmax (worst, std::abs (v - previous));
            previous = v;
        }

        // A quarter cycle over 960 samples: at most 2π × 0.25 / 960 per sample.
        CHECK (worst <= juce::MathConstants<float>::twoPi * 0.25f / 960.0f * 1.01f);
        CHECK (previous == Approx (1.0f).margin (1.0e-3));
    }
}

TEST_CASE ("Sample & Hold steps once per cycle under block-start corrections", "[lfophase]")
{
    // 1/16 at 120 BPM is 6000 samples per cycle. Short random blocks and a
    // host position that wanders by more than a sample around the true one
    // put corrections just before, on and just after the cycle boundaries.
    const auto settings = lfoSettings (Lfo::sampleAndHold, true, sixteenth, 1.0f);
    ModSources mod;
    prepare (mod, settings);

    juce::Random random (23);
    FakeHost host;
    host.ppq = 0.1;

    const auto startCycle = std::floor (host.ppq / 0.25);
    int steps = 0;

    while (host.ppq < 50.1) // 200 cycles
    {
        host.ppqJitter = (random.nextDouble() - 0.5) * 2.0 * (3.0 * 120.0 / (60.0 * sampleRate)); // ±3 samples

        auto s = settings;
        s.transport = host.transport();
        mod.setSettings (s);

        const auto n = 1 + random.nextInt (64);

        for (int i = 0; i < n; ++i)
        {
            const auto held = mod.getLfo (0).getHeld();
            mod.advance();

            if (! juce::exactlyEqual (held, mod.getLfo (0).getHeld()))
                ++steps;
        }

        host.advance (n);
    }

    const auto endCycle = std::floor (host.ppq / 0.25);
    CHECK (steps == (int) (endCycle - startCycle));
}

TEST_CASE ("Sample & Hold across a resync: one step forward, none for a small step back", "[lfophase]")
{
    Lfo lfo;
    lfo.setShape (Lfo::sampleAndHold);
    lfo.prepare (sampleRate, 9);
    lfo.setRate (1.0 / 6000.0 * sampleRate); // 6000 samples per cycle

    int steps = 0;

    const auto advance = [&] (int n) {
        for (int i = 0; i < n; ++i)
        {
            const auto held = lfo.getHeld();
            lfo.advance();

            if (! juce::exactlyEqual (held, lfo.getHeld()))
                ++steps;
        }
    };

    lfo.setPhase (0.999);
    advance (3); // stays in cycle 0
    CHECK (steps == 0);

    lfo.setPhase (1.0005); // a correction forward across the boundary
    advance (1);
    CHECK (steps == 1);

    lfo.setPhase (0.9995); // and back again
    advance (6); // crosses into cycle 1 again
    CHECK (steps == 1);

    lfo.setPhase (1.9999);
    advance (3); // into cycle 2 by itself
    CHECK (steps == 2);

    lfo.setPhase (0.3); // a real relocation back
    advance (1);
    CHECK (steps == 3);

    lfo.setPhase (-2.5); // pre-roll: floor towards -inf
    advance (1);
    CHECK (steps == 4);
    CHECK (lfo.getPhase() == Approx (-2.5 + 1.0 / 6000.0));
}

TEST_CASE ("Every note restarts the LFO at the note's sample", "[lfophase][processor]")
{
    PluginProcessor plugin;
    FakeHost host;
    plugin.setPlayHead (&host);

    setParam (plugin, "lfo1Sync", 1.0f);
    setParam (plugin, "lfo1Division", (float) quarter); // 2 Hz at 120 BPM
    setParam (plugin, "lfo1Phase", 90.0f);
    setParam (plugin, "lfo1Restart", (float) ModSources::everyNote);
    plugin.prepareToPlay (sampleRate, 512);

    const auto inc = 2.0 / sampleRate;
    juce::Random random (5);

    for (int note = 0; note < 4; ++note)
    {
        for (int b = 0; b < 30 + random.nextInt (20); ++b)
            runBlock (plugin, host, 256);

        // The note sits at a random sample; the block ends right on it.
        const auto at = random.nextInt (256);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60 + note, 0.8f), at);
        runBlock (plugin, host, at + 1, midi);

        // One advance since the restart, on the note's own sample.
        CHECK (plugin.getModSources().getLfo (0).getPhase() == Approx (inc).margin (1.0e-12));

        runBlock (plugin, host, slewSamples);
        CHECK (lfo1 (plugin) == Approx (Lfo::valueAt (Lfo::sine, 0.25 + slewSamples * inc, 0.0f)).margin (1.0e-5));

        // Overlapping notes: the next one restarts too, so no note-off here
        // except every other time.
        if (note % 2 == 1)
        {
            juce::MidiBuffer off;
            off.addEvent (juce::MidiMessage::noteOff (1, 60 + note), 0);
            runBlock (plugin, host, 64, off);
        }
    }

    SECTION ("a tempo change afterwards makes no jump")
    {
        std::vector<float> out;

        for (int b = 0; b < 200; ++b)
        {
            host.bpm = 120.0 + b; // the song position moves on its own
            runBlock (plugin, host, 64);
            out.push_back (lfo1 (plugin));
        }

        // 64 samples at up to 319 BPM on 1/4: 5.3 Hz.
        const auto maxStep = juce::MathConstants<double>::twoPi * (319.0 / 60.0) * 64.0 / sampleRate;

        for (size_t i = 1; i < out.size(); ++i)
            CHECK (std::abs (out[i] - out[i - 1]) <= maxStep * 1.01);
    }

    plugin.setPlayHead (nullptr);
}

TEST_CASE ("First note restarts only when no other note was held", "[lfophase]")
{
    const auto restart = GENERATE ((int) ModSources::everyNote, (int) ModSources::firstNote);
    CAPTURE (restart);

    const auto settings = lfoSettings (Lfo::sine, false, quarter, 1.5f, 0.0f, restart);
    ModSources mod;
    prepare (mod, settings);

    FakeHost host; // playing, but a note mode ignores the transport
    host.locate (12.0);

    const auto run = [&] { block (mod, settings, host, 1000); };
    const auto phase = [&] { return mod.getLfo (0).getPhase(); };

    run();
    CHECK (phase() == Approx (1000 * 1.5 / sampleRate)); // free until the first note

    mod.noteOn (60);
    CHECK (phase() == 0.0);

    run();
    mod.noteOn (64); // overlapping
    if (restart == ModSources::everyNote)
        CHECK (phase() == 0.0);
    else
        CHECK (phase() == Approx (1000 * 1.5 / sampleRate));

    run();
    mod.noteOff (60);
    mod.noteOff (64);
    run();
    mod.noteOn (67); // after all notes were released
    CHECK (phase() == 0.0);

    run();
    const juce::uint8 allNotesOff[] = { 0xb0, 123, 0 };
    mod.handleMidi (allNotesOff, 3);
    run();
    mod.noteOn (69); // after All Notes Off
    CHECK (phase() == 0.0);

    SECTION ("Sample & Hold draws at every restart")
    {
        auto sh = settings;
        sh.lfos[0].shape = Lfo::sampleAndHold;
        sh.lfos[0].restart = ModSources::everyNote;
        block (mod, sh, host, 10);

        for (int n = 0; n < 5; ++n)
        {
            const auto held = mod.getLfo (0).getHeld();
            mod.noteOn (40 + n);
            mod.advance(); // the restart is still in cycle 0, yet it draws
            CHECK (! juce::exactlyEqual (held, mod.getLfo (0).getHeld()));
        }
    }
}

TEST_CASE ("Switching Restart back to Song while playing locks to the song again", "[lfophase]")
{
    const auto sync = GENERATE (false, true);
    CAPTURE (sync);

    auto settings = lfoSettings (Lfo::sine, sync, quarter, 0.8f, 0.0f, ModSources::everyNote);
    ModSources mod;
    prepare (mod, settings);

    FakeHost host;
    host.locate (20.0);

    block (mod, settings, host, 500);
    mod.noteOn (60);
    block (mod, settings, host, 7777);

    settings.lfos[0].restart = ModSources::song;
    settings.transport = host.transport();
    mod.setSettings (settings);

    const auto songPhase = sync ? host.ppq : host.time / sampleRate * 0.8;
    CHECK (mod.getLfo (0).getPhase() == Approx (songPhase).margin (1.0e-9));
}

TEST_CASE ("Without a playing transport the LFOs run exactly as without a play head", "[lfophase]")
{
    const auto shape = GENERATE ((int) Lfo::square, (int) Lfo::sampleAndHold);
    CAPTURE (shape);

    const auto settings = lfoSettings (shape, true, sixteenth, 4.4f);
    ModSources none, stopped;
    prepare (none, settings);
    prepare (stopped, settings);

    FakeHost host;
    host.playing = false;
    host.locate (77.7);

    int different = 0;

    for (int b = 0; b < 500; ++b)
    {
        auto withHost = settings;
        withHost.transport = host.transport();
        auto withoutHost = settings;
        withoutHost.transport.bpm = 120.0; // the same rate

        none.setSettings (withoutHost);
        stopped.setSettings (withHost);

        for (int i = 0; i < 97; ++i)
            if (! juce::exactlyEqual (none.advance().lfo[0], stopped.advance().lfo[0]))
                ++different;
    }

    CHECK (different == 0);
}

TEST_CASE ("processBlock does not allocate with a playing transport and note restarts", "[lfophase][processor]")
{
    PluginProcessor plugin;
    FakeHost host;
    plugin.setPlayHead (&host);

    setParam (plugin, "lfo1Sync", 1.0f);
    setParam (plugin, "lfo2Restart", (float) ModSources::firstNote);
    setParam (plugin, "lfo2Phase", 123.0f);
    setParam (plugin, "slot1Lfo1Depth", 30.0f);
    setParam (plugin, "slot1InjectLfo2Depth", 30.0f);
    plugin.prepareToPlay (sampleRate, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 10);
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 300);

    int allocations = 0;

    for (int b = 0; b < 20; ++b)
    {
        if (b == 10)
            host.locate (3.0);

        buffer.clear();
        const AllocationCounter counter;
        plugin.processBlock (buffer, midi);
        allocations += counter.count();
        host.advance (512);
    }

    CHECK (allocations == 0);
    plugin.setPlayHead (nullptr);
}
