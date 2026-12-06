/*  Wave Rider — tests for the envelope curves, envelope 2 and slot level modulation
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"

#include <PluginProcessor.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/EvalSlot.h>
#include <dsp/ModSources.h>

using Catch::Approx;

// envCurve, env2*, slotNEnv2Depth, slotNInjectEnv2Depth, slotNLevelLfo2Depth
// and slotNLevelEnv2Depth in docs/parameters.md.

namespace
{
    constexpr double sampleRate = 48000.0;

    void setParam (PluginProcessor& plugin, const juce::String& paramId, float value)
    {
        auto* p = plugin.apvts.getParameter (paramId);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    }

    juce::AudioBuffer<float> makeNoise (int numSamples, juce::int64 seed = 99)
    {
        juce::AudioBuffer<float> buffer (2, numSamples);
        juce::Random random (seed);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
                buffer.setSample (ch, i, random.nextFloat() * 1.6f - 0.8f);

        return buffer;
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

    bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            for (int i = 0; i < a.getNumSamples(); ++i)
                if (! juce::exactlyEqual (a.getSample (ch, i), b.getSample (ch, i)))
                    return false;

        return true;
    }

    /** The linear ADSR as it was before the curves, written out as the
        reference for curve 0. */
    struct LinearReference
    {
        using Stage = Envelope::Stage;

        void setParameters (float attackMs, float decayMs, float sustainLevel, float releaseMs)
        {
            const auto samplesFor = [] (float ms) { return (float) juce::jmax (1.0, (double) ms * sampleRate / 1000.0); };

            sustain = juce::jlimit (0.0f, 1.0f, sustainLevel);
            attackStep = 1.0f / samplesFor (attackMs);
            decayStep = (1.0f - sustain) / samplesFor (decayMs);
            releaseSamples = samplesFor (releaseMs);
        }

        void noteOn() { stage = Stage::attack; }

        void noteOff()
        {
            if (stage == Stage::idle)
                return;

            releaseFrom = level;
            stage = level > 0.0f ? Stage::release : Stage::idle;
        }

        float advance()
        {
            switch (stage)
            {
                case Stage::idle:
                    break;
                case Stage::attack:
                    level += attackStep;
                    if (level >= 1.0f)
                    {
                        level = 1.0f;
                        stage = Stage::decay;
                    }
                    break;
                case Stage::decay:
                    level -= decayStep;
                    if (level <= sustain)
                    {
                        level = sustain;
                        stage = Stage::sustain;
                    }
                    break;
                case Stage::sustain:
                    if (level < sustain)
                        level = juce::jmin (sustain, level + sustainStep);
                    else if (level > sustain)
                        level = juce::jmax (sustain, level - sustainStep);
                    break;
                case Stage::release:
                    level -= releaseFrom / releaseSamples;
                    if (level <= 0.0f)
                    {
                        level = 0.0f;
                        stage = Stage::idle;
                    }
                    break;
            }

            return level;
        }

        Stage stage = Stage::idle;
        float level = 0.0f;
        float sustain = 0.5f;
        float releaseFrom = 0.0f;
        float attackStep = 0.0f;
        float decayStep = 0.0f;
        float sustainStep = (float) (1.0 / (0.02 * sampleRate));
        float releaseSamples = 1.0f;
    };

    int samplesUntil (Envelope& env, Envelope::Stage stage)
    {
        int n = 0;

        while (env.getStage() != stage && n < 1000000)
        {
            env.advance();
            ++n;
        }

        return n;
    }
}

//==============================================================================
TEST_CASE ("The curve shape runs from 0 to 1 and its phase inverts it", "[envcurve]")
{
    const auto k = GENERATE (-6.0, -3.0, -0.001, 0.0, 0.001, 0.5, 3.0, 6.0);
    INFO ("k = " << k);

    CHECK (Envelope::curveShape (0.0, k) == Approx (0.0).margin (1.0e-12));
    CHECK (Envelope::curveShape (1.0, k) == Approx (1.0).margin (1.0e-12));

    double previous = 0.0;

    for (int i = 1; i <= 100; ++i)
    {
        const double t = i / 100.0;
        const double y = Envelope::curveShape (t, k);
        CHECK (y > previous); // rises everywhere
        CHECK (Envelope::curvePhase (y, k) == Approx (t).margin (1.0e-9));

        // Positive starts fast, negative starts slow; the two are mirror images.
        if (k > 0.0 && i < 100)
            CHECK (y > t);
        if (k < 0.0 && i < 100)
            CHECK (y < t);
        CHECK (Envelope::curveShape (t, -k) == Approx (1.0 - Envelope::curveShape (1.0 - t, k)).margin (1.0e-12));

        previous = y;
    }
}

