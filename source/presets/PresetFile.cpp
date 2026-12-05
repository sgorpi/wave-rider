/*  Wave Rider — the .wrpreset file format
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PresetFile.h"

#include "../Parameters.h"
#include "../StateMigration.h"

#include <cmath>
#include <locale>
#include <set>
#include <sstream>

namespace presets
{
    namespace
    {
        const juce::Identifier presetVersionAttr { "presetVersion" };
        const juce::Identifier stateVersionAttr { "stateVersion" };
        const juce::Identifier pluginVersionAttr { "pluginVersion" };
        const juce::Identifier nameAttr { "name" };
        const juce::Identifier authorAttr { "author" };
        const juce::Identifier commentAttr { "comment" };
        const juce::String valueTag { "p" };
        const juce::Identifier idAttr { "id" };
        const juce::Identifier valueAttr { "v" };

        bool isContinuous (const juce::RangedAudioParameter& parameter)
        {
            return dynamic_cast<const juce::AudioParameterFloat*> (&parameter) != nullptr;
        }

        /** Digits, an optional fraction and an optional exponent, with an
            optional sign. No "nan", "inf", hex or trailing text. */
        bool isDecimalNumber (juce::String::CharPointerType p)
        {
            auto isDigit = [] (juce::juce_wchar c) { return c >= '0' && c <= '9'; };

            if (*p == '+' || *p == '-')
                ++p;

            int mantissaDigits = 0;

            while (isDigit (*p))
            {
                ++p;
                ++mantissaDigits;
            }

            if (*p == '.')
            {
                ++p;

                while (isDigit (*p))
                {
                    ++p;
                    ++mantissaDigits;
                }
            }

            if (mantissaDigits == 0)
                return false;

            if (*p == 'e' || *p == 'E')
            {
                ++p;

                if (*p == '+' || *p == '-')
                    ++p;

                if (! isDigit (*p))
                    return false;

                while (isDigit (*p))
                    ++p;
            }

            return p.isEmpty();
        }

        std::optional<double> parseDouble (const juce::String& text);

        /** `value` rounded to `digits` significant digits, in fixed notation
            where that stays short, without trailing zeros. C locale. */
        juce::String withSignificantDigits (float value, int digits)
        {
            const auto magnitude = std::abs ((double) value);
            std::ostringstream stream;
            stream.imbue (std::locale::classic());

            if (magnitude >= 1.0e-4 && magnitude < 1.0e15)
            {
                const auto digitsBeforePoint = (int) std::floor (std::log10 (magnitude)) + 1;
                stream << std::fixed;
                stream.precision (juce::jmax (0, digits - digitsBeforePoint));
            }
            else
            {
                stream.precision (digits);
            }

            stream << (double) value;
            juce::String text (stream.str());

            if (text.containsChar ('.') && ! text.containsChar ('e'))
                text = text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");

            return text == "-0" ? juce::String ("0") : text;
        }

        /** The shortest text whose value is accepted. Nine significant
            digits always read back as the same float. */
        template <typename Accept>
        juce::String shortestText (float value, Accept&& accept)
        {
            jassert (std::isfinite (value)); // the caller should not write one

            if (! std::isfinite (value) || juce::exactlyEqual (value, 0.0f))
                return "0"; // also for -0

            for (int digits = 1; digits <= 9; ++digits)
            {
                const auto text = withSignificantDigits (value, digits);

                if (const auto parsed = parseDouble (text); parsed && accept ((float) *parsed))
                    return text;
            }

            return withSignificantDigits (value, 9);
        }

        std::optional<double> parseDouble (const juce::String& text)
        {
            const auto trimmed = text.trim();

            if (! isDecimalNumber (trimmed.getCharPointer()))
                return std::nullopt;

            // JUCE reads with strtod in the C locale, so a host that sets a
            // locale with a decimal comma does not change the result.
            const auto value = trimmed.getDoubleValue();

            if (! std::isfinite (value))
                return std::nullopt;

            return value;
        }
    }

    ParameterList presetParameters (const juce::AudioProcessor& processor)
    {
        ParameterList list;

        for (auto* parameter : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                if (isPresetParameter (ranged->paramID))
                    list.push_back (ranged);

        return list;
    }

    bool isPresetParameter (const juce::String& paramId)
    {
        return paramId != params::id::bypass;
    }

    float realValue (const juce::RangedAudioParameter& parameter)
    {
        // The same conversion as the APVTS uses for getRawParameterValue, so
        // a preset holds what the audio thread sees. (AudioParameterFloat::get()
        // can differ from it in the last bit.) Choices, ints and bools come
        // out as whole numbers, because their ranges snap to interval 1.
        return parameter.convertFrom0to1 (parameter.getValue());
    }

    float defaultRealValue (const juce::RangedAudioParameter& parameter)
    {
        return parameter.convertFrom0to1 (parameter.getDefaultValue());
    }

    Preset capture (const ParameterList& parameters, const Metadata& metadata)
    {
        Preset preset;
        preset.metadata = metadata;
        preset.values.reserve (parameters.size());

        for (auto* parameter : parameters)
            preset.values.push_back (realValue (*parameter));

        return preset;
    }

    std::unique_ptr<juce::XmlElement> toXml (const Preset& preset, const ParameterList& parameters)
    {
        jassert (preset.values.size() == parameters.size());

        auto xml = std::make_unique<juce::XmlElement> (rootTag);
        const auto& m = preset.metadata;
        xml->setAttribute (presetVersionAttr, m.presetVersion);
        xml->setAttribute (stateVersionAttr, m.stateVersion);
        xml->setAttribute (pluginVersionAttr, m.pluginVersion);
        xml->setAttribute (nameAttr, m.name);
        xml->setAttribute (authorAttr, m.author);
        xml->setAttribute (commentAttr, m.comment);

        for (size_t i = 0; i < parameters.size() && i < preset.values.size(); ++i)
        {
            auto* p = xml->createNewChildElement (valueTag);
            p->setAttribute (idAttr, parameters[i]->paramID);
            p->setAttribute (valueAttr, formatValue (*parameters[i], preset.values[i]));
        }

        return xml;
    }

    bool isPreset (const juce::XmlElement& xml)
    {
        return xml.hasTagName (rootTag);
    }

    std::optional<Metadata> readMetadata (const juce::XmlElement& xml)
    {
        if (! isPreset (xml))
            return std::nullopt;

        Metadata m;
        m.name = xml.getStringAttribute (nameAttr);
        m.author = xml.getStringAttribute (authorAttr);
        m.comment = xml.getStringAttribute (commentAttr);
        m.pluginVersion = xml.getStringAttribute (pluginVersionAttr);
        m.presetVersion = xml.getIntAttribute (presetVersionAttr, 1);
        m.stateVersion = xml.getIntAttribute (stateVersionAttr, 1);
        return m;
    }

    std::optional<Preset> parse (const juce::XmlElement& xml, const ParameterList& parameters)
    {
        auto metadata = readMetadata (xml);

        if (! metadata)
            return std::nullopt;

        // The first entry of an ID counts; later duplicates are ignored.
        // Text that is not a number is left out, so it gets the default.
        std::set<juce::String> seen;
        stateMigration::Values stored;

        for (auto* p : xml.getChildWithTagNameIterator (valueTag))
        {
            const auto paramId = p->getStringAttribute (idAttr);

            if (! seen.insert (paramId).second)
                continue;

            if (auto parsed = parseDouble (p->getStringAttribute (valueAttr)))
                stored.emplace (paramId, *parsed);
        }

        stateMigration::migrate (stored, metadata->stateVersion);

        Preset preset;
        preset.metadata = *metadata;
        preset.values.reserve (parameters.size());

        for (auto* parameter : parameters)
        {
            auto value = defaultRealValue (*parameter);
            const auto found = stored.find (parameter->paramID);

            if (found != stored.end())
            {
                const auto& range = parameter->getNormalisableRange();
                auto v = juce::jlimit ((double) range.start, (double) range.end, found->second);

                if (! isContinuous (*parameter))
                    v = juce::jlimit ((double) range.start, (double) range.end, std::round (v));

                value = (float) v;
            }

            preset.values.push_back (value);
        }

        return preset;
    }

    juce::String formatValue (float value)
    {
        return shortestText (value, [value] (float candidate) { return juce::exactlyEqual (candidate, value); });
    }

    juce::String formatValue (const juce::RangedAudioParameter& parameter, float value)
    {
        // The parameter's resolution is that of its normalised value, so the
        // shortest text within one float step of it there is as good as any.
        const auto normalised = parameter.convertTo0to1 (value);
        const auto step = juce::jmax (std::nextafter (normalised, 2.0f) - normalised,
            normalised - std::nextafter (normalised, -1.0f));

        // Nine digits give `value` itself, so this always ends.
        return shortestText (value, [&] (float candidate) {
            return juce::exactlyEqual (candidate, value)
                   || std::abs (parameter.convertTo0to1 (candidate) - normalised) <= step;
        });
    }

    std::optional<float> parseValue (const juce::String& text)
    {
        if (auto parsed = parseDouble (text))
            if (std::isfinite ((float) *parsed))
                return (float) *parsed;

        return std::nullopt;
    }

    std::unique_ptr<juce::XmlElement> readFile (const juce::File& file)
    {
        if (! file.existsAsFile())
            return nullptr;

        return juce::parseXML (file);
    }

    bool writeFile (const juce::File& file, const juce::XmlElement& xml)
    {
        // XmlElement::writeTo writes a temporary file and then moves it over
        // the target, so a failed write leaves the old file intact.
        return xml.writeTo (file);
    }

    juce::String toText (const juce::XmlElement& xml)
    {
        return xml.toString();
    }
}
