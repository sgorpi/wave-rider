/*  Wave Rider — the audio processor: signal chain, state and presets
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Parameters.h"
#include "Randomiser.h"
#include "StateMigration.h"
#include "dsp/EvalSlot.h"
#include "dsp/FitPair.h"
#include "dsp/ModSources.h"
#include "dsp/PeakComp.h"
#include "dsp/InjectDelay.h"
#include "dsp/LogGlide.h"
#include "dsp/SampleDelay.h"
#include "dsp/ScopeSnapshot.h"
#include "dsp/Shaper.h"
#include "presets/PresetLibrary.h"
#include "presets/PresetTransition.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#if (MSVC)
    #include "ipps.h"
#endif

class PluginProcessor : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater,
                        private juce::Timer
{
public:
    PluginProcessor();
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

    //==============================================================================
    // The current preset: docs/presets.md, "What the session remembers", and
    // docs/architecture.md, "Modified flag". Message thread, unless noted.

    /** Every parameter except bypass, in layout order: what a preset holds. */
    const presets::ParameterList& getPresetParameters() const noexcept { return presetParameters; }

    /** The current values as a preset element, with the plugin and state
        versions filled in. */
    std::unique_ptr<juce::XmlElement> createPresetXml (const presets::Metadata& metadata) const;

    /** Loads a parsed preset, which then becomes the current one, unmodified.
        With audio running the output dips first and the values are applied
        once it is silent (docs/architecture.md, "Load transition (the dip)");
        until then the identity and values are the old ones. While bypassed,
        or with no block processed within presets::presetLoadTimeoutMs, it
        applies before returning. A second load before the first is applied
        replaces it. */
    void applyPreset (const presets::Preset& preset, const presets::Identity& identity);

    /** Parses and applies a preset element. False, with nothing changed, if
        it is not a preset. */
    bool loadPreset (const juce::XmlElement& xml, const presets::Identity& identity);

    /** Reads a preset through presetLibrary and applies it. */
    bool loadPreset (const presets::Identity& identity);
    bool loadInit() { return loadPreset (presets::Identity::factory (presets::initName)); }

    /** After a Save, Save As or Rename: `identity` becomes the current preset,
        unmodified, with the current values as the reference for `*`. */
    void presetSaved (const presets::Identity& identity);

    /** After a Rename: `identity` becomes the current preset's name and path.
        The `*` stays as it was, because a rename doesn't save the sound. */
    void presetRenamed (const presets::Identity& identity);

    /** Any thread. */
    presets::Identity getPresetIdentity() const;
    bool isPresetModified() const noexcept { return presetModified.load(); }

    /** A load is waiting for the output to go silent. */
    bool isPresetLoadPending() const noexcept { return pendingLoad.has_value(); }

    /** Where the dip is. Any thread. */
    presets::Transition::State getPresetLoadState() const noexcept { return presetTransition.getState(); }

    /** Applies a waiting load once the output is silent or the timeout has
        passed. Called by a timer every presets::presetLoadPollMs while a load
        waits; public so that tests can step it. */
    void servicePresetLoad();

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

    /** The scope's data, for the editor. The audio thread takes the fit and
        the slots at most maxScopeRateHz times per second, and only while at
        least one viewer is registered, and publishes each snapshot
        scopeFutureSeconds later with the input of that time included. */
    static constexpr double maxScopeRateHz = 30.0;
    static constexpr double scopeHistorySeconds = 0.15;
    static constexpr double scopeFutureSeconds = 0.05;
    ScopeExchange& getScopeExchange() noexcept { return scopeExchange; }

    /** Counts the note-ons the audio thread has seen, wrapping around; the
        editor's note light flashes when it changes. Any thread. */
    juce::uint32 getNoteOnCount() const noexcept { return noteOnCount.load (std::memory_order_relaxed); }
    void addScopeViewer() noexcept { scopeViewers.fetch_add (1, std::memory_order_relaxed); }
    void removeScopeViewer() noexcept { scopeViewers.fetch_sub (1, std::memory_order_relaxed); }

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

    /** Takes the fit and the slots for the scope, and publishes a snapshot
        once the input after them has come in. Once per sample, after the
        channels, while a scope is open. */
    void advanceScope() noexcept;

    // Lookback: the listener may be called on any thread; the latency is
    // reported from the message thread.
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void reportLatency();
    void setLookbackSamples (int samples) noexcept;
    float advanceLookbackFade() noexcept;

    // Presets: one listener per preset parameter, so the flag needs no ID lookup.
    struct PresetWatcher final : juce::AudioProcessorValueTreeState::Listener
    {
        PresetWatcher (PluginProcessor& o, size_t i) : owner (o), index (i) {}
        void parameterChanged (const juce::String&, float newValue) override { owner.presetParameterChanged (index, newValue); }

        PluginProcessor& owner;
        size_t index;
    };

    void presetParameterChanged (size_t index, float newValue) noexcept;

    /** Sets the values, identity and `*` reference of a preset now. */
    void applyPresetNow (const presets::Preset& preset, const presets::Identity& identity);

    void timerCallback() override { servicePresetLoad(); }

    // The dip. Message thread, except presetTransition.
    struct PendingLoad
    {
        presets::Preset preset;
        presets::Identity identity;
        presets::Transition::Generation generation = 0;
        juce::uint32 requestedAtMs = 0;
    };

    presets::Transition presetTransition;
    std::optional<PendingLoad> pendingLoad;
    std::atomic<bool> undoClearPending { false }; // a state load off the message thread

    /** Makes the current values the reference for `*` and clears it. */
    void resetPresetReference() noexcept;
    void setPresetIdentity (const presets::Identity& identity);

    presets::ParameterList presetParameters;
    std::vector<std::unique_ptr<PresetWatcher>> presetWatchers;
    std::unique_ptr<std::atomic<float>[]> presetReference; // values the last load or save set
    std::atomic<bool> presetModified { false };
    mutable juce::CriticalSection presetIdentityLock;
    presets::Identity presetIdentity = presets::Identity::factory (presets::initName);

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
        std::atomic<float>* levelComp = nullptr;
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
    std::atomic<float>* peakCompDb = nullptr;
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

    PeakComp peakComp; // on the sum of the slots
    Shaper evalShaper; // on the sum of the slots, after Peak comp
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

    // Degree crossfade: degreeFrom fades into degreeTo.
    int degreeFrom = 3;
    int degreeTo = 3;
    int degreeFadeSamples = 1;
    int degreeFadeRemaining = 0;

    // Scope: the fit's input on channel 0, kept for scopeHistorySeconds.
    std::array<float, ScopeSnapshot::capacity> scopeHistory {};
    int scopeHistoryLength = 1;
    int scopeWriteIndex = 0;
    int scopeFutureSamples = 0;
    int scopeIntervalSamples = 1;
    int scopeCountdown = 0;
    juce::int64 scopeSampleCount = 0; // samples processed while a scope was open
    bool scopeActive = false; // a scope is open, read once per block

    // The fit and slots taken for a snapshot, waiting for the input after them.
    struct ScopeCapture
    {
        juce::int64 at = 0; // scopeSampleCount of the fit's newest sample
        std::array<double, PolyFit::numCoefficients> coefficients {};
        int windowSamples = 1;
        int degree = 0;
        int lookbackSamples = 0;
        std::array<ScopeSnapshot::Slot, ScopeSnapshot::numSlots> slots {};
    };

    std::array<ScopeCapture, 4> scopeCaptures {}; // a FIFO; scopeFutureSeconds holds at most two
    int scopeCaptureFirst = 0;
    int scopeCaptureCount = 0;

    std::atomic<juce::uint32> noteOnCount { 0 };

    std::atomic<int> scopeViewers { 0 };
    ScopeExchange scopeExchange;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