TEST_CASE ("Curve 0 is the linear envelope, bit for bit", "[envcurve]")
{
    Envelope env;
    env.prepare (sampleRate);
    LinearReference reference;

    juce::Random random (31);
    bool same = true;

    for (int i = 0; i < 300000 && same; ++i)
    {
        if (i % 20000 == 0)
        {
            const auto attack = 0.1f + random.nextFloat() * 30.0f;
            const auto decay = 1.0f + random.nextFloat() * 200.0f;
            const auto sustain = random.nextFloat();
            const auto release = 1.0f + random.nextFloat() * 300.0f;
            env.setParameters (attack, decay, sustain, release, 0.0f);
            reference.setParameters (attack, decay, sustain, release);
        }

        if (random.nextInt (900) == 0)
        {
            env.noteOn();
            reference.noteOn();
        }
        else if (random.nextInt (1100) == 0)
        {
            env.noteOff();
            reference.noteOff();
        }

        same = juce::exactlyEqual (env.advance(), reference.advance()) && env.getStage() == reference.stage;
    }

    CHECK (same);
}

TEST_CASE ("Curved segments last as long as their parameters say", "[envcurve]")
{
    const auto curve = GENERATE (-1.0f, -0.4f, 0.3f, 1.0f);
    INFO ("curve " << curve);

    Envelope env;
    env.prepare (sampleRate);
    env.setParameters (10.0f, 100.0f, 0.25f, 200.0f, curve);

    env.noteOn();
    CHECK (samplesUntil (env, Envelope::Stage::decay) == Approx (480).margin (1));
    CHECK (env.getLevel() == 1.0f);
    CHECK (samplesUntil (env, Envelope::Stage::sustain) == Approx (4800).margin (1));
    CHECK (env.getLevel() == 0.25f);

    env.noteOff();
    CHECK (samplesUntil (env, Envelope::Stage::idle) == Approx (9600).margin (2));
    CHECK (env.getLevel() == 0.0f);
}

TEST_CASE ("A positive curve starts fast, a negative one starts slow", "[envcurve]")
{
    // The level a quarter of the way through each segment.
    const auto quarterLevels = [] (float curve) {
        Envelope env;
        env.prepare (sampleRate);
        env.setParameters (10.0f, 100.0f, 0.0f, 100.0f, curve);

        std::array<float, 3> levels {};
        env.noteOn();

        for (int i = 0; i < 120; ++i)
            levels[0] = env.advance();

        samplesUntil (env, Envelope::Stage::decay);

        for (int i = 0; i < 1200; ++i)
            levels[1] = env.advance();

        // Release from the top of the attack.
        env.noteOn();
        samplesUntil (env, Envelope::Stage::decay);
        env.noteOff();

        for (int i = 0; i < 1200; ++i)
            levels[2] = env.advance();

        return levels;
    };

    const auto linear = quarterLevels (0.0f);
    const auto log = quarterLevels (1.0f);
    const auto exp = quarterLevels (-1.0f);

    CHECK (linear[0] == Approx (0.25f).margin (0.01f));
    CHECK (linear[1] == Approx (0.75f).margin (0.01f));
    CHECK (linear[2] == Approx (0.75f).margin (0.01f));

    // Attack: up fast or slow; decay and release: down fast or slow.
    CHECK (log[0] == Approx (Envelope::curveShape (0.25, 6.0)).margin (0.01));
    CHECK (exp[0] == Approx (Envelope::curveShape (0.25, -6.0)).margin (0.01));
    CHECK (log[1] == Approx (1.0 - Envelope::curveShape (0.25, 6.0)).margin (0.01));
    CHECK (exp[1] > 0.9f);
    CHECK (log[2] < 0.25f);
    CHECK (exp[2] > 0.9f);
}

