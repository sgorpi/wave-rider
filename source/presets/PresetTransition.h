/*  Wave Rider — the dip around a preset load
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Clock.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>

/*  The dip around a preset load: docs/architecture.md, "Load transition
    (the dip)". This header is the one place for its timing.

    The output fades out on the old settings, holds silence while the new
    values are applied and snapped to, stays silent while the new sound
    forms, and fades back in.

    The two threads share three counters and nothing else:
    - requested: bumped by the message thread for every load. A load that
      is not yet applied asks the audio thread to fade out.
    - applied: the newest request whose values are in the parameters. When
      it moves on, the audio thread snaps to the parameters and forms.
    - silentFor: the newest request the audio thread has gone silent for.
      The message thread applies a load once this has caught up with it.

    A request that is applied directly (bypass, no audio, a state load)
    bumps requested and applied together, so it never waits for silence and
    any fade-out still queued before it is answered by the same snap.
*/
namespace presets
{
    /** Each fade, out and in. */
    inline constexpr double presetFadeMs = 10.0;

    /** How long a load waits for the audio thread to go silent, and how long
        without a processed block counts as the audio not running. */
    inline constexpr double presetLoadTimeoutMs = 200.0;

    /** How often the message thread checks a load that is waiting. */
    inline constexpr int presetLoadPollMs = 5;

    class Transition
    {
      public:
        enum class State {
            idle,
            fadingOut,
            silent, // waiting for the message thread to apply
            forming, // applied and snapped, waiting for the fit and delays to fill
            fadingIn
        };

        using Generation = std::uint32_t;

        /** `clock` must outlive the transition. */
        explicit Transition (const Clock& clockToUse) noexcept : clock (clockToUse) {}

        //==============================================================================
        // Message thread (applyDirect: any thread).

        /** A load that waits for silence. Returns its generation. */
        Generation requestFadeOut() noexcept { return requested.fetch_add (1) + 1; }

        /** The audio thread has gone silent for this request or a newer one. */
        bool isSilentFor (Generation generation) const noexcept { return silentFor.load() >= generation; }

        /** Something newer was applied in the meantime (a state load). */
        bool isSuperseded (Generation generation) const noexcept { return applied.load() >= generation; }

        /** The values of this request are now in the parameters. */
        void markApplied (Generation generation) noexcept { raise (applied, generation); }

        /** Values were applied without waiting for silence: the output cuts
            to silence at the next block, forms and fades in. */
        void applyDirect() noexcept { markApplied (requested.fetch_add (1) + 1); }

        /** A block was processed within the timeout. */
        bool isAudioRunning() const noexcept
        {
            if (!hasProcessed.load())
                return false;

            const auto elapsed = clock.nowMs() - lastBlockMs.load();
            return (double) elapsed < presetLoadTimeoutMs;
        }

        State getState() const noexcept { return (State) publishedState.load(); }

        //==============================================================================
        // Audio thread.

        /** From prepareToPlay, which snaps everything anyway: an applied load
            needs no further snap, and a load that waits for silence gets it
            at once. */
        void prepare (double sampleRate) noexcept
        {
            fadeSamples = juce::jmax (1, juce::roundToInt (presetFadeMs * sampleRate / 1000.0));
            snapped = applied.load();
            target = requested.load();

            if (target != snapped)
            {
                position = 0;
                setState (State::silent);
                raise (silentFor, target);
            }
            else
            {
                position = fadeSamples;
                setState (State::idle);
            }
        }

        /** Once per block, before the parameters are read. True: snap to the
            parameters now; the output is silent until the sound has formed. */
        bool beginBlock() noexcept
        {
            lastBlockMs.store (clock.nowMs());
            hasProcessed.store (true);

            // Applied first, then requested: a request is only ever applied
            // after it was requested, so this order never sees an applied
            // request as still waiting.
            const auto nowApplied = applied.load();
            const auto nowRequested = requested.load();
            auto snap = false;

            if (nowApplied != snapped)
            {
                snapped = nowApplied;
                snap = true;
                position = 0;
                formingSamples = 0;
                setState (State::forming);
            }

            if (nowRequested != nowApplied)
            {
                // A load is waiting. Fade out from wherever the gain is.
                target = nowRequested;

                if (state == State::silent)
                    raise (silentFor, target);
                else
                    setState (State::fadingOut);
            }

            return snap;
        }

        bool isIdle() const noexcept { return state == State::idle; }

        /** The dip gain for one sample, linear per sample over presetFadeMs.
            `isFormed (samplesSinceSnap)` is asked once per sample while forming. */
        template <typename IsFormed>
        float advance (IsFormed&& isFormed) noexcept
        {
            switch (state)
            {
                case State::idle:
                    return 1.0f;

                case State::fadingOut:
                    if (--position <= 0)
                    {
                        position = 0;
                        setState (State::silent);
                        raise (silentFor, target);
                    }
                    break;

                case State::silent:
                    break;

                case State::forming:
                    if (isFormed (formingSamples))
                        setState (State::fadingIn);
                    else
                        ++formingSamples;
                    break;

                case State::fadingIn:
                    if (++position >= fadeSamples)
                    {
                        position = fadeSamples;
                        setState (State::idle);
                    }
                    break;
            }

            return (float) position / (float) fadeSamples;
        }

        int getFadeSamples() const noexcept { return fadeSamples; }

        //==============================================================================
        /** The audio thread's calls and nothing else, for the processor. */
        class AudioSide
        {
          public:
            explicit AudioSide (Transition& t) noexcept : transition (t) {}

            void prepare (double sampleRate) noexcept { transition.prepare (sampleRate); }
            bool beginBlock() noexcept { return transition.beginBlock(); }
            bool isIdle() const noexcept { return transition.isIdle(); }
            int getFadeSamples() const noexcept { return transition.getFadeSamples(); }

            template <typename IsFormed>
            float advance (IsFormed&& isFormed) noexcept
            {
                return transition.advance (std::forward<IsFormed> (isFormed));
            }

          private:
            Transition& transition;
        };

      private:
        static void raise (std::atomic<Generation>& counter, Generation value) noexcept
        {
            auto current = counter.load();

            while (current < value && !counter.compare_exchange_weak (current, value))
            {
            }
        }

        void setState (State newState) noexcept
        {
            state = newState;
            publishedState.store ((int) newState);
        }

        const Clock& clock;

        // Shared.
        std::atomic<Generation> requested { 0 };
        std::atomic<Generation> applied { 0 };
        std::atomic<Generation> silentFor { 0 };
        std::atomic<int> publishedState { (int) State::idle };
        std::atomic<juce::uint32> lastBlockMs { 0 };
        std::atomic<bool> hasProcessed { false };

        // Audio thread only.
        State state = State::idle;
        Generation snapped = 0; // the applied request last snapped to
        Generation target = 0; // the request being faded out for
        int fadeSamples = 480;
        int position = 480; // 0 = silent, fadeSamples = full level
        int formingSamples = 0;
    };
}
