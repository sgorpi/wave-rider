/*  Wave Rider — tests for the preset load transition
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "helpers/AllocationCounter.h"
#include "helpers/ManualClock.h"
#include "helpers/ParameterHelpers.h"

#include <PluginProcessor.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <presets/PresetFile.h>
#include <presets/PresetTransition.h>

#include <functional>
#include <thread>

// The preset load transition: docs/architecture.md, "Load transition (the dip)".

namespace
{
    using presets::Identity;
    using State = presets::Transition::State;

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;

    int fadeSamplesAt (double rate)
    {
        return juce::roundToInt (presets::presetFadeMs * rate / 1000.0);
    }

    /** A preset made from the defaults plus `setup`. */
    presets::Preset presetOf (const std::function<void (PluginProcessor&)>& setup)
    {
        PluginProcessor source;
        setup (source);
        const auto xml = source.currentPreset.createXml ({});
        auto parsed = presets::parse (*xml, source.currentPreset.getParameters());
        REQUIRE (parsed.has_value());
        return *parsed;
    }

    // Slot 1 at the newest sample: close to the input.
    void plain (PluginProcessor&) {}

    // Far from plain in every stage, without LFO, envelope or Bias, so that
    // a fresh instance must sound the same once it has formed.
    void different (PluginProcessor& p)
    {
        setParam (p, "polyDegree", 5.0f);
        setParam (p, "polyWindowMs", 4.0f);
        setParam (p, "slot1PosMs", 0.3f);
        setParam (p, "slot1GainDb", -3.0f);
        setParam (p, "slot2On", 1.0f);
        setParam (p, "slot2PosMs", -2.0f);
        setParam (p, "slot2InjectMs", 3.0f);
        setParam (p, "slot2GainDb", -6.0f);
        setParam (p, "slot2Invert", 1.0f);
        setParam (p, "mix", 80.0f);
        setParam (p, "evalDriveDb", 6.0f);
        setParam (p, "outputGainDb", -4.0f);
    }

    // A long window, a long inject offset and Lookback 5 ms: a long Forming.
    void slowToForm (PluginProcessor& p)
    {
        setParam (p, "lookback", 1.0f);
        setParam (p, "polyDegree", 6.0f);
        setParam (p, "polyWindowMs", 30.0f);
        setParam (p, "slot2On", 1.0f);
        setParam (p, "slot2PosMs", -1.0f);
        setParam (p, "slot2InjectMs", 20.0f);
        setParam (p, "slot2GainDb", -6.0f);
        setParam (p, "inputGainDb", -6.0f);
    }

    // A third sound, for a second request.
    void third (PluginProcessor& p)
    {
        setParam (p, "polyDegree", 2.0f);
        setParam (p, "slot1PosMs", -1.0f);
        setParam (p, "totalDriveDb", 9.0f);
        setParam (p, "mix", 60.0f);
    }

    // Two tones, so that the only discontinuities come from the plugin.
    float signalAt (juce::int64 n, int channel, double rate)
    {
        const auto t = (double) n / rate;
        return (float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * 220.0 * t + 0.3 * channel)
                        + 0.2 * std::sin (juce::MathConstants<double>::twoPi * 555.0 * t + 1.0));
    }

    /** A plugin playing the two tones block by block, keeping channel 0 of
        its output. The load timer is stepped by hand after each block, as
        the real one would run between blocks. The clock stands still unless
        a test advances it, so the load timeout never runs out by itself. */
    struct Rig
    {
        explicit Rig (double sampleRateToUse = sampleRate, const std::function<void (PluginProcessor&)>& setup = plain)
            : rate (sampleRateToUse)
        {
            // Never processed, so this applies at once.
            plugin.currentPreset.load (presetOf (setup), Identity::factory ("Start"));
            plugin.prepareToPlay (sampleRateToUse, blockSize);
        }

        void run (int numSamples, bool service = true)
        {
            juce::AudioBuffer<float> buffer (2, blockSize);
            juce::MidiBuffer midi;

            for (int done = 0; done < numSamples; done += blockSize)
            {
                const auto length = juce::jmin (blockSize, numSamples - done);
                buffer.setSize (2, length, false, false, true);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < length; ++i)
                        buffer.setSample (ch, i, signalAt (position + i, ch, rate));

                {
                    AllocationCounter counter;
                    plugin.processBlock (buffer, midi);
                    allocations += counter.count();
                }

                for (int i = 0; i < length; ++i)
                    out.push_back (buffer.getSample (0, i));

                position += length;

                if (service)
                    plugin.currentPreset.service();
            }
        }

        void runMs (double ms, bool service = true) { run (juce::roundToInt (ms * rate / 1000.0), service); }

        /** Runs block by block until the dip reaches `state`, at most 1 s. */
        void runUntil (State state, bool service = true)
        {
            for (int n = 0; n < (int) rate && plugin.currentPreset.getLoadState() != state; n += blockSize)
                run (blockSize, service);

            REQUIRE (plugin.currentPreset.getLoadState() == state);
        }

        void load (const std::function<void (PluginProcessor&)>& setup, const juce::String& name)
        {
            plugin.currentPreset.load (presetOf (setup), Identity::factory (name));
        }

        int now() const { return (int) out.size(); }

        double rate;
        ManualClock clock;
        PluginProcessor plugin { clock };
        juce::int64 position = 0;
        std::vector<float> out;
        int allocations = 0;
    };

    /** Index of the first exactly silent sample at or after `from`, or -1. */
    int firstZero (const std::vector<float>& x, int from)
    {
        for (int i = from; i < (int) x.size(); ++i)
            if (juce::exactlyEqual (x[(size_t) i], 0.0f))
                return i;

        return -1;
    }

    /** Index of the last sample of the silent run that starts at `start`. */
    int lastZeroOfRun (const std::vector<float>& x, int start)
    {
        auto i = start;

        while (i + 1 < (int) x.size() && juce::exactlyEqual (x[(size_t) (i + 1)], 0.0f))
            ++i;

        return i;
    }

    float maxStep (const std::vector<float>& x, int from = 1, int to = -1)
    {
        to = to < 0 ? (int) x.size() : to;
        float worst = 0.0f;

        for (int i = juce::jmax (1, from); i < to; ++i)
            worst = juce::jmax (worst, std::abs (x[(size_t) i] - x[(size_t) i - 1]));

        return worst;
    }

    float peak (const std::vector<float>& x, int from = 0)
    {
        float worst = 0.0f;

        for (int i = from; i < (int) x.size(); ++i)
            worst = juce::jmax (worst, std::abs (x[(size_t) i]));

        return worst;
    }

    float maxDifference (const std::vector<float>& a, const std::vector<float>& b, int from, int to)
    {
        float worst = 0.0f;

        for (int i = from; i < to; ++i)
            worst = juce::jmax (worst, std::abs (a[(size_t) i] - b[(size_t) i]));

        return worst;
    }

    using Setup = void (*) (PluginProcessor&);

    constexpr int settled = 4800; // 100 ms in, past the fit's start

    /** The largest sample-to-sample step a dip may make: the steepest of
        the sounds involved, plus a full-scale fade's step. A fade of a
        sound s by a gain g steps by at most g Δs + |s| Δg. */
    float stepLimit (std::initializer_list<Setup> setups)
    {
        float step = 0.0f;
        float level = 0.0f;

        for (auto* setup : setups)
        {
            Rig r (sampleRate, setup);
            r.runMs (300.0);
            step = juce::jmax (step, maxStep (r.out, settled));
            level = juce::jmax (level, peak (r.out, settled));
        }

        return step + level / (float) fadeSamplesAt (sampleRate) + 1.0e-6f;
    }

    /** Checks that the output fades in linearly over presetFadeMs from
        `lastSilent`, against an instance that plays the same sound. */
    void checkFadeIn (const std::vector<float>& out, const std::vector<float>& reference, int lastSilent, int fadeSamples)
    {
        for (int i = lastSilent + 1; i < lastSilent + fadeSamples + 100 && i < (int) out.size(); ++i)
        {
            const auto ref = reference[(size_t) i];

            if (std::abs (ref) < 0.05f)
                continue;

            const auto expected = juce::jmin (1.0f, (float) (i - lastSilent) / (float) fadeSamples);

            if (std::abs (out[(size_t) i] / ref - expected) > 1.0e-3f)
            {
                INFO ("sample " << i - lastSilent << " after the silence: " << out[(size_t) i] << " against " << ref << " x " << expected);
                CHECK (juce::exactlyEqual (out[(size_t) i] / ref, expected));
                return;
            }
        }
    }

    /** Agreement with a fresh instance once the dip is over. The fits of the
        two instances were cleared at different times; they describe the same
        window, but not to the last bit. */
    constexpr float freshTolerance = 1.0e-6f;

    constexpr double warmUpMs = 200.0;
}

