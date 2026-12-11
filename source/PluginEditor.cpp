/*  Wave Rider — the plugin editor window
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "PluginEditor.h"

#include "ui/EditorState.h"
#include "ui/WheelSteps.h"

PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      panel (p)
{
    // Temporary: the wheel steps are tuned in a host with a file.
    ui::wheel::loadStepsFile();

    // After adding the panel: a child added later does not hear of the change,
    // and its sliders would keep text boxes made by the default look.
    addAndMakeVisible (panel);
    setLookAndFeel (&lookAndFeel);

    // Some hosts (Bitwig on Linux) do not pass a window-edge resize on to the
    // plugin; the corner handle lets the plugin ask for a new size instead.
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (ui::MainPanel::width * minScale), juce::roundToInt (ui::MainPanel::height * minScale), juce::roundToInt (ui::MainPanel::width * maxScale), juce::roundToInt (ui::MainPanel::height * maxScale));
    getConstrainer()->setFixedAspectRatio ((double) ui::MainPanel::width / (double) ui::MainPanel::height);

    // The height follows from the width, so a size saved with another
    // layout keeps the current aspect ratio.
    auto editorState = ui::editorState::get (processorRef.apvts.state);
    const int savedWidth = editorState.getProperty (ui::editorState::width, ui::MainPanel::width);
    const auto width = juce::jlimit (getConstrainer()->getMinimumWidth(), getConstrainer()->getMaximumWidth(), savedWidth);
    const auto height = juce::roundToInt (width * (double) ui::MainPanel::height / (double) ui::MainPanel::width);

    setSize (width, height);
    restoringSize = false;

    processorRef.apvts.state.addListener (this);

    panel.showRoutingHintIfNeeded (ui::routingHint::createDefaultServices());
}

PluginEditor::~PluginEditor()
{
    processorRef.apvts.state.removeListener (this);
    cancelPendingUpdate();
    setLookAndFeel (nullptr);
}

void PluginEditor::paint (juce::Graphics& g)
{
    // Only seen in the rounding gap at the edges.
    g.fillAll (ui::colours::depthBottom);
}

void PluginEditor::resized()
{
    const auto scale = juce::jmin ((float) getWidth() / (float) ui::MainPanel::width, (float) getHeight() / (float) ui::MainPanel::height);
    panel.setTransform (juce::AffineTransform::scale (scale));
    panel.setTopLeftPosition (0, 0);

    if (!restoringSize)
    {
        auto editorState = ui::editorState::get (processorRef.apvts.state);
        editorState.setProperty (ui::editorState::width, getWidth(), nullptr);
        editorState.setProperty (ui::editorState::height, getHeight(), nullptr);
    }
}

void PluginEditor::valueTreeRedirected (juce::ValueTree&)
{
    triggerAsyncUpdate();
}

void PluginEditor::handleAsyncUpdate()
{
    panel.refreshFromState();
}
