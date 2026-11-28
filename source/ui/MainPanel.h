/*  Wave Rider — the editor's main panel and layout
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "RandomSection.h"
#include "Sections.h"
#include "SlotStrip.h"

class PluginProcessor;

namespace ui
{
    /*  Everything in the editor, laid out at one fixed size. The editor
        scales it as a whole, so the layout never has to reflow.

        It also hosts the preset overlays, which cover all of it.
    */
    class MainPanel : public juce::Component,
                      public OverlayHost,
                      private juce::AsyncUpdater
    {
    public:
        static constexpr int width = 1240;
        static constexpr int height = 800;

        explicit MainPanel (PluginProcessor& processor);
        ~MainPanel() override;

        /** Reads the editor and randomiser settings again, after a state load. */
        void refreshFromState();

        void paint (juce::Graphics&) override;
        void resized() override;

        ScopeSection& getScopeSection() noexcept { return scope; }
        GlobalSection& getGlobalSection() noexcept { return global; }
        RandomSection& getRandomSection() noexcept { return random; }

        // OverlayHost
        void showOverlay (std::unique_ptr<Overlay> overlay) override;
        void closeOverlay (Overlay& overlay) override;
        Overlay* getTopOverlay() const override;

    private:
        void handleAsyncUpdate() override;

        HeaderBar header;
        ScopeSection scope;
        GlobalSection global;
        std::array<std::unique_ptr<SlotStrip>, 4> slots;
        ToneSection tone;
        ModulationSection modulation;
        RandomSection random;

        // After the sections, so they go first: their callbacks reach into them.
        std::vector<std::unique_ptr<Overlay>> overlays; // bottom to top
        std::vector<std::unique_ptr<Overlay>> closedOverlays; // hidden, deleted on the next message

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainPanel)
    };
}
