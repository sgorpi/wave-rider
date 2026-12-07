/*  Wave Rider — the audio processor: signal chain, state and presets
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "WaveRiderState", params::createParameterLayout())
{
    inputGainDb = apvts.getRawParameterValue (params::id::inputGainDb);
    preFilterHz = apvts.getRawParameterValue (params::id::preFilterHz);
    polyDegree = apvts.getRawParameterValue (params::id::polyDegree);
    polyWindowMs = apvts.getRawParameterValue (params::id::polyWindowMs);
    lookback = apvts.getRawParameterValue (params::id::lookback);

    glideMs = apvts.getRawParameterValue (params::id::glideMs);
    lfoParams[0] = { apvts.getRawParameterValue (params::id::lfo1RateHz),
        apvts.getRawParameterValue (params::id::lfo1Sync),
        apvts.getRawParameterValue (params::id::lfo1Division),
        apvts.getRawParameterValue (params::id::lfo1Shape),
        apvts.getRawParameterValue (params::id::lfo1Phase),
        apvts.getRawParameterValue (params::id::lfo1Restart) };
    lfoParams[1] = { apvts.getRawParameterValue (params::id::lfo2RateHz),
        apvts.getRawParameterValue (params::id::lfo2Sync),
        apvts.getRawParameterValue (params::id::lfo2Division),
        apvts.getRawParameterValue (params::id::lfo2Shape),
        apvts.getRawParameterValue (params::id::lfo2Phase),
        apvts.getRawParameterValue (params::id::lfo2Restart) };
    envelopeParams[0] = { apvts.getRawParameterValue (params::id::envAttackMs),
        apvts.getRawParameterValue (params::id::envDecayMs),
        apvts.getRawParameterValue (params::id::envSustain),
        apvts.getRawParameterValue (params::id::envReleaseMs),
        apvts.getRawParameterValue (params::id::envCurve) };
    envelopeParams[1] = { apvts.getRawParameterValue (params::id::env2AttackMs),
        apvts.getRawParameterValue (params::id::env2DecayMs),
        apvts.getRawParameterValue (params::id::env2Sustain),
        apvts.getRawParameterValue (params::id::env2ReleaseMs),
        apvts.getRawParameterValue (params::id::env2Curve) };

    for (int n = 1; n <= params::numSlots; ++n)
    {
        auto& p = slotParams[(size_t) (n - 1)];
        p.on = apvts.getRawParameterValue (params::slotId (n, params::slot::on));
        p.mode = apvts.getRawParameterValue (params::slotId (n, params::slot::mode));
        p.posMs = apvts.getRawParameterValue (params::slotId (n, params::slot::posMs));
        p.posCycles = apvts.getRawParameterValue (params::slotId (n, params::slot::posCycles));
        p.lfo1Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::lfo1Depth));
        p.lfo2Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::lfo2Depth));
        p.envDepth = apvts.getRawParameterValue (params::slotId (n, params::slot::envDepth));
        p.env2Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::env2Depth));
        p.injectLfo1Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::injectLfo1Depth));
        p.injectLfo2Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::injectLfo2Depth));
        p.injectEnvDepth = apvts.getRawParameterValue (params::slotId (n, params::slot::injectEnvDepth));
        p.injectEnv2Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::injectEnv2Depth));
        p.injectLink = apvts.getRawParameterValue (params::slotId (n, params::slot::injectLink));
        p.injectMs = apvts.getRawParameterValue (params::slotId (n, params::slot::injectMs));
        p.gainDb = apvts.getRawParameterValue (params::slotId (n, params::slot::gainDb));
        p.invert = apvts.getRawParameterValue (params::slotId (n, params::slot::invert));
        p.levelLfo2Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::levelLfo2Depth));
        p.levelEnv2Depth = apvts.getRawParameterValue (params::slotId (n, params::slot::levelEnv2Depth));
        p.ceilingDb = apvts.getRawParameterValue (params::slotId (n, params::slot::ceilingDb));
        p.ceilingShape = apvts.getRawParameterValue (params::slotId (n, params::slot::ceilingShape));
        p.tame = apvts.getRawParameterValue (params::slotId (n, params::slot::tame));
    }
    peakCutDb = apvts.getRawParameterValue (params::id::peakCutDb);
    evalDriveDb = apvts.getRawParameterValue (params::id::evalDriveDb);
    evalGritType = apvts.getRawParameterValue (params::id::evalGritType);
    evalGrit = apvts.getRawParameterValue (params::id::evalGrit);
    wetMode = apvts.getRawParameterValue (params::id::wetMode);
    mix = apvts.getRawParameterValue (params::id::mix);
    totalDriveDb = apvts.getRawParameterValue (params::id::totalDriveDb);
    totalGritType = apvts.getRawParameterValue (params::id::totalGritType);
    totalGrit = apvts.getRawParameterValue (params::id::totalGrit);
    hardClipOn = apvts.getRawParameterValue (params::id::hardClipOn);
    hardClipDb = apvts.getRawParameterValue (params::id::hardClipDb);
    outputGainDb = apvts.getRawParameterValue (params::id::outputGainDb);
    bypass = apvts.getRawParameterValue (params::id::bypass);

    apvts.addParameterListener (params::id::lookback, this);

    presetParameters = presets::presetParameters (*this);
    presetReference = std::make_unique<std::atomic<float>[]> (presetParameters.size());

    for (size_t i = 0; i < presetParameters.size(); ++i)
    {
        presetWatchers.push_back (std::make_unique<PresetWatcher> (*this, i));
        apvts.addParameterListener (presetParameters[i]->paramID, presetWatchers.back().get());
    }

    // A new instance is factory Init, unmodified.
    resetPresetReference();

    // Until prepareToPlay gives the real sample rate, this assumes 48 kHz.
    reportLatency();
}

PluginProcessor::~PluginProcessor()
{
    stopTimer();
    apvts.removeParameterListener (params::id::lookback, this);

    for (size_t i = 0; i < presetWatchers.size(); ++i)
        apvts.removeParameterListener (presetParameters[i]->paramID, presetWatchers[i].get());

    cancelPendingUpdate();
}

//==============================================================================
const juce::String PluginProcessor::getName() const
{
    return JucePlugin_Name;
}

bool PluginProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}

bool PluginProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}

bool PluginProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}

double PluginProcessor::getTailLengthSeconds() const
{
    // The longest positive inject offset plus the window. The Lookback is
    // latency, not tail.
    return maxInjectSeconds + (double) polyWindowMs->load() / 1000.0;
}

int PluginProcessor::getNumPrograms()
{
    return 1; // NB: some hosts don't cope very well if you tell them there are 0 programs,
    // so this should be at least 1, even if you're not really implementing programs.
}

int PluginProcessor::getCurrentProgram()
{
    return 0;
}

void PluginProcessor::setCurrentProgram (int index)
{
    juce::ignoreUnused (index);
}

const juce::String PluginProcessor::getProgramName (int index)
{
    juce::ignoreUnused (index);
    return {};
}

void PluginProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

//==============================================================================
int PluginProcessor::windowSamplesFor (float windowMs, int degree, double sampleRate) noexcept
{
    const auto maxWindow = (int) std::ceil (maxWindowSeconds * sampleRate);
    const auto wanted = juce::roundToInt ((double) windowMs * sampleRate / 1000.0);

    return juce::jlimit (1, maxWindow, juce::jmax (wanted, degree + 2));
}

int PluginProcessor::lookbackSamplesFor (int choiceIndex, double sampleRate) noexcept
{
    // Same order as params::lookbackChoices().
    static constexpr std::array<double, 3> milliseconds { 0.0, 5.0, 20.0 };

    const auto index = (size_t) juce::jlimit (0, (int) milliseconds.size() - 1, choiceIndex);
    return juce::roundToInt (milliseconds[index] * sampleRate / 1000.0);
}

void PluginProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    juce::ignoreUnused (parameterID, newValue); // only registered for lookback

    if (juce::MessageManager::existsAndIsCurrentThread())
        reportLatency();
    else
        triggerAsyncUpdate();
}

void PluginProcessor::handleAsyncUpdate()
{
    reportLatency();

    if (undoClearPending.exchange (false))
        randomiser.clearUndo();
}

void PluginProcessor::reportLatency()
{
    setLatencySamples (lookbackSamplesFor (juce::roundToInt (lookback->load()), currentSampleRate));
}

void PluginProcessor::setLookbackSamples (int samples) noexcept
{
    lookbackSamples = samples;
}

float PluginProcessor::advanceLookbackFade() noexcept
{
    if (lookbackTarget != lookbackSamples)
    {
        lookbackGain.setTargetValue (0.0f);
        const auto gain = lookbackGain.getNextValue();

        // Silent now. The delays keep their whole history, so the new read
        // points have content straight away.
        if (gain <= 0.0f)
            setLookbackSamples (lookbackTarget);

        return gain;
    }

    lookbackGain.setTargetValue (1.0f);
    return lookbackGain.getNextValue();
}

void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    inputGain.reset (sampleRate, gainSmoothingSeconds);
    outputGain.reset (sampleRate, gainSmoothingSeconds);
    mixAmount.reset (sampleRate, gainSmoothingSeconds);
    preFilterCutoff.reset (sampleRate, gainSmoothingSeconds);
    bypassAmount.reset (sampleRate, fadeSeconds);
    residualAmount.reset (sampleRate, fadeSeconds);
    recoveryGain.reset (sampleRate, fadeSeconds);
    recoveryGain.setCurrentAndTargetValue (1.0f);
    lookbackGain.reset (sampleRate, fadeSeconds);
    hardClipAmount.reset (sampleRate, fadeSeconds);
    hardClipLevel.reset (sampleRate, gainSmoothingSeconds);

    peakCut.prepare (sampleRate);
    evalShaper.prepare (sampleRate);
    totalShaper.prepare (sampleRate);

    degreeFadeSamples = juce::jmax (1, juce::roundToInt (fadeSeconds * sampleRate));

    preFilter.prepare ({ sampleRate, (juce::uint32) juce::jmax (1, samplesPerBlock), (juce::uint32) maxChannels });
    preFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    preFilter.reset();
    maxFilterHz = (float) (0.45 * sampleRate);

    for (auto& slot : slots)
        slot.prepare (sampleRate);

    modSources.prepare (sampleRate);

    const auto maxWindow = (int) std::ceil (maxWindowSeconds * sampleRate);
    const auto maxLookback = (int) std::ceil (maxLookbackSeconds * sampleRate);
    const auto maxInject = (int) std::ceil (maxInjectSeconds * sampleRate);

    for (auto& fit : fits)
        fit.prepare (sampleRate, maxWindow);

    for (auto& channel : injectDelays)
        for (auto& delay : channel)
            delay.prepare (maxLookback + maxInject);

    maxInjectSamples = (double) maxInject;

    for (auto& delay : dryDelays)
        delay.prepare (maxLookback);

    for (auto& delay : bypassDelays)
        delay.prepare (maxLookback);

    scopeHistoryLength = juce::jlimit (2, ScopeSnapshot::capacity, (int) std::ceil (scopeHistorySeconds * sampleRate));
    scopeFutureSamples = juce::jlimit (0, scopeHistoryLength / 2, juce::roundToInt (scopeFutureSeconds * sampleRate));
    scopeIntervalSamples = juce::jmax (1, juce::roundToInt (sampleRate / maxScopeRateHz));
    scopeWriteIndex = 0;
    scopeHistory.fill (0.0f);
    scopeActive = false;

    // The latency depends on the sample rate.
    reportLatency();

    // Start at the current settings, so playback does not open with a ramp.
    // The play head may only be asked during processBlock; the first block
    // brings the tempo and position.
    updateTargets ({});
    snapToTargets();

    // That snap answers any applied preset load as well.
    presetTransition.prepare (sampleRate);
}

void PluginProcessor::releaseResources()
{
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();

    return in == out && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void PluginProcessor::updateTargets (const ModSources::Transport& transport) noexcept
{
    inputGain.setTargetValue (juce::Decibels::decibelsToGain (inputGainDb->load()));
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputGainDb->load()));
    bypassAmount.setTargetValue (bypass->load() >= 0.5f ? 1.0f : 0.0f);
    residualAmount.setTargetValue (wetMode->load() >= 0.5f ? 1.0f : 0.0f);
    mixAmount.setTargetValue (juce::jlimit (0.0f, 1.0f, mix->load() / 100.0f));
    preFilterCutoff.setTargetValue ((double) juce::jlimit (20.0f, preFilterOffHz, preFilterHz->load()));
    hardClipAmount.setTargetValue (hardClipOn->load() >= 0.5f ? 1.0f : 0.0f);
    hardClipLevel.setTargetValue (juce::Decibels::decibelsToGain (juce::jmin (0.0f, hardClipDb->load())));

    peakCut.setTarget (peakCutDb->load());
    evalShaper.setTargets (evalDriveDb->load(), juce::roundToInt (evalGritType->load()), evalGrit->load());
    totalShaper.setTargets (totalDriveDb->load(), juce::roundToInt (totalGritType->load()), totalGrit->load());

    lookbackTarget = lookbackSamplesFor (juce::roundToInt (lookback->load()), currentSampleRate);

    ModSources::Settings mod;
    mod.glideMs = glideMs->load();
    mod.transport = transport;

    for (size_t n = 0; n < envelopeParams.size(); ++n)
    {
        const auto& p = envelopeParams[n];
        mod.envelopes[n] = { p.attackMs->load(), p.decayMs->load(), p.sustain->load(), p.releaseMs->load(), p.curve->load() };
    }

    for (size_t n = 0; n < lfoParams.size(); ++n)
    {
        const auto& p = lfoParams[n];
        mod.lfos[n].rateHz = p.rateHz->load();
        mod.lfos[n].sync = p.sync->load() >= 0.5f;
        mod.lfos[n].division = juce::roundToInt (p.division->load());
        mod.lfos[n].shape = juce::roundToInt (p.shape->load());
        mod.lfos[n].phaseDegrees = p.phase->load();
        mod.lfos[n].restart = juce::roundToInt (p.restart->load());
    }

    modSources.setSettings (mod);

    for (size_t n = 0; n < slots.size(); ++n)
    {
        const auto& p = slotParams[n];

        EvalSlot::Targets targets;
        targets.on = p.on->load() >= 0.5f;
        targets.noteMode = p.mode->load() >= 0.5f;
        targets.positionMs = p.posMs->load();
        targets.positionCycles = p.posCycles->load();
        targets.lfo1DepthPercent = p.lfo1Depth->load();
        targets.lfo2DepthPercent = p.lfo2Depth->load();
        targets.envDepthPercent = p.envDepth->load();
        targets.env2DepthPercent = p.env2Depth->load();
        targets.injectLfo1DepthPercent = p.injectLfo1Depth->load();
        targets.injectLfo2DepthPercent = p.injectLfo2Depth->load();
        targets.injectEnvDepthPercent = p.injectEnvDepth->load();
        targets.injectEnv2DepthPercent = p.injectEnv2Depth->load();
        targets.injectMs = p.injectMs->load();
        targets.injectLink = p.injectLink->load() >= 0.5f;
        targets.gainDb = p.gainDb->load();
        targets.invert = p.invert->load() >= 0.5f;
        targets.levelLfo2DepthPercent = p.levelLfo2Depth->load();
        targets.levelEnv2DepthPercent = p.levelEnv2Depth->load();
        targets.ceilingDb = p.ceilingDb->load();
        targets.logCeiling = p.ceilingShape->load() >= 0.5f;
        targets.tame = p.tame->load() >= 0.5f;
        slots[n].setTargets (targets);
    }

    const auto degree = juce::jlimit (0, PolyFit::maxDegree, juce::roundToInt (polyDegree->load()));

    // A degree change that arrives during a crossfade waits for it to end.
    if (degreeFadeRemaining == 0 && degree != degreeTo)
    {
        degreeFrom = degreeTo;
        degreeTo = degree;
        degreeFadeRemaining = degreeFadeSamples;
    }

    const auto window = windowSamplesFor (polyWindowMs->load(), degree, currentSampleRate);

    for (auto& fit : fits)
        fit.setWindow (window);
}

void PluginProcessor::snapToTargets() noexcept
{
    bypassAmount.setCurrentAndTargetValue (bypassAmount.getTargetValue());

    modSources.reset();
    frames = {};

    for (auto& delay : dryDelays)
        delay.clear();

    for (auto& delay : bypassDelays)
        delay.clear();

    snapForPresetLoad();
}

void PluginProcessor::snapForPresetLoad() noexcept
{
    inputGain.setCurrentAndTargetValue (inputGain.getTargetValue());
    outputGain.setCurrentAndTargetValue (outputGain.getTargetValue());
    residualAmount.setCurrentAndTargetValue (residualAmount.getTargetValue());
    mixAmount.setCurrentAndTargetValue (mixAmount.getTargetValue());
    preFilterCutoff.setCurrentAndTargetValue (preFilterCutoff.getTargetValue());
    filterCutoffInUse = (float) preFilterCutoff.getCurrentValue();
    preFilter.setCutoffFrequency (juce::jmin (filterCutoffInUse, maxFilterHz));
    hardClipAmount.setCurrentAndTargetValue (hardClipAmount.getTargetValue());
    hardClipLevel.setCurrentAndTargetValue (hardClipLevel.getTargetValue());
    recoveryGain.setCurrentAndTargetValue (1.0f);

    peakCut.snapToTarget();
    evalShaper.snapToTargets();
    totalShaper.snapToTargets();

    for (auto& slot : slots)
        slot.snapToTargets();

    modSources.snapToTargets();

    // The degree as set now, also if a change was waiting for a crossfade.
    degreeTo = juce::jlimit (0, PolyFit::maxDegree, juce::roundToInt (polyDegree->load()));
    degreeFrom = degreeTo;
    degreeFadeRemaining = 0;

    // The fits start again at the target window. Their history was taken
    // with the old input gain and pre-filter, so it could not be kept anyway.
    for (auto& fit : fits)
        fit.reset();

    for (auto& channel : injectDelays)
        for (auto& delay : channel)
            delay.clear();

    setLookbackSamples (lookbackTarget);
    lookbackGain.setCurrentAndTargetValue (1.0f);
}

bool PluginProcessor::isFormedAfterSnap (int written, int numChannels) const noexcept
{
    // The fits hold a full window again.
    int window = 0;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto& fit = fits[(size_t) ch];

        if (fit.isTransitioning())
            return false;

        window = juce::jmax (window, fit.getWindowSamples());
    }

    if (written < window || written < lookbackSamples)
        return false;

    // A slot's values are right only from then on. Its delay must then be
    // filled with them up to its read point, plus the kernel's reach on the
    // old side. Off slots read nothing.
    const auto lookbackDelay = (double) lookbackSamples;

    for (const auto& frame : frames)
    {
        if (juce::exactlyEqual (frame.gain, 0.0f))
            continue;

        const auto inject = juce::jlimit (-lookbackDelay, maxInjectSamples, frame.injectSamples);

        if ((double) written < (double) window + lookbackDelay + inject + (double) InjectKernel::halfTaps + 1.0)
            return false;
    }

    return true;
}

ModSources::Transport PluginProcessor::readTransport() const noexcept
{
    ModSources::Transport transport;

    // getPosition() can be costly in some hosts; it is asked once per block.
    if (auto* head = getPlayHead())
    {
        if (const auto position = head->getPosition())
        {
            transport.playing = position->getIsPlaying();

            if (const auto bpm = position->getBpm())
                transport.bpm = *bpm;

            if (const auto ppq = position->getPpqPosition())
                transport.ppq = *ppq;

            if (const auto time = position->getTimeInSamples())
                transport.timeInSamples = *time;
        }
    }

    return transport;
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer,
    juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels(), maxChannels);

    for (auto ch = numChannels; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    // A preset load is checked before the parameters are read, so that a
    // snap sees every value the message thread applied before it.
    const auto snapForPreset = presetTransition.beginBlock();

    updateTargets (readTransport());

    if (snapForPreset)
        snapForPresetLoad();

    // A scope that opens starts afresh; captures from before it closed
    // would not line up with the input any more.
    const auto scopeOpen = scopeViewers.load (std::memory_order_relaxed) > 0;

    if (scopeOpen && ! scopeActive)
    {
        scopeCountdown = 0;
        scopeCaptureCount = 0;
    }

    scopeActive = scopeOpen;

    std::array<float*, maxChannels> data {};

    for (int ch = 0; ch < numChannels; ++ch)
        data[(size_t) ch] = buffer.getWritePointer (ch);

    // The block is split at every MIDI event, so notes act on the sample
    // they arrive at. The raw bytes are read in place: building a
    // juce::MidiMessage can allocate.
    int done = 0;

    for (const auto event : midiMessages)
    {
        const auto at = juce::jlimit (done, numSamples, event.samplePosition);
        processSamples (data, numChannels, done, at);
        done = at;

        modSources.handleMidi (event.data, event.numBytes);
    }

    processSamples (data, numChannels, done, numSamples);

    noteOnCount.store (modSources.getNoteOnCount(), std::memory_order_relaxed);
}

void PluginProcessor::advanceScope() noexcept
{
    ++scopeSampleCount;

    // Take the fit and the slots of this sample.
    if (--scopeCountdown <= 0)
    {
        scopeCountdown += scopeIntervalSamples;

        if (scopeCountdown <= 0)
            scopeCountdown = scopeIntervalSamples;

        if (scopeCaptureCount < (int) scopeCaptures.size())
        {
            auto& capture = scopeCaptures[(size_t) ((scopeCaptureFirst + scopeCaptureCount) % (int) scopeCaptures.size())];
            ++scopeCaptureCount;

            capture.at = scopeSampleCount;
            auto& moment = capture.moment;

            const auto& fit = fits[0].getActiveFit();
            fit.getNormalisedCoefficients (moment.coefficients);
            moment.windowSamples = fit.getWindowSamples();
            moment.degree = degreeTo;
            moment.lookbackSamples = lookbackSamples;

            const auto lowest = -(double) lookbackSamples;
            const auto period = modSources.getValues().periodSamples;

            for (size_t n = 0; n < frames.size(); ++n)
            {
                const auto& frame = frames[n];
                auto& slot = moment.slots[n];
                slot.on = ! juce::exactlyEqual (frame.gain, 0.0f);
                slot.positionSamples = frame.positionSamples;
                slot.injectSamples = juce::jlimit (lowest, maxInjectSamples, frame.injectSamples);
                slot.gain = (double) frame.gain * (double) frame.levelMod * frame.tame;

                const auto reach = slots[n].getReach (period);
                slot.reachLow = reach.position.low;
                slot.reachHigh = reach.position.high;
                slot.injectReachLow = juce::jlimit (lowest, maxInjectSamples, reach.inject.low);
                slot.injectReachHigh = juce::jlimit (lowest, maxInjectSamples, reach.inject.high);
            }

            moment.preFilterHz = juce::jmin (filterCutoffInUse, maxFilterHz);
            moment.preFilterAmount = preFilterAmount (filterCutoffInUse);
            moment.peakCutFrequency = peakCut.getFrequency();
            moment.peakCutQ = peakCut.getQ();
            moment.peakCutDb = peakCut.getCutDb();
        }
    }

    // Publish the oldest capture once the input after it has come in.
    if (scopeCaptureCount == 0)
        return;

    const auto& capture = scopeCaptures[(size_t) scopeCaptureFirst];

    if (scopeSampleCount - capture.at < scopeFutureSamples)
        return;

    auto& snapshot = scopeExchange.getWriteBuffer();

    // The history ring, oldest first.
    const auto length = (size_t) scopeHistoryLength;
    const auto split = (size_t) scopeWriteIndex;
    const auto history = scopeHistory.begin();
    std::copy (history + (std::ptrdiff_t) split, history + (std::ptrdiff_t) length, snapshot.samples.begin());
    std::copy (history, history + (std::ptrdiff_t) split, snapshot.samples.begin() + (std::ptrdiff_t) (length - split));
    snapshot.numSamples = scopeHistoryLength;
    snapshot.futureSamples = (int) (scopeSampleCount - capture.at);

    static_cast<ScopeMoment&> (snapshot) = capture.moment;
    snapshot.sampleRate = currentSampleRate;

    scopeExchange.publish();

    scopeCaptureFirst = (scopeCaptureFirst + 1) % (int) scopeCaptures.size();
    --scopeCaptureCount;
}

void PluginProcessor::processSamples (const std::array<float*, maxChannels>& data, int numChannels, int start, int end) noexcept
{
    // Everything keeps running while bypassed, so that leaving bypass never
    // lands on a stale gain or a fit with an old window.
    for (int i = start; i < end; ++i)
    {
        const auto gainIn = inputGain.getNextValue();
        const auto gainOut = outputGain.getNextValue();
        const auto dryAmount = bypassAmount.getNextValue();
        const auto residual = residualAmount.getNextValue();
        const auto wetAmount = mixAmount.getNextValue();
        const auto recovery = recoveryGain.getNextValue();

        // Every sample while the cutoff moves: steps in the coefficients
        // would click in a slot beyond the window.
        const auto cutoff = (float) preFilterCutoff.getNextValue();
        const auto filterAmount = preFilterAmount (cutoff);

        if (! juce::exactlyEqual (cutoff, filterCutoffInUse))
        {
            filterCutoffInUse = cutoff;
            preFilter.setCutoffFrequency (juce::jmin (cutoff, maxFilterHz));
        }

        const auto lookbackFade = advanceLookbackFade();
        const auto clipAmount = hardClipAmount.getNextValue();
        const auto clipLevel = hardClipLevel.getNextValue();
        const auto evalShape = evalShaper.advance();
        const auto totalShape = totalShaper.advance();

        const auto mod = modSources.advance();

        for (size_t n = 0; n < slots.size(); ++n)
            frames[n] = slots[n].advance (mod);

        const auto dipGain = presetTransition.isIdle()
                                 ? 1.0f
                                 : presetTransition.advance ([this, numChannels] (int written) { return isFormedAfterSnap (written, numChannels); });

        const double degreeMix = 1.0 - (double) degreeFadeRemaining / (double) degreeFadeSamples;

        if (degreeFadeRemaining > 0)
            --degreeFadeRemaining;

        // The bell follows channel 0's fit; all channels share its window.
        peakCut.advance (fits[0], degreeFrom, degreeTo, degreeMix);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& fit = fits[(size_t) ch];
            const auto in = data[(size_t) ch][i];

            // Non-finite input never enters the filter, the fit or the
            // shapers; it would stay in their state for good. The filter
            // always runs, so its state is valid when it fades in.
            const auto gained = in * gainIn;
            const auto dryNow = std::isfinite (gained) ? gained : 0.0f;
            const auto filtered = preFilter.processSample (ch, dryNow);

            const auto fitInput = dryNow + filterAmount * (filtered - dryNow);
            fit.push ((double) fitInput);

            if (ch == 0)
            {
                // Tame depends on the window, the degree and the
                // position, which all channels share; the samples do not matter.
                for (auto& frame : frames)
                    if (! juce::exactlyEqual (frame.gain, 0.0f))
                        frame.tame = EvalSlot::tameGain (fit, frame, degreeFrom, degreeTo, degreeMix);

                scopeHistory[(size_t) scopeWriteIndex] = fitInput;

                if (++scopeWriteIndex >= scopeHistoryLength)
                    scopeWriteIndex = 0;
            }

            // Each slot's value for now goes into its delay; the wet signal
            // for time now - lookback reads it back at lookback + inject.
            // An inject offset is limited to -lookback .. +maxInject.
            auto& delays = injectDelays[(size_t) ch];
            const auto lookbackDelay = (double) lookbackSamples;
            float wet = 0.0f;

            for (size_t n = 0; n < frames.size(); ++n)
            {
                const auto& frame = frames[n];
                float scaled = 0.0f;

                if (! juce::exactlyEqual (frame.gain, 0.0f))
                {
                    const auto value = EvalSlot::read (fit, frame, degreeFrom, degreeTo, degreeMix);

                    if (std::isfinite (value))
                    {
                        scaled = EvalSlot::scale (value, frame) * recovery;
                    }
                    else
                    {
                        // Should not happen with finite input. Start the fit
                        // again and fade the wet signal back in.
                        fit.reset();
                        recoveryGain.setCurrentAndTargetValue (0.0f);
                        recoveryGain.setTargetValue (1.0f);
                    }
                }

                auto& delay = delays[n];
                delay.push (scaled);
                const auto inject = juce::jlimit (-lookbackDelay, maxInjectSamples, frame.injectSamples);
                wet += delay.read (lookbackDelay + inject, injectKernel);
            }

            // From here on everything is at time now - lookback.
            const auto dry = dryDelays[(size_t) ch].process (dryNow, lookbackSamples);
            const auto untouched = bypassDelays[(size_t) ch].process (in, lookbackSamples);

            wet = peakCut.process (wet, ch);
            wet = evalShaper.process (wet, evalShape, ch);
            wet -= residual * dry;

            // Written as two products so that both ends of Mix are exact.
            auto out = totalShaper.process (dry * (1.0f - wetAmount) + wet * wetAmount, totalShape, ch);

            if (clipAmount > 0.0f)
                out += clipAmount * (juce::jlimit (-clipLevel, clipLevel, out) - out);

            out *= gainOut;
            out = std::isfinite (out) ? juce::jlimit (-safetyCeiling, safetyCeiling, out) : 0.0f;

            // The preset dip, before bypass: a bypassed plugin is never dipped.
            if (dipGain < 1.0f)
                out *= dipGain;

            // Fully bypassed: the input exactly as it came in, delayed by
            // the reported latency.
            if (dryAmount >= 1.0f)
                out = untouched;
            else if (dryAmount > 0.0f)
                out += dryAmount * (untouched - out);

            data[(size_t) ch][i] = lookbackFade >= 1.0f ? out : out * lookbackFade;
        }

        if (scopeActive && numChannels > 0)
            advanceScope();
    }
}

//==============================================================================
bool PluginProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

juce::AudioProcessorParameter* PluginProcessor::getBypassParameter() const
{
    return apvts.getParameter (params::id::bypass);
}

//==============================================================================
void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    // The identity lives in the processor; the state gets a fresh copy.
    state.removeChild (state.getChildWithName (presets::presetState::type), nullptr);
    state.appendChild (presets::presetState::toValueTree (getPresetIdentity(), isPresetModified()), nullptr);

    if (auto xml = state.createXml())
    {
        xml->setAttribute (stateVersionAttr, stateVersion);
        copyXmlToBinary (*xml, destData);
    }
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    stateMigration::migrate (state, xml->getIntAttribute (stateVersionAttr, stateMigration::unversioned));
    state.removeProperty (stateVersionAttr, nullptr);

    const auto stored = presets::presetState::fromValueTree (state.getChildWithName (presets::presetState::type));
    state.removeChild (state.getChildWithName (presets::presetState::type), nullptr);

    apvts.replaceState (state);

    // The sound comes from the parameters in the state, never from a preset
    // file. These values are what `*` is measured against from now on.
    resetPresetReference();
    setPresetIdentity (stored.identity);
    presetModified = stored.modified;

    // This can't wait for a fade-out: cut to silence, form and fade in. A
    // preset load that is still waiting is dropped by the timer.
    presetTransition.applyDirect();

    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        randomiser.clearUndo();
    }
    else
    {
        undoClearPending = true;
        triggerAsyncUpdate();
    }
}

//==============================================================================
std::unique_ptr<juce::XmlElement> PluginProcessor::createPresetXml (const presets::Metadata& metadata) const
{
    auto m = metadata;
    m.presetVersion = presets::presetVersion;
    m.stateVersion = stateVersion;
    m.pluginVersion = VERSION;
    return presets::toXml (presets::capture (presetParameters, m), presetParameters);
}

void PluginProcessor::applyPreset (const presets::Preset& preset, const presets::Identity& identity)
{
    JUCE_ASSERT_MESSAGE_THREAD
    jassert (preset.values.size() == presetParameters.size());

    // The bypassed output doesn't depend on the preset, and without audio
    // nothing would fade out.
    if (bypass->load() >= 0.5f || ! presetTransition.isAudioRunning())
    {
        pendingLoad.reset();
        stopTimer();
        applyPresetNow (preset, identity);
        presetTransition.applyDirect();
        return;
    }

    pendingLoad = PendingLoad { preset, identity, presetTransition.requestFadeOut(), juce::Time::getMillisecondCounter() };
    startTimer (presets::presetLoadPollMs);
}

void PluginProcessor::servicePresetLoad()
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (! pendingLoad.has_value())
    {
        stopTimer();
        return;
    }

    // A state load came in since; its values win.
    if (presetTransition.isSuperseded (pendingLoad->generation))
    {
        pendingLoad.reset();
        stopTimer();
        return;
    }

    const auto waited = juce::Time::getMillisecondCounter() - pendingLoad->requestedAtMs;

    if (! presetTransition.isSilentFor (pendingLoad->generation) && (double) waited < presets::presetLoadTimeoutMs)
        return;

    const auto load = std::move (*pendingLoad);
    pendingLoad.reset();
    stopTimer();

    applyPresetNow (load.preset, load.identity);
    presetTransition.markApplied (load.generation);
}

void PluginProcessor::applyPresetNow (const presets::Preset& preset, const presets::Identity& identity)
{
    // The new values become the reference first, so the parameter changes
    // below don't count as edits.
    for (size_t i = 0; i < presetParameters.size() && i < preset.values.size(); ++i)
        presetReference[i] = preset.values[i];

    for (size_t i = 0; i < presetParameters.size() && i < preset.values.size(); ++i)
    {
        auto* parameter = presetParameters[i];
        const auto normalised = parameter->convertTo0to1 (preset.values[i]);

        if (juce::exactlyEqual (normalised, parameter->getValue()))
            continue;

        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (normalised);
        parameter->endChangeGesture();
    }

    // The values the parameters actually hold, which can differ in the
    // last bit from the file's after the range mapping.
    resetPresetReference();
    setPresetIdentity (identity);
    randomiser.clearUndo();
}

bool PluginProcessor::loadPreset (const juce::XmlElement& xml, const presets::Identity& identity)
{
    const auto preset = presets::parse (xml, presetParameters);

    if (! preset)
        return false;

    applyPreset (*preset, identity);
    return true;
}

bool PluginProcessor::loadPreset (const presets::Identity& identity)
{
    const auto xml = presetLibrary.read (identity);
    return xml != nullptr && loadPreset (*xml, identity);
}

void PluginProcessor::presetSaved (const presets::Identity& identity)
{
    resetPresetReference();
    setPresetIdentity (identity);
}

void PluginProcessor::presetRenamed (const presets::Identity& identity)
{
    setPresetIdentity (identity);
}

presets::Identity PluginProcessor::getPresetIdentity() const
{
    const juce::ScopedLock lock (presetIdentityLock);
    return presetIdentity;
}

void PluginProcessor::setPresetIdentity (const presets::Identity& identity)
{
    const juce::ScopedLock lock (presetIdentityLock);
    presetIdentity = identity;
}

void PluginProcessor::presetParameterChanged (size_t index, float newValue) noexcept
{
    // May be called on any thread, the audio thread included. A host echoing
    // back the value a load set is not an edit.
    if (! juce::exactlyEqual (newValue, presetReference[index].load()))
        presetModified = true;
}

void PluginProcessor::resetPresetReference() noexcept
{
    for (size_t i = 0; i < presetParameters.size(); ++i)
        presetReference[i] = presets::realValue (*presetParameters[i]);

    presetModified = false;
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
