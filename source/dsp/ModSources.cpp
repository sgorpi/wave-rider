/*  Wave Rider — modulation sources: MIDI note stack, envelope, LFOs
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ModSources.h"

#include <cmath>

//==============================================================================
void NoteStack::noteOn (int note) noexcept
{
    noteOff (note);

    if (size == capacity)
    {
        for (int i = 1; i < size; ++i)
            notes[(size_t) (i - 1)] = notes[(size_t) i];

        --size;
    }

    notes[(size_t) size++] = note;
}

bool NoteStack::noteOff (int note) noexcept
{
    for (int i = 0; i < size; ++i)
    {
        if (notes[(size_t) i] == note)
        {
            for (int j = i + 1; j < size; ++j)
                notes[(size_t) (j - 1)] = notes[(size_t) j];

            --size;
            return true;
        }
    }

    return false;
}

//==============================================================================
void Envelope::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    sustainStep = (float) (1.0 / (0.02 * sampleRate));
    reset();
}

void Envelope::reset() noexcept
{
    stage = Stage::idle;
    level = 0.0f;
}

void Envelope::setParameters (float attackMs, float decayMs, float sustainLevel, float releaseMs) noexcept
{
    const auto samplesFor = [this] (float ms) { return (float) juce::jmax (1.0, (double) ms * sampleRate / 1000.0); };

    sustain = juce::jlimit (0.0f, 1.0f, sustainLevel);
    attackStep = 1.0f / samplesFor (attackMs);
    decayStep = (1.0f - sustain) / samplesFor (decayMs);
    releaseSamples = samplesFor (releaseMs);
}

void Envelope::noteOn() noexcept
{
    stage = Stage::attack;
}

void Envelope::noteOff() noexcept
{
    if (stage == Stage::idle)
        return;

    releaseFrom = level;
    stage = level > 0.0f ? Stage::release : Stage::idle;
}

float Envelope::advance() noexcept
{
    switch (stage)
    {
        case Stage::idle:
            break;

        case Stage::attack:
            level += attackStep;

            if (level >= 1.0f)
            {
                level = 1.0f;
                stage = Stage::decay;
            }
            break;

        case Stage::decay:
            level -= decayStep;

            if (level <= sustain)
            {
                level = sustain;
                stage = Stage::sustain;
            }
            break;

        case Stage::sustain:
            if (level < sustain)
                level = juce::jmin (sustain, level + sustainStep);
            else if (level > sustain)
                level = juce::jmax (sustain, level - sustainStep);
            break;

        case Stage::release:
            level -= releaseFrom / releaseSamples;

            if (level <= 0.0f)
            {
                level = 0.0f;
                stage = Stage::idle;
            }
            break;
    }

    return level;
}

//==============================================================================
void Lfo::prepare (double newSampleRate, juce::int64 newSeed) noexcept
{
    sampleRate = newSampleRate;
    seed = newSeed;
    maxStep = (float) (2.0 / (jumpSeconds * sampleRate));
    offset.reset (sampleRate, offsetSmoothingSeconds);
    reset();
}

void Lfo::reset() noexcept
{
    cycle = 0;
    fraction = 0.0;
    offset.setCurrentAndTargetValue (offset.getTargetValue());

    random.setSeed (seed);
    draw();
    drawPending = false;

    const auto p = offset.getCurrentValue();
    const auto whole = std::floor (p);
    heldCycle = (juce::int64) whole;
    output = valueAt (shape, p - whole, held);
}

void Lfo::setPhase (double cycles) noexcept
{
    // floor rounds towards -inf, so a negative song position (pre-roll)
    // keeps a fraction of 0 .. 1.
    const auto whole = std::floor (cycles);
    cycle = (juce::int64) whole;
    fraction = cycles - whole;

    if (fraction >= 1.0) // rounding of a tiny negative value
    {
        fraction = 0.0;
        ++cycle;
    }
}

void Lfo::restart() noexcept
{
    cycle = 0;
    fraction = 0.0;
    drawPending = true;
}

void Lfo::snapToTargets() noexcept
{
    offset.setCurrentAndTargetValue (offset.getTargetValue());
    jumpPending = true;
}

float Lfo::valueAt (int shape, double phase, float held) noexcept
{
    const auto p = (float) phase;

    switch (shape)
    {
        case sine:
            return std::sin (juce::MathConstants<float>::twoPi * p);
        case triangle:
            return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case sawUp:
            return 2.0f * p - 1.0f;
        case sawDown:
            return 1.0f - 2.0f * p;
        case square:
            return p < 0.5f ? 1.0f : -1.0f;
        case sampleAndHold:
            return held;
        default:
            return 0.0f;
    }
}

float Lfo::advance() noexcept
{
    const auto p = fraction + offset.getNextValue();
    const auto whole = std::floor (p);
    const auto at = p - whole;
    const auto current = cycle + (juce::int64) whole;

    if (drawPending || current != heldCycle)
    {
        // A small step back across the boundary keeps the value it already
        // has; it is drawn again only once the phase moves further back.
        const auto smallStepBack = ! drawPending && current == heldCycle - 1 && 1.0 - at < backwardTolerance;

        if (! smallStepBack)
        {
            draw();
            heldCycle = current;
            drawPending = false;
        }
    }

    const auto target = juce::jlimit (-1.0f, 1.0f, valueAt (shape, at, held));
    const auto step = target - output;
    output = jumpPending || std::abs (step) <= maxStep ? target : output + (step > 0.0f ? maxStep : -maxStep);
    jumpPending = false;

    fraction += increment;

    if (fraction >= 1.0)
    {
        const auto wrapped = std::floor (fraction);
        cycle += (juce::int64) wrapped;
        fraction -= wrapped;
    }

    return output;
}

//==============================================================================
void ModSources::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    envelope.prepare (sampleRate);

    for (size_t n = 0; n < lfos.size(); ++n)
        lfos[n].prepare (sampleRate, (juce::int64) (0x5eed + n));

    reset();
}

void ModSources::reset() noexcept
{
    notes.clear();
    envelope.reset();

    for (auto& lfo : lfos)
        lfo.reset();

    // The next block that plays counts as a transport start.
    lfoTransport = {};
    wasPlaying = false;
    lastTimeInSamples.reset();
    samplesSinceSettings = 0;

    period = periodTarget;

    values = {};
    values.periodSamples = period * sampleRate;
}

void ModSources::snapToTargets() noexcept
{
    for (auto& lfo : lfos)
        lfo.snapToTargets();
}

void ModSources::setSettings (const Settings& s) noexcept
{
    glideCoefficient = s.glideMs > 0.0f ? std::exp (-1000.0 / ((double) s.glideMs * sampleRate)) : 0.0;

    envelope.setParameters (s.attackMs, s.decayMs, s.sustainPercent / 100.0f, s.releaseMs);

    for (size_t n = 0; n < lfos.size(); ++n)
    {
        const auto& lfo = s.lfos[n];
        lfos[n].setRate (lfoRateHz (lfo, s.transport.bpm));
        lfos[n].setShape (lfo.shape);
        lfos[n].setPhaseOffset (juce::jlimit (0.0, 1.0, (double) lfo.phaseDegrees / 360.0));
        restartModes[n] = juce::jlimit (0, (int) numRestarts - 1, lfo.restart);
    }

    followTransport (s);
}

void ModSources::followTransport (const Settings& s) noexcept
{
    const auto& t = s.transport;

    // A host that rounds its sample position may be off by one.
    constexpr juce::int64 jumpToleranceSamples = 1;

    const auto jumped = t.playing && t.timeInSamples.has_value()
                        && (! wasPlaying || ! lastTimeInSamples.has_value()
                            || std::abs (*t.timeInSamples - (*lastTimeInSamples + samplesSinceSettings)) > jumpToleranceSamples);

    for (size_t n = 0; n < lfos.size(); ++n)
    {
        const auto& settings = s.lfos[n];
        auto& state = lfoTransport[n];
        auto source = PhaseSource::free;

        if (restartModes[n] == song && t.playing)
        {
            if (settings.sync && t.bpm > 0.0 && t.ppq.has_value())
                source = PhaseSource::quarterNotes;
            else if (t.timeInSamples.has_value())
                source = PhaseSource::seconds;
        }

        if (source == PhaseSource::quarterNotes)
        {
            // Every block: the host's position already includes any tempo
            // changes, and a Division change jumps through the slew limit.
            lfos[n].setPhase (*t.ppq / divisionQuarterNotes (settings.division));
        }
        else if (source == PhaseSource::seconds && (jumped || state.source != source || state.sync != settings.sync))
        {
            // Only on a resync event; re-locking every block would make a
            // moved Rate knob scrub the phase.
            const auto seconds = (double) *t.timeInSamples / sampleRate;
            lfos[n].setPhase (seconds * lfoRateHz (settings, t.bpm));
        }

        state.source = source;
        state.sync = settings.sync;
    }

    wasPlaying = t.playing;
    lastTimeInSamples = t.playing ? t.timeInSamples : std::nullopt;
    samplesSinceSettings = 0;
}

void ModSources::handleMidi (const juce::uint8* data, int numBytes) noexcept
{
    if (data == nullptr || numBytes < 3)
        return;

    const auto status = data[0] & 0xf0;
    const auto first = (int) (data[1] & 0x7f);
    const auto second = (int) (data[2] & 0x7f);

    if (status == 0x90 && second > 0)
        noteOn (first);
    else if (status == 0x80 || status == 0x90)
        noteOff (first);
    else if (status == 0xb0 && (first == 120 || first == 123)) // All Sound Off, All Notes Off
        allNotesOff();
}

void ModSources::noteOn (int note) noexcept
{
    const auto first = notes.isEmpty();

    notes.noteOn (note);
    trackTopNote();
    envelope.noteOn();

    for (size_t n = 0; n < lfos.size(); ++n)
        if (restartModes[n] == everyNote || (restartModes[n] == firstNote && first))
            lfos[n].restart();
}

void ModSources::noteOff (int note) noexcept
{
    if (! notes.noteOff (note))
        return;

    if (notes.isEmpty())
        envelope.noteOff();
    else
        trackTopNote();
}

void ModSources::allNotesOff() noexcept
{
    notes.clear();
    envelope.noteOff();
}

void ModSources::trackTopNote() noexcept
{
    periodTarget = 1.0 / noteFrequencyHz (notes.top());
}

ModSources::Values ModSources::advance() noexcept
{
    ++samplesSinceSettings;
    period = periodTarget + glideCoefficient * (period - periodTarget);

    values.periodSamples = period * sampleRate;
    values.env = envelope.advance();

    for (size_t n = 0; n < lfos.size(); ++n)
        values.lfo[n] = lfos[n].advance();

    return values;
}

double ModSources::noteFrequencyHz (int note) noexcept
{
    return 440.0 * std::pow (2.0, (double) (note - 69) / 12.0);
}

double ModSources::divisionQuarterNotes (int divisionIndex) noexcept
{
    // Same order as params::lfoDivisionChoices().
    static constexpr std::array<double, 16> quarterNotes {
        16.0, 8.0, 4.0, // 4 bars, 2 bars, 1 bar
        3.0, 2.0, 1.5, 4.0 / 3.0, 1.0, // 1/2 dotted, 1/2, 1/4 dotted, 1/2 triplet, 1/4
        0.75, 2.0 / 3.0, 0.5, 0.375, // 1/8 dotted, 1/4 triplet, 1/8, 1/16 dotted
        1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 // 1/8 triplet, 1/16, 1/16 triplet, 1/32
    };

    return quarterNotes[(size_t) juce::jlimit (0, (int) quarterNotes.size() - 1, divisionIndex)];
}

double ModSources::lfoRateHz (const LfoSettings& settings, double hostBpm) noexcept
{
    if (settings.sync && hostBpm > 0.0)
        return hostBpm / (60.0 * divisionQuarterNotes (settings.division));

    return (double) settings.rateHz;
}
