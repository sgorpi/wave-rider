/*  Wave Rider — modulation sources: MIDI note stack, envelope, LFOs
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <optional>

/*  The modulation sources shared by all slots and channels: the tracked MIDI
    note (as a period, with glide), two ADSR envelopes and two LFOs.

    Call setSettings() once per block, handleMidi() at the sample an event
    falls on, and advance() once per sample. Nothing in here allocates.
*/

/** Held notes, last-note priority. */
class NoteStack
{
public:
    static constexpr int capacity = 16;

    /** Puts the note on top. A note that is already held moves to the top;
        when the stack is full the oldest note is dropped. */
    void noteOn (int note) noexcept;

    /** Returns true if the note was held. */
    bool noteOff (int note) noexcept;

    void clear() noexcept { size = 0; }
    bool isEmpty() const noexcept { return size == 0; }
    int getNumHeld() const noexcept { return size; }

    /** The newest held note, or -1. */
    int top() const noexcept { return size > 0 ? notes[(size_t) (size - 1)] : -1; }

private:
    std::array<int, capacity> notes {};
    int size = 0;
};

/** ADSR, 0 .. 1, with one curve for all segments. A retrigger starts the
    attack from the current level.

    Each of attack, decay and release runs a phase from 0 to 1 at a constant
    rate and maps it through the curve. A positive curve starts fast and ends
    slow, a negative one starts slow. When the phase is not known (after a
    retrigger, or when the curve or the sustain level changes), it is found
    again by inverting the curve at the current level, so the output never
    jumps. Curve 0 is a plain linear ADSR. */
class Envelope
{
public:
    /** The exponent at a curve of ±100 %: the segment shape is
        (1 - e^(-k t)) / (1 - e^(-k)) with k = curve × maxCurveExponent. At
        +100 % a segment covers 63 % of its way in the first sixth of its time. */
    static constexpr double maxCurveExponent = 6.0;

    /** The segment shape for an exponent k, at a phase t of 0 .. 1. */
    static double curveShape (double t, double k) noexcept;

    /** The phase at which curveShape() reaches y (0 .. 1). */
    static double curvePhase (double y, double k) noexcept;

    enum class Stage { idle,
        attack,
        decay,
        sustain,
        release };

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Times in ms, sustain 0 .. 1, curve -1 .. +1. */
    void setParameters (float attackMs, float decayMs, float sustainLevel, float releaseMs, float curve = 0.0f) noexcept;

    void noteOn() noexcept;
    void noteOff() noexcept;

    float advance() noexcept;

    Stage getStage() const noexcept { return stage; }
    float getLevel() const noexcept { return level; }

private:
    float advanceCurved() noexcept;

    double sampleRate = 48000.0;
    Stage stage = Stage::idle;
    float level = 0.0f;
    float sustain = 0.5f;
    float releaseFrom = 0.0f; // level at the note-off; the release takes its full time from there
    float attackStep = 0.0f;
    float decayStep = 0.0f;
    float sustainStep = 0.0f; // follows a moved Sustain control without a jump
    float releaseSamples = 1.0f;

    // The curved segments.
    double curveExponent = 0.0; // 0 = linear, the steps above
    double phase = 0.0; // 0 .. 1 in the current segment
    bool phaseKnown = false; // false: find it again from the level
    double attackPhaseStep = 1.0;
    double decayPhaseStep = 1.0;
    double releasePhaseStep = 1.0;
};

/** LFO, -1 .. +1.

    The phase is kept unwrapped, as a cycle number plus a fraction, so that
    the cycle count is known (Sample & Hold steps on it) and large song
    positions keep their precision. The shape is read at
    frac (phase + offset), with the offset smoothed. */
class Lfo
{
public:
    // Same order as params::lfoShapeChoices().
    enum Shape { sine,
        triangle,
        sawUp,
        sawDown,
        square,
        sampleAndHold,
        numShapes };

    /** Jumps in the output (Square, the saws, Sample & Hold, a shape change,
        a phase snap) are spread over this time, so they do not click. The
        continuous shapes are slower than this limit at every rate and pass
        unchanged. */
    static constexpr double jumpSeconds = 0.001;
    static constexpr double offsetSmoothingSeconds = 0.02;

    /** A step back across a cycle boundary smaller than this (in cycles) is
        taken as a host's rounding at a block start: Sample & Hold keeps its
        value, so the step is neither repeated nor skipped. */
    static constexpr double backwardTolerance = 0.01;

    void prepare (double sampleRate, juce::int64 seed) noexcept;

    /** Phase 0, the offset at its target, a fresh random sequence. */
    void reset() noexcept;

    void setRate (double hz) noexcept { increment = hz / sampleRate; }
    void setShape (int newShape) noexcept { shape = juce::jlimit (0, (int) numShapes - 1, newShape); }

    /** The phase offset in cycles, reached over 20 ms. */
    void setPhaseOffset (double cycles) noexcept { offset.setTargetValue (cycles); }

    /** Moves the running phase (without the offset) to `cycles`. */
    void setPhase (double cycles) noexcept;

    /** Phase 0 and a new Sample & Hold value, for a note restart. */
    void restart() noexcept;

    /** For a preset load: the offset jumps to its target, and the next
        advance() lands on the shape without the jump limit. The phase runs on. */
    void snapToTargets() noexcept;

    float advance() noexcept;

    /** The running phase in cycles, without the offset: where the next
        advance() reads. Loses precision for very large values; for tests. */
    double getPhase() const noexcept { return (double) cycle + fraction; }

    double getIncrement() const noexcept { return increment; }
    float getHeld() const noexcept { return held; }

