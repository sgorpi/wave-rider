/*  Wave Rider — the .wrpreset file format
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

/*  The .wrpreset format: docs/presets.md, "File format" and "Loading rules".

    Everything here except readFile and writeFile is a pure function with no
    file system access, so it is easy to test.
*/
namespace presets
{
    inline const juce::String rootTag { "WaveRiderPreset" };
    inline const juce::String fileExtension { ".wrpreset" };

    /** The version of the file format that this code writes. */
    inline constexpr int presetVersion = 1;

    struct Metadata
    {
        juce::String name;
        juce::String author;
        juce::String comment;
        juce::String pluginVersion; // VERSION from CMake
        int presetVersion = presets::presetVersion;
        int stateVersion = 1; // PluginProcessor::stateVersion
    };

    /** The parameters a preset holds: every parameter except `bypass`, in the
        order of createParameterLayout(). The pointers belong to the processor. */
    using ParameterList = std::vector<juce::RangedAudioParameter*>;
    ParameterList presetParameters (const juce::AudioProcessor& processor);

    bool isPresetParameter (const juce::String& paramId);

    /** A parameter's value in real units, as getRawParameterValue gives it:
        a choice as its index, a bool as 0 or 1. */
    float realValue (const juce::RangedAudioParameter& parameter);
    float defaultRealValue (const juce::RangedAudioParameter& parameter);

    struct Preset
    {
        Metadata metadata;
        std::vector<float> values; // real units, one per entry of the ParameterList
    };

    /** The parameters' current values with the given metadata. */
    Preset capture (const ParameterList& parameters, const Metadata& metadata);

    /** A `WaveRiderPreset` element with one `<p>` per parameter, in list order. */
    std::unique_ptr<juce::XmlElement> toXml (const Preset& preset, const ParameterList& parameters);

    bool isPreset (const juce::XmlElement& xml);

    /** The attributes of a preset element, or nothing if it is not one. */
    std::optional<Metadata> readMetadata (const juce::XmlElement& xml);

    /** A full set of values from a preset element, or nothing if it is not
        one. Missing IDs get their default, unknown IDs and `bypass` are
        ignored, values are clamped to the range (choices, ints and bools
        also rounded), and anything that is not a finite number gets the
        default. */
    std::optional<Preset> parse (const juce::XmlElement& xml, const ParameterList& parameters);

    /** A float as the shortest text that reads back as the same float, in
        the C locale whatever the host's locale. Fixed notation where that
        stays short: "20000", "0.15", "-3". */
    juce::String formatValue (float value);

    /** The shortest text whose normalised value is within one float step
        of `value`'s. The range mapping works in floats and is not exact
        anyway: a log-skewed default of 2 is held as 1.9999999. This writes
        "2". See docs/architecture.md, "Presets", "Value precision". */
    juce::String formatValue (const juce::RangedAudioParameter& parameter, float value);

    /** Reads a value written by formatValue (or by hand). Nothing if the text
        is not a finite decimal number. */
    std::optional<float> parseValue (const juce::String& text);

    std::unique_ptr<juce::XmlElement> readFile (const juce::File& file);
    bool writeFile (const juce::File& file, const juce::XmlElement& xml);

    /** The preset as the text of a .wrpreset file. */
    juce::String toText (const juce::XmlElement& xml);
}