TEST_CASE ("A curved envelope does not jump on a retrigger, a release or a change of curve", "[envcurve]")
{
    const auto curve = GENERATE (-1.0f, -0.5f, 0.0f, 0.5f, 1.0f);
    INFO ("curve " << curve);

    Envelope env;
    env.prepare (sampleRate);
    env.setParameters (5.0f, 50.0f, 0.5f, 100.0f, curve);

    juce::Random random (7);
    float previous = 0.0f;
    float worstStep = 0.0f;
    float sustain = 0.5f;

    for (int i = 0; i < 300000; ++i)
    {
        if (random.nextInt (700) == 0)
            env.noteOn();
        else if (random.nextInt (900) == 0)
            env.noteOff();

        // The curve moves mid-segment; the sustain only goes down, because
        // a raised sustain during the decay ends it at once (as linear does).
        if (i % 3001 == 0)
        {
            sustain = juce::jmax (0.0f, sustain - 0.04f);
            env.setParameters (5.0f, 50.0f, sustain, 100.0f, juce::jlimit (-1.0f, 1.0f, curve + random.nextFloat() * 0.4f - 0.2f));
        }

        const auto v = env.advance();
        REQUIRE (v >= 0.0f);
        REQUIRE (v <= 1.0f);
        worstStep = juce::jmax (worstStep, std::abs (v - previous));
        previous = v;
    }

    // The fastest segment is the 5 ms attack, 1 / 240 of the phase per
    // sample. The steepest curve is k / (1 - e^-k) times that, at k = 6.
    const auto steepest = (float) (Envelope::maxCurveExponent / -std::expm1 (-Envelope::maxCurveExponent));
    CHECK (worstStep <= 1.01f * steepest / 240.0f);
}

TEST_CASE ("Envelope 2 has its own settings and shares the trigger", "[envcurve][env2]")
{
    ModSources mod;
    mod.prepare (sampleRate);
    mod.setSettings ({}); // env 1: 5 / 200 / 50 % / 300; env 2: 1 / 300 / 0 % / 300

    const auto advance = [&mod] (int n) {
        for (int i = 0; i < n; ++i)
            mod.advance();
    };

    advance (100);
    CHECK (mod.getValues().env[0] == 0.0f);
    CHECK (mod.getValues().env[1] == 0.0f);

    const auto notesBefore = mod.getNoteOnCount();
    mod.noteOn (60);
    CHECK (mod.getNoteOnCount() == notesBefore + 1);

    advance (49); // env 2's 1 ms attack, plus one sample of rounding
    CHECK (mod.getEnvelope (1).getStage() == Envelope::Stage::decay);
    CHECK (mod.getValues().env[1] == 1.0f);
    CHECK (mod.getEnvelope (0).getStage() == Envelope::Stage::attack);

    advance (24000); // past both decays
    CHECK (mod.getValues().env[0] == 0.5f);
    CHECK (mod.getValues().env[1] == 0.0f);
    CHECK (mod.getEnvelope (1).getStage() == Envelope::Stage::sustain);

    // A second note retriggers both.
    mod.noteOn (64);
    advance (1);
    CHECK (mod.getEnvelope (0).getStage() == Envelope::Stage::attack);
    CHECK (mod.getEnvelope (1).getStage() == Envelope::Stage::attack);

    mod.noteOff (64);
    mod.noteOff (60);
    CHECK (mod.getEnvelope (0).getStage() == Envelope::Stage::release);
    CHECK (mod.getEnvelope (1).getStage() == Envelope::Stage::release);

    advance (14400 + 2);
    CHECK (mod.getValues().env[0] == 0.0f);
    CHECK (mod.getValues().env[1] == 0.0f);
}

//==============================================================================
TEST_CASE ("Level modulation stays within 0 .. 1 and is exactly 1 at depth 0", "[levelmod]")
{
    for (int a = -10; a <= 10; ++a)
    {
        for (int b = -10; b <= 10; ++b)
        {
            for (int s = 0; s <= 20; ++s)
            {
                const double lfoDepth = a / 10.0;
                const double envDepth = b / 10.0;
                const float lfo = (float) s / 10.0f - 1.0f;
                const float env = (float) s / 20.0f;

                const auto g = EvalSlot::levelModulation (lfoDepth, envDepth, lfo, env);
                INFO (lfoDepth << " " << envDepth << " " << lfo << " " << env);
                REQUIRE (g >= 0.0f);
                REQUIRE (g <= 1.0f);
            }
        }
    }

    for (const auto lfo : { -1.0f, -0.3f, 0.0f, 0.7f, 1.0f })
        for (const auto env : { 0.0f, 0.4f, 1.0f })
            CHECK (juce::exactlyEqual (EvalSlot::levelModulation (0.0, 0.0, lfo, env), 1.0f));
}