    /** The shape at a phase of 0 .. 1, before the jump limit. `held` is the
        Sample & Hold value. */
    static float valueAt (int shape, double phase, float held) noexcept;

private:
    void draw() noexcept { held = random.nextFloat() * 2.0f - 1.0f; }

    double sampleRate = 48000.0;
    juce::int64 cycle = 0; // the running phase is cycle + fraction
    double fraction = 0.0; // 0 .. 1
    double increment = 0.0;
    juce::SmoothedValue<double> offset;
    int shape = sine;
    float held = 0.0f;
    juce::int64 heldCycle = 0; // floor (phase + offset) when `held` was drawn
    bool drawPending = false;
    bool jumpPending = false; // the next advance() skips the jump limit
    float output = 0.0f;
    float maxStep = 1.0f;
    juce::int64 seed = 1;
    juce::Random random;
};

class ModSources
{
public:
    static constexpr int numLfos = 2;
    static constexpr int numEnvelopes = 2;
    static constexpr double initialFrequencyHz = 220.0; // A3, until the first note arrives

    // Same order as params::lfoRestartChoices().
    enum Restart { song,
        everyNote,
        firstNote,
        numRestarts };

    struct LfoSettings
    {
        float rateHz = 1.0f;
        bool sync = false;
        int division = 4; // index into params::lfoDivisionChoices()
        int shape = Lfo::sine;
        float phaseDegrees = 0.0f;
        int restart = song;
    };

    struct EnvelopeSettings
    {
        float attackMs = 5.0f;
        float decayMs = 200.0f;
        float sustainPercent = 50.0f;
        float releaseMs = 300.0f;
        float curvePercent = 0.0f; // -100 .. +100
    };

    /** What the host reports at the first sample of a block. */
    struct Transport
    {
        bool playing = false;
        double bpm = 0.0; // 0 or less: the host gave no tempo
        std::optional<double> ppq; // song position in quarter notes
        std::optional<juce::int64> timeInSamples;
    };

    struct Settings
    {
        float glideMs = 20.0f;
        std::array<LfoSettings, numLfos> lfos;

        // The parameters' defaults: envelope 1 swells, envelope 2 plucks.
        std::array<EnvelopeSettings, numEnvelopes> envelopes { EnvelopeSettings { 5.0f, 200.0f, 50.0f, 300.0f, 0.0f },
            EnvelopeSettings { 1.0f, 300.0f, 0.0f, 300.0f, 0.0f } };
        Transport transport;
    };

    /** The sources for one sample. */
    struct Values
    {
        double periodSamples = 48000.0 / initialFrequencyHz; // of the tracked note, after glide
        std::array<float, numLfos> lfo {}; // -1 .. +1
        std::array<float, numEnvelopes> env {}; // 0 .. 1
    };

    void prepare (double sampleRate) noexcept;

    /** Releases all notes, restarts the LFOs and ends the glide. The tracked
        note itself is kept. */
    void reset() noexcept;

    /** For a preset load: the LFOs' phase offsets and shapes take effect at
        once. Notes, the envelope, the glide and the LFO phases run on. */
    void snapToTargets() noexcept;

    /** Once per block, before the first advance() of the block. Sets the
        rates and, with Restart at Song, ties the LFO phases to the transport
        (see architecture.md, "LFO phase and the transport"). */
    void setSettings (const Settings& settings) noexcept;

    /** Note on/off, All Notes Off and All Sound Off; everything else is
        ignored. Both envelopes share the trigger. */
    void handleMidi (const juce::uint8* data, int numBytes) noexcept;

    void noteOn (int note) noexcept;
    void noteOff (int note) noexcept;
    void allNotesOff() noexcept;

    Values advance() noexcept;

    /** The values of the last advance(). */
    const Values& getValues() const noexcept { return values; }

    const Envelope& getEnvelope (int n = 0) const noexcept { return envelopes[(size_t) n]; }
    const Lfo& getLfo (int n) const noexcept { return lfos[(size_t) n]; }
    const NoteStack& getNotes() const noexcept { return notes; }

    /** Counts every note-on, wrapping around; for the editor's note light. */
    juce::uint32 getNoteOnCount() const noexcept { return noteOnCount; }

    static double noteFrequencyHz (int note) noexcept;

    /** The length of an entry of params::lfoDivisionChoices() in quarter
        notes. A bar is always four quarter notes. */
    static double divisionQuarterNotes (int divisionIndex) noexcept;

    /** The rate an LFO runs at: from the tempo when synced and the host gives
        one, otherwise the Hz rate. */
    static double lfoRateHz (const LfoSettings& settings, double hostBpm) noexcept;

private:
    void trackTopNote() noexcept;
    void followTransport (const Settings& settings) noexcept;

    // How an LFO's phase was decided in the last block.
    enum class PhaseSource { free,
        seconds,
        quarterNotes };

    struct LfoTransportState
    {
        PhaseSource source = PhaseSource::free;
        bool sync = false;
    };

    double sampleRate = 48000.0;

    NoteStack notes;
    std::array<Envelope, numEnvelopes> envelopes;
    juce::uint32 noteOnCount = 0;
    std::array<Lfo, numLfos> lfos;

    // The period in seconds, so a new sample rate keeps the note.
    double periodTarget = 1.0 / initialFrequencyHz;
    double period = 1.0 / initialFrequencyHz;
    double glideCoefficient = 0.0; // one-pole; 0 = no glide

    std::array<int, numLfos> restartModes {};
    std::array<LfoTransportState, numLfos> lfoTransport {};

    // Jump detection, shared by both LFOs.
    bool wasPlaying = false;
    std::optional<juce::int64> lastTimeInSamples;
    juce::int64 samplesSinceSettings = 0;

    Values values;
};