//==============================================================================
TEST_CASE ("A preset load dips to silence without a step", "[presets][dip]")
{
    const auto [setup, name] = GENERATE (table<Setup, const char*> ({
        { different, "different" },
        { slowToForm, "slow to form" },
    }));
    CAPTURE (name);

    Rig rig;
    Rig old; // stays on the old preset
    Rig fresh (sampleRate, setup); // on the new preset from the start

    rig.runMs (warmUpMs);
    old.runMs (warmUpMs);
    fresh.runMs (warmUpMs);

    const auto requestAt = rig.now();
    rig.load (setup, "New");

    // Nothing changes until the output is silent.
    CHECK (rig.plugin.currentPreset.isLoadPending());
    CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("Start"));

    rig.runMs (400.0);
    old.runMs (400.0);
    fresh.runMs (400.0);

    CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
    CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
    CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("New"));
    CHECK_FALSE (rig.plugin.currentPreset.isModified());

    const auto silentFrom = firstZero (rig.out, requestAt);
    REQUIRE (silentFrom > requestAt);
    const auto silentTo = lastZeroOfRun (rig.out, silentFrom);
    INFO ("silent for " << (silentTo - silentFrom + 1) << " samples");

    SECTION ("no step larger than the sound's own slope plus the fade's")
    {
        CHECK (maxStep (rig.out, requestAt) <= stepLimit ({ plain, setup }));
    }

    SECTION ("the fade-out plays the old settings")
    {
        // From the last sample at full level to the first silent one.
        const auto n = fadeSamplesAt (sampleRate);
        CHECK (silentFrom - (requestAt - 1) == n);

        for (int i = requestAt; i <= silentFrom; ++i)
        {
            const auto gain = (float) (silentFrom - i) / (float) n;
            const auto expected = old.out[(size_t) i] * gain;

            if (std::abs (rig.out[(size_t) i] - expected) > 1.0e-6f)
            {
                INFO ("sample " << i - requestAt << " of the fade-out");
                CHECK (juce::exactlyEqual (rig.out[(size_t) i], expected));
                break;
            }
        }
    }

    SECTION ("the silence lasts until the new sound has formed")
    {
        const auto silence = silentTo - silentFrom + 1;

        if (setup == slowToForm)
        {
            // The 30 ms window fills first; slot 2's values are right from
            // then on and fill Lookback 5 ms plus its 20 ms inject offset,
            // plus the kernel's reach.
            const auto formed = juce::roundToInt (0.055 * sampleRate) + InjectKernel::halfTaps;
            CHECK (silence >= formed);
            CHECK (silence <= formed + 2 * blockSize);
        }
        else
        {
            // The 4 ms window and slot 2's 3 ms inject offset, plus the
            // rest of the block the fade-out ended in.
            CHECK (silence <= 2 * blockSize + juce::roundToInt (0.007 * sampleRate) + InjectKernel::halfTaps);
        }
    }

    SECTION ("after the fade-in it sounds like a fresh instance")
    {
        const auto fadeInEnd = silentTo + fadeSamplesAt (sampleRate);
        checkFadeIn (rig.out, fresh.out, silentTo, fadeSamplesAt (sampleRate));

        const auto difference = maxDifference (rig.out, fresh.out, fadeInEnd, rig.now());
        INFO ("largest difference " << difference);
        CHECK (difference <= freshTolerance);
    }

    SECTION ("the audio thread does not allocate")
    {
        CHECK (rig.allocations == 0);
    }
}

