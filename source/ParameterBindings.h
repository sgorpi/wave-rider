/*  Wave Rider — the parameters of a slot, an LFO and an envelope, bound for the audio thread
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "dsp/EvalSlot.h"
#include "dsp/ModSources.h"
#include <juce_audio_processors/juce_audio_processors.h>

/*  Binders: each caches the raw parameter values of one slot, LFO or
    envelope, and reads them into the settings its DSP class takes.

    bind() looks the parameters up by ID: call it on the message thread,
    once. read() only loads the cached atomics: no lookup, allocation or
    lock, so the audio thread may call it.

    `index` is 0-based, as in the processor's arrays: slot index 0 is
    params::slotId (1, ...), LFO index 0 is lfo1.
*/

struct SlotParameters
{
    std::atomic<float>* on = nullptr;
    std::atomic<float>* mode = nullptr;
    std::atomic<float>* posMs = nullptr;
    std::atomic<float>* posCycles = nullptr;
    std::atomic<float>* lfo1Depth = nullptr;
    std::atomic<float>* lfo2Depth = nullptr;
    std::atomic<float>* envDepth = nullptr;
    std::atomic<float>* env2Depth = nullptr;
    std::atomic<float>* injectLfo1Depth = nullptr;
    std::atomic<float>* injectLfo2Depth = nullptr;
    std::atomic<float>* injectEnvDepth = nullptr;
    std::atomic<float>* injectEnv2Depth = nullptr;
    std::atomic<float>* injectLink = nullptr;
    std::atomic<float>* injectMs = nullptr;
    std::atomic<float>* gainDb = nullptr;
    std::atomic<float>* invert = nullptr;
    std::atomic<float>* levelLfo2Depth = nullptr;
    std::atomic<float>* levelEnv2Depth = nullptr;
    std::atomic<float>* ceilingDb = nullptr;
    std::atomic<float>* ceilingShape = nullptr;
    std::atomic<float>* tame = nullptr;

    static SlotParameters bind (juce::AudioProcessorValueTreeState& apvts, int index);

    EvalSlot::Targets read() const noexcept;
};

struct LfoParameters
{
    std::atomic<float>* rateHz = nullptr;
    std::atomic<float>* sync = nullptr;
    std::atomic<float>* division = nullptr;
    std::atomic<float>* shape = nullptr;
    std::atomic<float>* phase = nullptr;
    std::atomic<float>* restart = nullptr;

    static LfoParameters bind (juce::AudioProcessorValueTreeState& apvts, int index);

    ModSources::LfoSettings read() const noexcept;
};

struct EnvelopeParameters
{
    std::atomic<float>* attackMs = nullptr;
    std::atomic<float>* decayMs = nullptr;
    std::atomic<float>* sustain = nullptr;
    std::atomic<float>* releaseMs = nullptr;
    std::atomic<float>* curve = nullptr;

    static EnvelopeParameters bind (juce::AudioProcessorValueTreeState& apvts, int index);

    ModSources::EnvelopeSettings read() const noexcept;
};
