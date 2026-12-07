/*  Wave Rider — the plugin editor window
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "PluginProcessor.h"
#include "ui/MainPanel.h"
#include "ui/OceanLookAndFeel.h"

/*  The editor: MainPanel at its fixed layout size, scaled to the window.

    Resizing keeps the aspect ratio. The size is saved in the plugin state,
    as are the scope settings and the Randomiser settings; all of them are
    read again when the host loads a state while the editor is open.
*/
class PluginEditor : public juce::AudioProcessorEditor,
                     private juce::ValueTree::Listener,
                     private juce::AsyncUpdater
{
public:
    static constexpr double minScale = 0.75;
    static constexpr double maxScale = 2.0;

    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    ui::MainPanel& getPanel() noexcept { return panel; }

private:
    // The host may load a state on any thread; the refresh follows on the message thread.
    void valueTreeRedirected (juce::ValueTree&) override;
    void handleAsyncUpdate() override;

    PluginProcessor& processorRef;
    ui::OceanLookAndFeel lookAndFeel; // before every component that uses it
    ui::MainPanel panel;
    juce::TooltipWindow tooltips { this, 700 };
    bool restoringSize = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