TEST_CASE ("Each fade lasts presetFadeMs at any sample rate", "[presets][dip]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    CAPTURE (rate);

    Rig rig (rate);
    Rig fresh (rate, different);
    rig.runMs (warmUpMs);
    fresh.runMs (warmUpMs);

    const auto requestAt = rig.now();
    rig.load (different, "New");
    rig.runMs (300.0);
    fresh.runMs (300.0);

    const auto n = fadeSamplesAt (rate);
    const auto silentFrom = firstZero (rig.out, requestAt);
    const auto silentTo = lastZeroOfRun (rig.out, silentFrom);

    // Out: from the last sample at full level to the first silent one.
    CHECK (silentFrom - (requestAt - 1) == n);

    // In: from the last silent sample, linear, to full level n samples later.
    checkFadeIn (rig.out, fresh.out, silentTo, n);
}

TEST_CASE ("Without audio a load applies at once or after the timeout", "[presets][dip]")
{
    SECTION ("never processed: at once")
    {
        PluginProcessor plugin;
        plugin.prepareToPlay (sampleRate, blockSize);
        plugin.currentPreset.load (presetOf (different), Identity::factory ("New"));

        CHECK_FALSE (plugin.currentPreset.isLoadPending());
        CHECK (plugin.currentPreset.getIdentity() == Identity::factory ("New"));
        CHECK (juce::exactlyEqual (getParam (plugin, "mix"), 80.0f));
    }

    SECTION ("audio stopped during the dip: after the timeout")
    {
        Rig rig;
        rig.runMs (warmUpMs);
        rig.load (different, "New");

        rig.plugin.currentPreset.service();
        CHECK (rig.plugin.currentPreset.isLoadPending());
        CHECK (juce::exactlyEqual (getParam (rig.plugin, "mix"), 100.0f));

        rig.clock.advance (presets::presetLoadTimeoutMs + 50.0);
        rig.plugin.currentPreset.service();
        CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
        CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("New"));
        CHECK (juce::exactlyEqual (getParam (rig.plugin, "mix"), 80.0f));

        // When the audio comes back it starts silent, forms and fades in.
        const auto resumeAt = rig.now();
        rig.runMs (100.0);
        CHECK (juce::exactlyEqual (rig.out[(size_t) resumeAt], 0.0f));
        CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
        CHECK (peak (rig.out, rig.now() - 480) > 0.1f);
    }

    SECTION ("audio stopped for longer than the timeout: at once")
    {
        Rig rig;
        rig.runMs (warmUpMs);
        rig.clock.advance (presets::presetLoadTimeoutMs + 50.0);

        rig.load (different, "New");
        CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
        CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("New"));
    }
}

