/*  Wave Rider — a processor that holds only the parameters, for tests
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <Parameters.h>
#include <presets/PresetFile.h>

#include <juce_audio_processors/juce_audio_processors.h>

/*  The plugin's parameter layout on a processor that does nothing else: no
    DSP, no presets, no timers. For tests of code that only needs the APVTS
    or the preset parameter list, and processes no audio.
*/
class ParameterFixture : public juce::AudioProcessor
{
  public:
    ParameterFixture()
        : apvts (*this, nullptr, "WaveRiderState", params::createParameterLayout()),
          presetParameters (presets::presetParameters (*this))
    {
    }

    /** Every parameter except bypass, in layout order: what a preset holds. */
    const presets::ParameterList& getPresetParameters() const noexcept { return presetParameters; }

    juce::AudioProcessorValueTreeState apvts;

    const juce::String getName() const override { return "ParameterFixture"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using juce::AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override
    {
        if (const auto xml = apvts.copyState().createXml())
            copyXmlToBinary (*xml, destData);
    }

    void setStateInformation (const void* data, int sizeInBytes) override
    {
        if (const auto xml = getXmlFromBinary (data, sizeInBytes))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }

  private:
    presets::ParameterList presetParameters;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterFixture)
};
