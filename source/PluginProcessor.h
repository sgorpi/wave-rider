/*  Wave Rider — the audio processor: signal chain and state
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Parameters.h"
#include "Randomiser.h"
#include "StateMigration.h"
#include "dsp/DegreeFade.h"
#include "dsp/EvalSlot.h"
#include "dsp/FitPair.h"
#include "dsp/InjectDelay.h"
#include "dsp/LogGlide.h"
#include "dsp/ModSources.h"
#include "dsp/PeakCut.h"
#include "dsp/SampleDelay.h"
#include "dsp/ScopeCapture.h"
#include "dsp/Shaper.h"
#include "presets/CurrentPreset.h"
#include "presets/PresetLibrary.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#if (MSVC)
    #include "ipps.h"
#endif

class PluginProcessor : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater
{
  public:
    PluginProcessor();

    /** For tests: `clock` times the preset load and must outlive the processor. */
    explicit PluginProcessor (const presets::Clock& clock);

    ~PluginProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock; // keeps the double-precision overload visible

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    /** Written into the saved state as the `stateVersion` attribute. */
    static constexpr int stateVersion = stateMigration::currentVersion;
    static inline const juce::Identifier stateVersionAttr { "stateVersion" };

    juce::AudioProcessorValueTreeState apvts;

    /** The Randomise button's logic and undo. Message thread only. */
    Randomiser randomiser { apvts };

    /** Factory and user presets on disk. Message thread only. */
    PresetLibrary presetLibrary;

    /** The current preset: its identity, `*` and loading. The editor's
        preset row talks to it directly. */
    presets::CurrentPreset currentPreset;

    /** The longest window and the fixed output ceiling. See docs/architecture.md. */
    static constexpr double maxWindowSeconds = 0.05;
    static constexpr float safetyCeiling = 2.0f;

    /** The longest Lookback and the longest positive inject offset. */
    static constexpr double maxLookbackSeconds = 0.02;
    static constexpr double maxInjectSeconds = 0.05;

    /** The Lookback in samples for an index into params::lookbackChoices().
        This is also the latency reported to the host. */
    static int lookbackSamplesFor (int choiceIndex, double sampleRate) noexcept;

    /** The window in samples for the given settings: rounded, at least
        degree + 2 and at most 50 ms. */
    static int windowSamplesFor (float windowMs, int degree, double sampleRate) noexcept;

    /** Read access for tests and, later, the scope. Audio thread state. */
    const FitPair& getFit (int channel) const noexcept { return fits[(size_t) channel]; }

    /** Read access for tests and, later, the scope. Audio thread state: the
        modulation sources and each slot's controls at the last processed sample. */
    const ModSources& getModSources() const noexcept { return modSources; }
    const EvalSlot::Frame& getSlotFrame (int slot) const noexcept { return frames[(size_t) slot]; }

    /** The scope's data, for the editor: register a viewer there and fetch
        from its exchange. */
    ScopeCapture& getScope() noexcept { return scope; }

    /** Counts the note-ons the audio thread has seen, wrapping around; the
        editor's note light flashes when it changes. Any thread. */
    juce::uint32 getNoteOnCount() const noexcept { return noteOnCount.load (std::memory_order_relaxed); }

  private:
    static constexpr int maxChannels = 2;
    static constexpr double gainSmoothingSeconds = 0.02;
    static constexpr double fadeSeconds = 0.01; // bypass, wet mode, degree, recovery

    // The pre-filter fades out over the top of its range and is fully out of
    // the path at 20 kHz.
    static constexpr float preFilterOffHz = 20000.0f;
    static constexpr float preFilterFadeHz = 2000.0f;

    /** How much of the pre-filter's output the fit gets, 0 .. 1, for a
        cutoff in Hz: 1 up to preFilterOffHz - preFilterFadeHz, 0 at
        preFilterOffHz. The curve 6t⁵ - 15t⁴ + 10t³ starts and ends with zero
        slope and curvature, so a fast sweep through the fade does not click
        in a slot beyond the window. */
    static float preFilterAmount (float cutoffHz) noexcept
    {
        const auto t = juce::jlimit (0.0f, 1.0f, (preFilterOffHz - cutoffHz) / preFilterFadeHz);
        return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }

    void updateTargets (const ModSources::Transport& transport) noexcept;
    void processSamples (const std::array<float*, maxChannels>& data, int numChannels, int start, int end) noexcept;

    /** The play head's state, read once per block. Only valid in processBlock. */
    ModSources::Transport readTransport() const noexcept;

    /** Starts afresh at the current settings: every smoother, crossfade,
        delay, fit and modulation source. For prepareToPlay. */
    void snapToTargets() noexcept;

    /** For a preset load, while the output is silent: every smoother and
        crossfade jumps to its target, the fits start again at the target
        window and the inject delays are cleared. Notes, the envelope, the
        LFO phases and the dry and bypass delays run on. */
    void snapForPresetLoad() noexcept;

    /** True once the sound has formed after a preset snap, `written`
        samples ago: the fits hold a full window, and every audible slot's
        inject delay and the dry delay hold enough to read. Audio thread. */
    bool isFormedAfterSnap (int written, int numChannels) const noexcept;

    /** The fit and the slots of the current sample, for the scope. */
    void fillScopeMoment (ScopeMoment& moment) const noexcept;

    // Lookback: the listener may be called on any thread; the latency is
    // reported from the message thread.
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void reportLatency();
    void setLookbackSamples (int samples) noexcept;
    float advanceLookbackFade() noexcept;

    // The preset dip's audio-thread side.
    presets::Transition::AudioSide presetTransition;

    struct SlotParams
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
    };

    std::atomic<float>* inputGainDb = nullptr;
    std::atomic<float>* preFilterHz = nullptr;
    std::atomic<float>* polyDegree = nullptr;
    std::atomic<float>* polyWindowMs = nullptr;
    std::atomic<float>* lookback = nullptr;

    struct LfoParams
    {
        std::atomic<float>* rateHz = nullptr;
        std::atomic<float>* sync = nullptr;
        std::atomic<float>* division = nullptr;
        std::atomic<float>* shape = nullptr;
        std::atomic<float>* phase = nullptr;
        std::atomic<float>* restart = nullptr;
    };

    struct EnvelopeParams
    {
        std::atomic<float>* attackMs = nullptr;
        std::atomic<float>* decayMs = nullptr;
        std::atomic<float>* sustain = nullptr;
        std::atomic<float>* releaseMs = nullptr;
        std::atomic<float>* curve = nullptr;
    };

    std::atomic<float>* glideMs = nullptr;
    std::array<LfoParams, ModSources::numLfos> lfoParams;
    std::array<EnvelopeParams, ModSources::numEnvelopes> envelopeParams;

    std::array<SlotParams, params::numSlots> slotParams;
    std::atomic<float>* peakCutDb = nullptr;
    std::atomic<float>* evalDriveDb = nullptr;
    std::atomic<float>* evalGritType = nullptr;
    std::atomic<float>* evalGrit = nullptr;
    std::atomic<float>* wetMode = nullptr;
    std::atomic<float>* mix = nullptr;
    std::atomic<float>* totalDriveDb = nullptr;
    std::atomic<float>* totalGritType = nullptr;
    std::atomic<float>* totalGrit = nullptr;
    std::atomic<float>* hardClipOn = nullptr;
    std::atomic<float>* hardClipDb = nullptr;
    std::atomic<float>* outputGainDb = nullptr;
    std::atomic<float>* bypass = nullptr;

    double currentSampleRate = 48000.0;

    juce::SmoothedValue<float> inputGain;
    juce::SmoothedValue<float> outputGain;
    juce::SmoothedValue<float> bypassAmount; // 0 = processed, 1 = untouched input
    juce::SmoothedValue<float> residualAmount; // 0 = Normal, 1 = Residual
    juce::SmoothedValue<float> mixAmount; // 0 = dry, 1 = wet
    juce::SmoothedValue<float> recoveryGain; // fades the wet signal back in after a fit reset
    juce::SmoothedValue<float> hardClipAmount; // 0 = off, 1 = clipping
    juce::SmoothedValue<float> hardClipLevel; // linear
    LogGlide preFilterCutoff; // Hz

    juce::dsp::StateVariableTPTFilter<float> preFilter;
    float maxFilterHz = 20000.0f;
    float filterCutoffInUse = 0.0f; // Hz, as last given to the filter

    std::array<FitPair, maxChannels> fits;
    std::array<EvalSlot, params::numSlots> slots;
    std::array<EvalSlot::Frame, params::numSlots> frames; // the slots' controls for the current sample
    ModSources modSources;

    PeakCut peakCut; // on the sum of the slots
    Shaper evalShaper; // on the sum of the slots, after Peak cut
    Shaper totalShaper; // after the mix

    // Each slot's scaled values per channel, read back at Lookback + inject.
    const InjectKernel injectKernel;
    std::array<std::array<InjectDelay, params::numSlots>, maxChannels> injectDelays;
    double maxInjectSamples = 0.0;
    std::array<SampleDelay, maxChannels> dryDelays; // after the input gain, for mix and Residual
    std::array<SampleDelay, maxChannels> bypassDelays; // the untouched input, for bypass

    // Lookback change: fade out, move the read points, fade in.
    int lookbackSamples = 0; // in use
    int lookbackTarget = 0; // from the parameter, read once per block
    juce::SmoothedValue<float> lookbackGain;

    DegreeFade degreeFade;

    ScopeCapture scope;

    std::atomic<juce::uint32> noteOnCount { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