TEST_CASE ("A load while bypassed applies at once and leaves the output untouched", "[presets][dip]")
{
    Rig rig;
    setParam (rig.plugin, params::id::bypass, 1.0f);
    rig.runMs (50.0); // past the bypass crossfade

    const auto requestAt = rig.now();
    rig.load (different, "New");

    CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
    CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("New"));
    CHECK (juce::exactlyEqual (getParam (rig.plugin, "mix"), 80.0f));

    rig.runMs (200.0);

    // Lookback 0 in both presets: the input exactly.
    bool untouched = true;

    for (int i = requestAt; i < rig.now() && untouched; ++i)
        untouched = juce::exactlyEqual (rig.out[(size_t) i], signalAt (i, 0, sampleRate));

    CHECK (untouched);

    // Formed while bypassed, so leaving bypass is the plain crossfade.
    CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
}

TEST_CASE ("A second request during the dip ends on the second preset", "[presets][dip]")
{
    Rig rig;
    Rig fresh (sampleRate, third);
    rig.runMs (warmUpMs);
    fresh.runMs (warmUpMs);

    const auto requestAt = rig.now();
    rig.load (different, "Second");

    SECTION ("during the fade-out")
    {
        rig.run (2 * blockSize);
        REQUIRE (rig.plugin.currentPreset.getLoadState() == State::fadingOut);
        rig.load (third, "Third");
    }

    SECTION ("while silent, before the first is applied")
    {
        rig.runUntil (State::silent, false);
        CHECK (juce::exactlyEqual (getParam (rig.plugin, "mix"), 100.0f));
        rig.load (third, "Third");
    }

    SECTION ("during the fade-in, which fades out again from where it is")
    {
        rig.runUntil (State::fadingIn);
        CHECK (juce::exactlyEqual (getParam (rig.plugin, "mix"), 80.0f));
        rig.load (third, "Third");

        rig.run (blockSize, false);
        const auto state = rig.plugin.currentPreset.getLoadState();
        CHECK ((state == State::fadingOut || state == State::silent));
    }

    rig.run (juce::roundToInt (0.4 * sampleRate) - (rig.now() - requestAt));
    fresh.run (juce::roundToInt (0.4 * sampleRate));

    CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
    CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
    CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("Third"));
    CHECK (std::abs (getParam (rig.plugin, "mix") - 60.0f) < 1.0e-3f);
    CHECK (juce::exactlyEqual (getParam (rig.plugin, "slot2On"), 0.0f));

    // No step beyond a fade's, and the end sounds like a fresh Third.
    CHECK (maxStep (rig.out, requestAt) <= stepLimit ({ plain, different, third }));
    CHECK (maxDifference (rig.out, fresh.out, rig.now() - 4800, rig.now()) <= freshTolerance);
}

