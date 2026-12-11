/*  Wave Rider — test helper that counts the host's gestures for a parameter
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <PluginProcessor.h>

/** Counts the host's gestures and changes for one parameter. */
struct Recorder : juce::AudioProcessorListener
{
    explicit Recorder (int index) : parameterIndex (index) {}

    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float) override { changes += i == parameterIndex ? 1 : 0; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int i) override { begins += i == parameterIndex ? 1 : 0; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int i) override { ends += i == parameterIndex ? 1 : 0; }

    int parameterIndex;
    int changes = 0, begins = 0, ends = 0;
};

struct RecordGestures
{
    RecordGestures (PluginProcessor& p, const juce::String& paramId)
        : plugin (p), recorder (p.apvts.getParameter (paramId)->getParameterIndex())
    {
        plugin.addListener (&recorder);
    }

    ~RecordGestures() { plugin.removeListener (&recorder); }

    PluginProcessor& plugin;
    Recorder recorder;
};
