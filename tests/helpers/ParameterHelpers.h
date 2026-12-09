/*  Wave Rider — test helpers to set and read parameters by ID
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

/** Every parameter of the layout, and every parameter a preset holds (all
    but bypass). ParametersTests checks the layout against these. */
inline constexpr int numParameters = 125;
inline constexpr int numPresetParameters = numParameters - 1;

/** Anything with an `apvts` member: PluginProcessor or ParameterFixture. */
template <typename T>
concept HasApvts = requires (T& t) {
    { t.apvts } -> std::convertible_to<juce::AudioProcessorValueTreeState&>;
};

/** Sets a parameter in real units, as a host would, notifying listeners. */
inline void setParam (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, float value)
{
    auto* p = apvts.getParameter (paramId);
    REQUIRE (p != nullptr);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}

/** The raw value the audio thread reads: a choice as its index, a bool as 0 or 1. */
inline float getParam (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
{
    auto* value = apvts.getRawParameterValue (paramId);
    REQUIRE (value != nullptr);
    return value->load();
}

/** The value in real units, converted back from the normalised value the
    host sees. */
inline float realValue (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
{
    auto* p = apvts.getParameter (paramId);
    REQUIRE (p != nullptr);
    return p->convertFrom0to1 (p->getValue());
}

template <HasApvts T>
void setParam (T& owner, const juce::String& paramId, float value)
{
    setParam (owner.apvts, paramId, value);
}

template <HasApvts T>
float getParam (T& owner, const juce::String& paramId)
{
    return getParam (owner.apvts, paramId);
}

template <HasApvts T>
float realValue (T& owner, const juce::String& paramId)
{
    return realValue (owner.apvts, paramId);
}

/** The processor's saved state, as the host would store it. */
inline juce::MemoryBlock stateOf (juce::AudioProcessor& processor)
{
    juce::MemoryBlock data;
    processor.getStateInformation (data);
    return data;
}
