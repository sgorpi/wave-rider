/*  Wave Rider — Peak comp: a bell cut at the fit's resonance peak
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "FitPair.h"
#include "PolyFit.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>

/*  A bell cut on the sum of the slots, at the peak of the fit's response.

    A slot at a position at or beyond the newest sample is a band-pass-like
    boost. Its peak is at f = c (d) / W, which depends only on the degree d
    and the window W, so all slots share it. The bell sits there, and its
    cut in dB is by how much the peak goes down.

    The bell is the symmetric (RBJ) peaking shape, built as a TPT
    state-variable filter: H (s) = (s² + s A / Q + 1) / (s² + s / (A Q) + 1),
    A = 10^(cut / 40). It stays stable while the frequency moves, and at a
    cut of 0 dB the output is the input, bit for bit.

    The peak is steeper than a second-order bell, so Q is not the peak's own
    Q but the one that lowers the peak by the full cut: at -6 dB by 6.0 dB,
    at -12 dB by 11.6 .. 12.0 dB, at any position from half a window beyond
    the newest sample outwards. A moving average (degree 0) has no peak, so
    there the cut is 0.

    The frequency follows the fit: during a window crossfade it glides in log
    frequency between the old and the new window, during a degree crossfade
    between the two degrees. It is updated every updateInterval samples and
    is limited to maxFrequency.

    The controls are shared by all channels: advance() once per sample,
    then process() once per channel.

    See docs/architecture.md, "Peak comp".
*/
class PeakComp
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double smoothingSeconds = 0.02;
    static constexpr int updateInterval = 32; // samples
    static constexpr double maxFrequency = 0.45; // of the sample rate

    /** The bell for one degree. */
    struct Shape
    {
        double cyclesPerWindow; // c (d): the peak frequency times the window, f W
        double q; // of the bell, not of the peak
        double depth; // 1, or 0 where the fit has no peak
    };

    /** Indexed by degree. c (d) is measured on the fit's taps at a position
        of one window (tests/PeakCompTests.cpp checks it against PolyFit).
        Degree 0 copies degree 1, so a crossfade from 0 does not move the
        frequency. */
    static constexpr std::array<Shape, PolyFit::maxDegree + 1> shapes { {
        { 0.655, 0.33, 0.0 },
        { 0.655, 0.33, 1.0 },
        { 1.065, 0.59, 1.0 },
        { 1.442, 0.74, 1.0 },
        { 1.805, 0.78, 1.0 },
        { 2.159, 0.83, 1.0 },
        { 2.509, 0.86, 1.0 },
        { 2.854, 0.88, 1.0 },
        { 3.197, 0.90, 1.0 },
    } };

    void prepare (double sampleRate);

    /** The cut in dB, 0 or below. */
    void setTarget (float cutDb) noexcept;

    /** Jumps to the target and clears the filter. The next advance() sets
        the frequency from the fit. */
    void snapToTarget() noexcept;

    /** Advances the cut by one sample and, every updateInterval samples,
        moves the bell to the fit's peak. During a degree crossfade
        (degreeMix 0 = degreeFrom, 1 = degreeTo) the two degrees are mixed. */
    void advance (const FitPair& fit, int degreeFrom, int degreeTo, double degreeMix) noexcept;

    float process (float x, int channel) noexcept
    {
        auto& s = state[(size_t) channel];

        // The filter always runs, so that its state is valid when the cut
        // fades in.
        const double v = x;
        const double highpass = (v - (g + k) * s[0] - s[1]) * h;
        const double bandpass = g * highpass + s[0];
        s[0] = bandpass + g * highpass;
        const double lowpass = g * bandpass + s[1];
        s[1] = lowpass + g * bandpass;

        return active ? (float) (v + m1 * bandpass) : x;
    }

    /** The current bell, for tests: frequency in cycles per sample, Q, and
        the cut in dB after the degree's depth. */
    double getFrequency() const noexcept { return frequency; }
    double getQ() const noexcept { return q; }
    double getCutDb() const noexcept { return currentDb; }

private:
    void updateCoefficients() noexcept;

    juce::SmoothedValue<float> cutDb;
    int countdown = 0;

    double frequency = 0.01; // cycles per sample
    double q = 1.0;
    double currentDb = 0.0;
    bool active = false;

    // TPT state-variable filter: g = tan (pi f), damping k, h = 1 / (1 + g (g + k)).
    double g = 0.0;
    double k = 1.0;
    double h = 1.0;
    double m1 = 0.0; // gain of the band-pass output in the bell

    std::array<std::array<double, 2>, maxChannels> state {};
};
