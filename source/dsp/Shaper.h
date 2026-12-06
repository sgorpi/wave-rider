/*  Wave Rider — the shapers: drive, grit, tanh and level compensation
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <limits>

/*  The grit functions: the second kind of distortion in front of a shaper's
    tanh curve. Each takes the driven signal and an amount of 0 .. 1, and at
    amount 0 returns its input unchanged.

    The mappings from amount to offset, threshold and step size are the ones
    in docs/parameters.md, "Global: tone and output".

    Foldback is the exception to "the driven signal": the shaper folds the
    driven signal at the threshold times the drive, which is the same as
    folding the input before the drive. So drive does not add folds.
*/
namespace grit
{
    /** Bias: the DC offset added in front of the curve, 0 .. 1.0. */
    float biasOffset (float amount) noexcept;

    /** Bias: how far Bias bends the shaper's curve towards a full tanh on
        its own, 0 .. 1 (sqrt of the amount), so it is heard without drive. */
    float biasCurve (float amount) noexcept;

    /** Foldback: the fold ratio at full amount, full scale over the threshold. */
    inline constexpr float foldbackMaxRatio = 8.0f;

    /** Foldback: the amount over which the threshold comes in from infinity. */
    inline constexpr float foldbackOnsetAmount = 0.01f;

    /** Foldback: how far a full-scale input is folded, as full scale over the
        threshold. 0 at amount 0 (no folding), about 1 from 3 %, then rising
        evenly to foldbackMaxRatio at full amount. */
    float foldbackRatio (float amount) noexcept;

    /** Foldback: the level the signal is reflected at, relative to full scale
        before the drive: 1 / foldbackRatio. Infinite at amount 0. */
    float foldbackThreshold (float amount) noexcept;

    /** Bit Crush: the bit depth, 16 at amount 0 .. 2 at full amount; the
        step size is 2 / 2^bits, so full scale ±1 spans 2^bits steps. */
    float crushBits (float amount) noexcept;
    float crushStep (float amount) noexcept;

    float bias (float x, float amount) noexcept;
    float foldback (float x, float amount) noexcept;
    float bitCrush (float x, float amount) noexcept;

    /** Reflects x back between -threshold and +threshold, in closed form. */
    float fold (float x, float threshold) noexcept;

    using Function = float (*) (float x, float amount);

    /** Indexed by the grit type choice; same order as params::gritTypeChoices().
        A new type is one more function, appended here and to the choice list. */
    inline constexpr std::array<Function, 3> functions { bias, foldback, bitCrush };

    enum Type
    {
        biasType = 0,
        foldbackType,
        bitCrushType
    };

    inline constexpr int numTypes = (int) functions.size();
}

/*  One shaper: drive gain -> grit -> tanh -> level compensation.

    For a drive gain g the curve is tanh (s v) / s with s = (g - 1) / g, so
    at 0 dB it is a straight line and the shaper is exactly transparent, and
    at high drive it approaches tanh (v). The output is divided by the
    curve's value at the grit stage's peak (g for a full-scale input, or the
    foldback threshold when that is lower), so a full-scale input leaves at
    full scale at every drive; quieter signals are raised by up to the drive.

    Bias brings a curve of its own: its softness is s + (1 - s) x
    biasCurve (amount), so it distorts even at 0 dB drive. The curve's
    output for silence is subtracted, so a bias offset does not move the
    output. What Bias adds on top of the plain curve passes a ~10 Hz DC
    blocker, which removes the DC that the asymmetric curve makes from the
    signal and leaves the plain curve untouched.

    A type change runs the old and new type side by side for 10 ms and
    crossfades. A change during a crossfade waits for it to end.

    Foldback folds the driven signal at the threshold times the drive, so
    the number of folds depends on the amount only; drive saturates the
    folded signal.

    The controls are shared by all channels: advance() once per sample,
    then process() once per channel.
*/
class Shaper
{
public:
    static constexpr double smoothingSeconds = 0.02;
    static constexpr double typeFadeSeconds = 0.01;
    static constexpr double dcBlockerHz = 10.0;
    static constexpr int maxChannels = 2;

    /** The controls for one sample. */
    struct Frame
    {
        float drive = 1.0f; // gain in front of the grit stage
        float softness = 0.0f; // s of the curve; 0 = straight line
        float amount = 0.0f; // grit, 0 .. 1
        float foldThreshold = std::numeric_limits<float>::infinity(); // Foldback, on the driven signal
        std::array<int, 2> types { 0, 0 }; // from, to
        float typeMix = 1.0f; // 0 = from only, 1 = to only
        std::array<float, 2> silence { 0.0f, 0.0f }; // the curve's output for silence, per type
        std::array<float, 2> makeup { 1.0f, 1.0f }; // level compensation, per type

        // Bias's own curve: softness, output for silence, level compensation.
        float biasSoftness = 0.0f;
        float biasSilence = 0.0f;
        float biasMakeup = 1.0f;
    };

    void prepare (double sampleRate);

    void setTargets (float driveDb, int type, float gritPercent) noexcept;

    /** Jumps to the targets and clears the DC blockers. */
    void snapToTargets() noexcept;

    /** Clears the DC blockers. */
    void reset() noexcept;

    /** Advances the smoothers and the type crossfade by one sample. */
    Frame advance() noexcept;

    /** Shapes one sample of one channel. The input must be finite. */
    float process (float x, const Frame& frame, int channel) noexcept;

    /** The curve, tanh (s v) / s, or v for s = 0. */
    static float curve (float v, float softness) noexcept
    {
        return softness > 0.0f ? std::tanh (softness * v) / softness : v;
    }

private:
    float processType (int type, int index, float x, const Frame& frame, int channel) noexcept;

    juce::SmoothedValue<float> drive; // linear gain
    juce::SmoothedValue<float> amount; // 0 .. 1

    int typeTarget = 0;
    int typeFrom = 0;
    int typeTo = 0;
    int typeFadeSamples = 1;
    int typeFadeRemaining = 0;

    // One-pole high-pass on what Bias adds to the plain curve.
    struct DcBlocker
    {
        float lastIn = 0.0f;
        float lastOut = 0.0f;
    };

    std::array<DcBlocker, maxChannels> blockers;
    float blockerPole = 0.9987f;
};
