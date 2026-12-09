/*  Wave Rider — the current preset: identity, modified flag and loading
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Clock.h"
#include "PresetLibrary.h"
#include "PresetTransition.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

/*  The current preset: which one it is, whether it was edited since it was
    loaded or saved (`*`), and loading one with the dip around it.

    docs/presets.md, "What the session remembers", is the contract;
    docs/architecture.md, "Modified flag" and "Load transition (the dip)",
    says how it works. The library does the file work; this turns its
    results into parameter values and the identity. Message thread, unless
    noted.
*/
namespace presets
{
    class CurrentPreset : private juce::Timer,
                          private juce::AsyncUpdater
    {
      public:
        /** `apvts`, `library` and `clock` must outlive this. */
        CurrentPreset (juce::AudioProcessorValueTreeState& apvts, PresetLibrary& library, const Clock& clock);
        ~CurrentPreset() override;

        /** Called on the message thread after values were replaced by a
            preset load or a state restore. The processor clears the
            Randomiser's undo here. */
        std::function<void()> onValuesReplaced;

        /** Every parameter except bypass, in layout order: what a preset holds. */
        const ParameterList& getParameters() const noexcept { return parameters; }

        //==============================================================================
        // Loading

        /** Reads a preset through the library and loads it. False, with
            nothing changed, if it could not be read. */
        bool load (const Identity& identity);

        /** Parses a preset element and loads it. False, with nothing
            changed, if it is not a preset. */
        bool load (const juce::XmlElement& xml, const Identity& identity);

        bool loadInit() { return load (Identity::factory (initName)); }

        struct StepResult
        {
            Identity target;
            bool failed = false; // the target could not be read; nothing changed
        };

        /** Loads the preset `delta` steps (+1 or -1) from the shown one,
            wrapping around. Two quick steps go two presets on, even while
            the first waits for the dip. */
        StepResult step (int delta);

        /** A loaded preset becomes the current one, unmodified. With audio
            running the output dips first and the values are applied once it
            is silent; until then the identity and values are the old ones.
            While bypassed, or with no block processed within
            presetLoadTimeoutMs, it applies before returning. A second load
            before the first is applied replaces it. */
        void load (const Preset& preset, const Identity& identity);

        /** Applies a waiting load once the output is silent or the timeout
            has passed. A timer calls it every presetLoadPollMs while a load
            waits; tests call it by hand. */
        void service();

        bool isLoadPending() const noexcept { return pendingLoad.has_value(); }

        /** Where the dip is. Any thread. */
        Transition::State getLoadState() const noexcept { return transition.getState(); }

        //==============================================================================
        // Saving. Each returns false, with nothing changed, if the library
        // could not write.

        /** Overwrites the current user preset, keeping its author and
            comment; it becomes unmodified. Ask the library's canSave first:
            on anything else Save acts as Save As. */
        bool save();

        /** Writes the current values as a new user preset, which becomes the
            current one, unmodified. See PresetLibrary::saveAs. */
        bool saveAs (const juce::String& name, const juce::String& author, const juce::String& comment, const juce::String& folder);

        /** Renames the current user preset. The `*` stays as it was: a
            rename doesn't save the sound. */
        bool rename (const juce::String& newName);

        /** Moves the current user preset to the trash. The sound and the
            name stay; Save then acts as Save As. */
        bool remove();

        /** Writes the current sound under the current name to any file,
            modified or not, with the stored author and comment of a user
            preset, else the last author. The current preset and `*` stay. */
        bool exportTo (const juce::File& file);

        /** The current values as a preset element, with the plugin and state
            versions filled in. */
        std::unique_ptr<juce::XmlElement> createXml (const Metadata& metadata) const;

        //==============================================================================
        // Identity

        /** Any thread. */
        Identity getIdentity() const;
        bool isModified() const noexcept { return modified.load(); }

        /** What the preset row shows: the preset being loaded while a load
            waits for the dip, else the current one. */
        Identity getShownIdentity() const;
        bool isShownModified() const;

        //==============================================================================
        // State

        /** Replaces the `Preset` child of a state about to be saved. */
        void writeState (juce::ValueTree& state) const;

        /** After the parameters were replaced from a saved state: `presetChild`
            is that state's `Preset` child, or invalid if it had none. The
            values are the reference for `*` from now on. Cuts to silence,
            forms and fades in; a load that still waits is dropped. Any
            thread: onValuesReplaced follows on the message thread. */
        void restoreState (const juce::ValueTree& presetChild);

        //==============================================================================
        /** The dip's audio-thread calls, for the processor. */
        Transition::AudioSide getAudioSide() noexcept { return Transition::AudioSide (transition); }

      private:
        // One listener per parameter, so the flag needs no ID lookup.
        struct Watcher final : juce::AudioProcessorValueTreeState::Listener
        {
            Watcher (CurrentPreset& o, size_t i) : owner (o), index (i) {}
            void parameterChanged (const juce::String&, float newValue) override { owner.parameterChanged (index, newValue); }

            CurrentPreset& owner;
            size_t index;
        };

        struct PendingLoad
        {
            Preset preset;
            Identity identity;
            Transition::Generation generation = 0;
            juce::uint32 requestedAtMs = 0;
        };

        void parameterChanged (size_t index, float newValue) noexcept;
        void timerCallback() override { service(); }
        void handleAsyncUpdate() override;

        /** Sets the values, identity and `*` reference of a preset now. */
        void applyNow (const Preset& preset, const Identity& identity);
        void valuesReplaced();

        /** Makes the current values the reference for `*` and clears it. */
        void resetReference() noexcept;
        void setIdentity (const Identity& identity);

        juce::AudioProcessorValueTreeState& apvts;
        PresetLibrary& library;
        const Clock& clock;
        const std::atomic<float>* bypass;

        ParameterList parameters;
        std::vector<std::unique_ptr<Watcher>> watchers;
        std::unique_ptr<std::atomic<float>[]> reference; // values the last load or save set
        std::atomic<bool> modified { false };

        mutable juce::CriticalSection identityLock;
        Identity identity = Identity::factory (initName);

        // The dip. Message thread, except the transition.
        Transition transition;
        std::optional<PendingLoad> pendingLoad;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurrentPreset)
    };
}