TEST_CASE ("A state load cuts to silence forms and fades in", "[presets][dip][state]")
{
    juce::MemoryBlock state;
    {
        PluginProcessor source;
        different (source);
        source.getStateInformation (state);
    }

    Rig rig;
    Rig fresh (sampleRate, different);
    rig.runMs (warmUpMs);
    fresh.runMs (warmUpMs);

    rig.plugin.randomiser.apply();
    REQUIRE (rig.plugin.randomiser.canUndo());

    SECTION ("on its own")
    {
    }

    SECTION ("over a preset load that waits")
    {
        rig.load (third, "Third");
        rig.run (blockSize, false);
        REQUIRE (rig.plugin.currentPreset.isLoadPending());
    }

    const auto loadAt = rig.now();
    rig.plugin.setStateInformation (state.getData(), (int) state.getSize());

    // Applied before it returns.
    CHECK (juce::exactlyEqual (getParam (rig.plugin, "mix"), 80.0f));
    CHECK_FALSE (rig.plugin.randomiser.canUndo());

    rig.runMs (warmUpMs);
    fresh.run (rig.now() - fresh.now());

    CHECK (juce::exactlyEqual (rig.out[(size_t) loadAt], 0.0f));
    CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
    CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
    CHECK (juce::exactlyEqual (getParam (rig.plugin, "mix"), 80.0f));
    CHECK (maxDifference (rig.out, fresh.out, rig.now() - 4800, rig.now()) <= freshTolerance);
    CHECK (rig.allocations == 0);
}

TEST_CASE ("A state load off the message thread clears the undo later", "[presets][dip][state]")
{
    PluginProcessor plugin;
    juce::MemoryBlock state;
    plugin.getStateInformation (state);

    plugin.randomiser.apply();
    REQUIRE (plugin.randomiser.canUndo());

    std::thread host ([&] { plugin.setStateInformation (state.getData(), (int) state.getSize()); });
    host.join();

    CHECK (plugin.randomiser.canUndo());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    CHECK_FALSE (plugin.randomiser.canUndo());
}

TEST_CASE ("prepareToPlay settles a dip", "[presets][dip]")
{
    Rig rig;
    rig.runMs (warmUpMs);

    SECTION ("a load that was applied needs no Forming")
    {
        rig.load (slowToForm, "New");
        rig.runUntil (State::forming);
        rig.plugin.prepareToPlay (sampleRate, blockSize);
        CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
    }

    SECTION ("a load that waits is applied straight after")
    {
        rig.load (different, "New");
        rig.plugin.prepareToPlay (sampleRate, blockSize);
        CHECK (rig.plugin.currentPreset.getLoadState() == State::silent);

        rig.plugin.currentPreset.service();
        CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
        CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("New"));

        rig.runMs (100.0);
        CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
    }
}

TEST_CASE ("The load timer applies a waiting load", "[presets][dip]")
{
    Rig rig;
    rig.runMs (warmUpMs);
    rig.load (different, "New");

    // Audio between message loop turns, as in a host, with no hand stepping.
    for (int n = 0; n < 40 && rig.plugin.currentPreset.isLoadPending(); ++n)
    {
        rig.run (blockSize, false);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (2 * presets::presetLoadPollMs);
    }

    CHECK_FALSE (rig.plugin.currentPreset.isLoadPending());
    CHECK (rig.plugin.currentPreset.getIdentity() == Identity::factory ("New"));

    rig.runMs (100.0, false);
    CHECK (rig.plugin.currentPreset.getLoadState() == State::idle);
}
