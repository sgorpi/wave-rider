/*  Wave Rider — the current preset: identity, modified flag and loading
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "CurrentPreset.h"

#include "../Parameters.h"
#include "../StateMigration.h"

namespace presets
{
    CurrentPreset::CurrentPreset (juce::AudioProcessorValueTreeState& state, PresetLibrary& presetLibrary, const Clock& clockToUse)
        : apvts (state),
          library (presetLibrary),
          clock (clockToUse),
          bypass (state.getRawParameterValue (params::id::bypass)),
          parameters (presetParameters (state.processor)),
          reference (std::make_unique<std::atomic<float>[]> (parameters.size())),
          transition (clockToUse)
    {
        jassert (bypass != nullptr);

        for (size_t i = 0; i < parameters.size(); ++i)
        {
            watchers.push_back (std::make_unique<Watcher> (*this, i));
            apvts.addParameterListener (parameters[i]->paramID, watchers.back().get());
        }

        // A new instance is factory Init, unmodified.
        resetReference();
    }

    CurrentPreset::~CurrentPreset()
    {
        stopTimer();
        cancelPendingUpdate();

        for (size_t i = 0; i < watchers.size(); ++i)
            apvts.removeParameterListener (parameters[i]->paramID, watchers[i].get());
    }

    //==============================================================================
    bool CurrentPreset::load (const Identity& toLoad)
    {
        const auto xml = library.read (toLoad);
        return xml != nullptr && load (*xml, toLoad);
    }

    bool CurrentPreset::load (const juce::XmlElement& xml, const Identity& toLoad)
    {
        const auto preset = parse (xml, parameters);

        if (!preset)
            return false;

        load (*preset, toLoad);
        return true;
    }

    CurrentPreset::StepResult CurrentPreset::step (int delta)
    {
        const auto entry = library.step (getShownIdentity(), delta);

        // There is always at least Init to step to.
        if (!entry.has_value())
            return { getShownIdentity(), false };

        return { entry->identity, !load (entry->identity) };
    }

    void CurrentPreset::load (const Preset& preset, const Identity& toLoad)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        jassert (preset.values.size() == parameters.size());

        // The bypassed output doesn't depend on the preset, and without audio
        // nothing would fade out.
        if (bypass->load() >= 0.5f || !transition.isAudioRunning())
        {
            pendingLoad.reset();
            stopTimer();
            applyNow (preset, toLoad);
            transition.applyDirect();
            return;
        }

        pendingLoad = PendingLoad { preset, toLoad, transition.requestFadeOut(), clock.nowMs() };
        startTimer (presetLoadPollMs);
    }

    void CurrentPreset::service()
    {
        JUCE_ASSERT_MESSAGE_THREAD

        if (!pendingLoad.has_value())
        {
            stopTimer();
            return;
        }

        // A state load came in since; its values win.
        if (transition.isSuperseded (pendingLoad->generation))
        {
            pendingLoad.reset();
            stopTimer();
            return;
        }

        const auto waited = clock.nowMs() - pendingLoad->requestedAtMs;

        if (!transition.isSilentFor (pendingLoad->generation) && (double) waited < presetLoadTimeoutMs)
            return;

        const auto pending = std::move (*pendingLoad);
        pendingLoad.reset();
        stopTimer();

        applyNow (pending.preset, pending.identity);
        transition.markApplied (pending.generation);
    }

    void CurrentPreset::applyNow (const Preset& preset, const Identity& toLoad)
    {
        // The new values become the reference first, so the parameter changes
        // below don't count as edits.
        for (size_t i = 0; i < parameters.size() && i < preset.values.size(); ++i)
            reference[i] = preset.values[i];

        for (size_t i = 0; i < parameters.size() && i < preset.values.size(); ++i)
        {
            auto* parameter = parameters[i];
            const auto normalised = parameter->convertTo0to1 (preset.values[i]);

            if (juce::exactlyEqual (normalised, parameter->getValue()))
                continue;

            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (normalised);
            parameter->endChangeGesture();
        }

        // The values the parameters actually hold, which can differ in the
        // last bit from the file's after the range mapping.
        resetReference();
        setIdentity (toLoad);
        valuesReplaced();
    }

    //==============================================================================
    bool CurrentPreset::save()
    {
        const auto current = getIdentity();

        Metadata metadata;
        metadata.name = current.name;

        if (!library.save (current, *createXml (metadata)))
            return false;

        resetReference();
        setIdentity (current);
        return true;
    }

    bool CurrentPreset::saveAs (const juce::String& name, const juce::String& author, const juce::String& comment, const juce::String& folder)
    {
        const auto saved = library.saveAs (*createXml ({}), name, author, comment, folder);

        if (!saved.has_value())
            return false;

        resetReference();
        setIdentity (*saved);
        return true;
    }

    bool CurrentPreset::rename (const juce::String& newName)
    {
        const auto renamed = library.rename (getIdentity(), newName);

        if (!renamed.has_value())
            return false;

        setIdentity (*renamed);
        return true;
    }

    bool CurrentPreset::remove()
    {
        return library.remove (getIdentity());
    }

    bool CurrentPreset::exportTo (const juce::File& file)
    {
        const auto current = getIdentity();

        Metadata metadata;
        metadata.name = current.name;
        metadata.author = library.getLastAuthor();

        if (current.source == Source::user)
        {
            if (const auto stored = library.readMetadata (current))
            {
                metadata.author = stored->author;
                metadata.comment = stored->comment;
            }
        }

        return library.exportTo (file, *createXml (metadata));
    }

    std::unique_ptr<juce::XmlElement> CurrentPreset::createXml (const Metadata& metadata) const
    {
        auto m = metadata;
        m.presetVersion = presetVersion;
        m.stateVersion = stateMigration::currentVersion;
        m.pluginVersion = VERSION;
        return toXml (capture (parameters, m), parameters);
    }

    //==============================================================================
    Identity CurrentPreset::getIdentity() const
    {
        const juce::ScopedLock lock (identityLock);
        return identity;
    }

    void CurrentPreset::setIdentity (const Identity& newIdentity)
    {
        const juce::ScopedLock lock (identityLock);
        identity = newIdentity;
    }

    Identity CurrentPreset::getShownIdentity() const
    {
        return pendingLoad.has_value() ? pendingLoad->identity : getIdentity();
    }

    bool CurrentPreset::isShownModified() const
    {
        return !pendingLoad.has_value() && isModified();
    }

    //==============================================================================
    void CurrentPreset::writeState (juce::ValueTree& state) const
    {
        state.removeChild (state.getChildWithName (presetState::type), nullptr);
        state.appendChild (presetState::toValueTree (getIdentity(), isModified()), nullptr);
    }

    void CurrentPreset::restoreState (const juce::ValueTree& presetChild)
    {
        const auto stored = presetState::fromValueTree (presetChild);

        // The sound comes from the parameters in the state, never from a
        // preset file. These values are what `*` is measured against from now on.
        resetReference();
        setIdentity (stored.identity);
        modified = stored.modified;

        // This can't wait for a fade-out: cut to silence, form and fade in. A
        // preset load that is still waiting is dropped by service().
        transition.applyDirect();

        if (juce::MessageManager::existsAndIsCurrentThread())
            valuesReplaced();
        else
            triggerAsyncUpdate();
    }

    void CurrentPreset::handleAsyncUpdate()
    {
        valuesReplaced();
    }

    void CurrentPreset::valuesReplaced()
    {
        if (onValuesReplaced)
            onValuesReplaced();
    }

    //==============================================================================
    void CurrentPreset::parameterChanged (size_t index, float newValue) noexcept
    {
        // May be called on any thread, the audio thread included. A host echoing
        // back the value a load set is not an edit.
        if (!juce::exactlyEqual (newValue, reference[index].load()))
            modified = true;
    }

    void CurrentPreset::resetReference() noexcept
    {
        for (size_t i = 0; i < parameters.size(); ++i)
            reference[i] = realValue (*parameters[i]);

        modified = false;
    }
}