TEST_CASE ("Level modulation follows the documented law", "[levelmod]")
{
    SECTION ("LFO at 100 % runs from silence to full level")
    {
        CHECK (EvalSlot::levelModulation (1.0, 0.0, -1.0f, 0.0f) == 0.0f);
        CHECK (EvalSlot::levelModulation (1.0, 0.0, 0.0f, 0.0f) == Approx (0.5f));
        CHECK (EvalSlot::levelModulation (1.0, 0.0, 1.0f, 0.0f) == 1.0f);
        CHECK (EvalSlot::levelModulation (0.5, 0.0, -1.0f, 0.0f) == Approx (0.5f));
        CHECK (EvalSlot::levelModulation (-1.0, 0.0, 1.0f, 0.0f) == 0.0f);
    }

    SECTION ("two slots at +100 % and -100 % sum to full level")
    {
        for (int i = -10; i <= 10; ++i)
        {
            const auto lfo = (float) i / 10.0f;
            const auto sum = EvalSlot::levelModulation (1.0, 0.0, lfo, 0.0f) + EvalSlot::levelModulation (-1.0, 0.0, lfo, 0.0f);
            CHECK (sum == Approx (1.0f).margin (1.0e-6f));
        }
    }

    SECTION ("a positive envelope depth opens the slot, a negative one ducks it")
    {
        CHECK (EvalSlot::levelModulation (0.0, 1.0, 0.0f, 0.0f) == 0.0f);
        CHECK (EvalSlot::levelModulation (0.0, 1.0, 0.0f, 1.0f) == 1.0f);
        CHECK (EvalSlot::levelModulation (0.0, 0.4, 0.0f, 0.0f) == Approx (0.6f));
        CHECK (EvalSlot::levelModulation (0.0, -1.0, 0.0f, 0.0f) == 1.0f);
        CHECK (EvalSlot::levelModulation (0.0, -1.0, 0.0f, 1.0f) == 0.0f);
        CHECK (EvalSlot::levelModulation (0.0, -0.4, 0.0f, 0.5f) == Approx (0.8f));
    }

    SECTION ("the two multiply")
    {
        CHECK (EvalSlot::levelModulation (1.0, 0.4, 0.0f, 0.0f) == Approx (0.5f * 0.6f));
    }
}

//==============================================================================
TEST_CASE ("Envelope 2 and the level depths at 0 do not touch the audio", "[levelmod][env2][processor]")
{
    const auto input = makeNoise (48000);

    const auto render = [&input] (bool busy) {
        PluginProcessor plugin;

        setParam (plugin, "slot2On", 1.0f);
        setParam (plugin, "slot2PosMs", 1.2f);
        setParam (plugin, "slot2Lfo1Depth", 10.0f);
        setParam (plugin, "slot1EnvDepth", -20.0f);

        if (busy)
        {
            setParam (plugin, "lfo2RateHz", 31.0f);
            setParam (plugin, "lfo2Shape", 4.0f);
            setParam (plugin, "env2AttackMs", 0.1f);
            setParam (plugin, "env2Sustain", 70.0f);
            setParam (plugin, "env2Curve", 80.0f);

            for (int n = 1; n <= 4; ++n)
            {
                const auto id = "slot" + juce::String (n);
                setParam (plugin, id + "Env2Depth", 0.0f);
                setParam (plugin, id + "InjectEnv2Depth", 0.0f);
                setParam (plugin, id + "LevelLfo2Depth", 0.0f);
                setParam (plugin, id + "LevelEnv2Depth", 0.0f);
            }
        }

        plugin.prepareToPlay (sampleRate, 480);

        return processInBlocks (plugin, input, 480, [] (int block) {
            juce::MidiBuffer midi;

            if (block % 7 == 1)
                midi.addEvent (juce::MidiMessage::noteOn (1, 40 + block, 0.5f), 100 + block);

            if (block % 7 == 4)
                midi.addEvent (juce::MidiMessage::noteOff (1, 40 + block - 3), 17);

            return midi;
        });
    };

    const auto quiet = render (false);
    const auto busy = render (true);

    CHECK (identical (quiet, busy));
    CHECK (quiet.getMagnitude (0, 48000) > 0.1f);
}

