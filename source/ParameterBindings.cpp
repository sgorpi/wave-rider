/*  Wave Rider — the parameters of a slot, an LFO and an envelope, bound for the audio thread
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ParameterBindings.h"
#include "Parameters.h"

namespace
{
    std::atomic<float>* raw (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
    {
        auto* value = apvts.getRawParameterValue (paramId);
        jassert (value != nullptr);
        return value;
    }

    bool isOn (const std::atomic<float>* value) noexcept
    {
        return value->load() >= 0.5f;
    }

    int indexOf (const std::atomic<float>* value) noexcept
    {
        return juce::roundToInt (value->load());
    }

    struct LfoIds
    {
        const char *rateHz, *sync, *division, *shape, *phase, *restart;
    };

    constexpr std::array<LfoIds, ModSources::numLfos> lfoIds { {
        { params::id::lfo1RateHz, params::id::lfo1Sync, params::id::lfo1Division, params::id::lfo1Shape, params::id::lfo1Phase, params::id::lfo1Restart },
        { params::id::lfo2RateHz, params::id::lfo2Sync, params::id::lfo2Division, params::id::lfo2Shape, params::id::lfo2Phase, params::id::lfo2Restart },
    } };

    struct EnvelopeIds
    {
        const char *attackMs, *decayMs, *sustain, *releaseMs, *curve;
    };

    constexpr std::array<EnvelopeIds, ModSources::numEnvelopes> envelopeIds { {
        { params::id::envAttackMs, params::id::envDecayMs, params::id::envSustain, params::id::envReleaseMs, params::id::envCurve },
        { params::id::env2AttackMs, params::id::env2DecayMs, params::id::env2Sustain, params::id::env2ReleaseMs, params::id::env2Curve },
    } };
}

//==============================================================================
SlotParameters SlotParameters::bind (juce::AudioProcessorValueTreeState& apvts, int index)
{
    jassert (index >= 0 && index < params::numSlots);

    const auto id = [index] (const char* suffix) { return params::slotId (index + 1, suffix); };

    SlotParameters p;
    p.on = raw (apvts, id (params::slot::on));
    p.mode = raw (apvts, id (params::slot::mode));
    p.posMs = raw (apvts, id (params::slot::posMs));
    p.posCycles = raw (apvts, id (params::slot::posCycles));
    p.lfo1Depth = raw (apvts, id (params::slot::lfo1Depth));
    p.lfo2Depth = raw (apvts, id (params::slot::lfo2Depth));
    p.envDepth = raw (apvts, id (params::slot::envDepth));
    p.env2Depth = raw (apvts, id (params::slot::env2Depth));
    p.injectLfo1Depth = raw (apvts, id (params::slot::injectLfo1Depth));
    p.injectLfo2Depth = raw (apvts, id (params::slot::injectLfo2Depth));
    p.injectEnvDepth = raw (apvts, id (params::slot::injectEnvDepth));
    p.injectEnv2Depth = raw (apvts, id (params::slot::injectEnv2Depth));
    p.injectLink = raw (apvts, id (params::slot::injectLink));
    p.injectMs = raw (apvts, id (params::slot::injectMs));
    p.gainDb = raw (apvts, id (params::slot::gainDb));
    p.invert = raw (apvts, id (params::slot::invert));
    p.levelLfo2Depth = raw (apvts, id (params::slot::levelLfo2Depth));
    p.levelEnv2Depth = raw (apvts, id (params::slot::levelEnv2Depth));
    p.ceilingDb = raw (apvts, id (params::slot::ceilingDb));
    p.ceilingShape = raw (apvts, id (params::slot::ceilingShape));
    p.tame = raw (apvts, id (params::slot::tame));
    return p;
}

EvalSlot::Targets SlotParameters::read() const noexcept
{
    EvalSlot::Targets targets;
    targets.on = isOn (on);
    targets.noteMode = isOn (mode);
    targets.positionMs = posMs->load();
    targets.positionCycles = posCycles->load();
    targets.lfo1DepthPercent = lfo1Depth->load();
    targets.lfo2DepthPercent = lfo2Depth->load();
    targets.envDepthPercent = envDepth->load();
    targets.env2DepthPercent = env2Depth->load();
    targets.injectLfo1DepthPercent = injectLfo1Depth->load();
    targets.injectLfo2DepthPercent = injectLfo2Depth->load();
    targets.injectEnvDepthPercent = injectEnvDepth->load();
    targets.injectEnv2DepthPercent = injectEnv2Depth->load();
    targets.injectMs = injectMs->load();
    targets.injectLink = isOn (injectLink);
    targets.gainDb = gainDb->load();
    targets.invert = isOn (invert);
    targets.levelLfo2DepthPercent = levelLfo2Depth->load();
    targets.levelEnv2DepthPercent = levelEnv2Depth->load();
    targets.ceilingDb = ceilingDb->load();
    targets.logCeiling = isOn (ceilingShape);
    targets.tame = isOn (tame);
    return targets;
}

//==============================================================================
LfoParameters LfoParameters::bind (juce::AudioProcessorValueTreeState& apvts, int index)
{
    jassert (index >= 0 && index < ModSources::numLfos);

    const auto& ids = lfoIds[(size_t) index];

    LfoParameters p;
    p.rateHz = raw (apvts, ids.rateHz);
    p.sync = raw (apvts, ids.sync);
    p.division = raw (apvts, ids.division);
    p.shape = raw (apvts, ids.shape);
    p.phase = raw (apvts, ids.phase);
    p.restart = raw (apvts, ids.restart);
    return p;
}

ModSources::LfoSettings LfoParameters::read() const noexcept
{
    ModSources::LfoSettings settings;
    settings.rateHz = rateHz->load();
    settings.sync = isOn (sync);
    settings.division = indexOf (division);
    settings.shape = indexOf (shape);
    settings.phaseDegrees = phase->load();
    settings.restart = indexOf (restart);
    return settings;
}

//==============================================================================
EnvelopeParameters EnvelopeParameters::bind (juce::AudioProcessorValueTreeState& apvts, int index)
{
    jassert (index >= 0 && index < ModSources::numEnvelopes);

    const auto& ids = envelopeIds[(size_t) index];

    EnvelopeParameters p;
    p.attackMs = raw (apvts, ids.attackMs);
    p.decayMs = raw (apvts, ids.decayMs);
    p.sustain = raw (apvts, ids.sustain);
    p.releaseMs = raw (apvts, ids.releaseMs);
    p.curve = raw (apvts, ids.curve);
    return p;
}

ModSources::EnvelopeSettings EnvelopeParameters::read() const noexcept
{
    return { attackMs->load(), decayMs->load(), sustain->load(), releaseMs->load(), curve->load() };
}