TEST_CASE ("Envelope 2 moves the position and the inject offset like envelope 1", "[env2][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "slot1Env2Depth", 100.0f);
    setParam (plugin, "slot1InjectEnv2Depth", 50.0f);
    setParam (plugin, "env2Sustain", 60.0f);
    plugin.prepareToPlay (sampleRate, 64);

    auto buffer = makeNoise (64);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
    plugin.processBlock (buffer, midi);
    midi.clear();

    for (int i = 0; i < 400; ++i)
        plugin.processBlock (buffer, midi);

    const auto env2 = (double) plugin.getModSources().getValues().env[1];
    CHECK (env2 == Approx (0.6));
    CHECK (plugin.getSlotFrame (0).positionSamples == Approx (env2 * 25.0 * 48.0));
    CHECK (plugin.getSlotFrame (0).injectSamples == Approx (env2 * 0.5 * 20.0 * 48.0));
}

TEST_CASE ("A positive envelope level depth silences the slot until a note comes", "[levelmod][processor]")
{
    const auto input = makeNoise (24000);

    const auto render = [&input] (float depth, bool note) {
        PluginProcessor plugin;
        setParam (plugin, "slot1LevelEnv2Depth", depth);
        setParam (plugin, "env2Sustain", 100.0f);
        plugin.prepareToPlay (sampleRate, 480);

        return processInBlocks (plugin, input, 480, [note] (int block) {
            juce::MidiBuffer midi;

            if (note && block == 25)
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);

            return midi;
        });
    };

    const auto reference = render (0.0f, false);

    // Negative: the envelope is 0 without notes, so the level is untouched.
    CHECK (identical (render (-100.0f, false), reference));

    // Positive: silent, then the note opens it.
    const auto opened = render (100.0f, true);
    CHECK (opened.getMagnitude (0, 12000) == 0.0f);
    CHECK (opened.getMagnitude (13000, 11000) > 0.1f);

    // Half depth: half the level.
    const auto half = render (50.0f, false);
    CHECK (half.getRMSLevel (0, 2000, 22000) == Approx (0.5f * reference.getRMSLevel (0, 2000, 22000)).epsilon (1.0e-4));
}

TEST_CASE ("Two slots at LFO 2 level depths of +100 % and -100 % morph at a constant level", "[levelmod][processor]")
{
    const auto input = makeNoise (24000);

    const auto render = [&input] (bool morph) {
        PluginProcessor plugin;
        setParam (plugin, "slot1PosMs", 0.3f);

        if (morph)
        {
            setParam (plugin, "lfo2RateHz", 7.0f);
            setParam (plugin, "slot1LevelLfo2Depth", 100.0f);
            setParam (plugin, "slot2On", 1.0f);
            setParam (plugin, "slot2PosMs", 0.3f);
            setParam (plugin, "slot2LevelLfo2Depth", -100.0f);
        }

        plugin.prepareToPlay (sampleRate, 480);
        return processInBlocks (plugin, input, 480);
    };

    const auto single = render (false);
    const auto morph = render (true);

    float worst = 0.0f;

    for (int i = 0; i < input.getNumSamples(); ++i)
        worst = juce::jmax (worst, std::abs (single.getSample (0, i) - morph.getSample (0, i)));

    CHECK (worst < 1.0e-5f);
    CHECK (single.getMagnitude (0, 24000) > 0.1f);
}

TEST_CASE ("Level modulation and curved envelopes do not allocate", "[levelmod][envcurve][processor]")
{
    PluginProcessor plugin;
    setParam (plugin, "envCurve", 60.0f);
    setParam (plugin, "env2Curve", -60.0f);
    setParam (plugin, "slot1Env2Depth", 30.0f);
    setParam (plugin, "slot1InjectEnv2Depth", 30.0f);
    setParam (plugin, "slot1LevelLfo2Depth", 70.0f);
    setParam (plugin, "slot1LevelEnv2Depth", -50.0f);
    plugin.prepareToPlay (sampleRate, 512);

    auto buffer = makeNoise (512);
    juce::MidiBuffer midi;
    midi.ensureSize (1024);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 10);
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 300);

    int allocations = 0;

    for (int block = 0; block < 20; ++block)
    {
        const AllocationCounter counter;
        plugin.processBlock (buffer, midi);
        allocations += counter.count();
    }

    CHECK (allocations == 0);
}
