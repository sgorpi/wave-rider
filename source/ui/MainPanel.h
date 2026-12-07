/*  Wave Rider — the editor's main panel and layout
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "RoutingHint.h"
#include "Sections.h"
#include "SlotRow.h"

class PluginProcessor;

namespace ui
{
    /*  Everything in the editor, laid out at one fixed size. The editor
        scales it as a whole, so the layout never has to reflow.

        It also hosts the preset overlays, which cover all of it, the
        randomiser's call-out, and the large scope, which covers the
        Modulation section while it is open.
    */
    class MainPanel : public juce::Component,
                      public OverlayHost,
                      private juce::AsyncUpdater
    {
    public:
        static constexpr int width = 1200;
        static constexpr int height = 610;

        explicit MainPanel (PluginProcessor& processor);
        ~MainPanel() override;

        /** Reads the editor and randomiser settings again, after a state load. */
        void refreshFromState();

        /** Shows the MIDI routing hint if the host has one that was not
            dismissed yet. "Got it" dismisses it through `services`. */
        void showRoutingHintIfNeeded (std::unique_ptr<routingHint::Services> services);

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Opens or closes the large scope over the Modulation section. It
            always starts closed. */
        void showLargeScope (bool shouldShow);
        bool isLargeScopeOpen() const noexcept { return scope.isVisible(); }

        ScopeFeed& getScopeFeed() noexcept { return scopeFeed; }
        ScopeSection& getScopeSection() noexcept { return scope; }
        GlobalSection& getGlobalSection() noexcept { return global; }
        RandomControls& getRandomControls() noexcept { return global.getRandomControls(); }
        ModulationSection& getModulationSection() noexcept { return modulation; }
        SlotMatrix& getSlotMatrix() noexcept { return slots; }

        // OverlayHost
        void showOverlay (std::unique_ptr<Overlay> overlay) override;
        void closeOverlay (Overlay& overlay) override;
        Overlay* getTopOverlay() const override;

    private:
        void handleAsyncUpdate() override;

        ScopeFeed scopeFeed; // before the views that draw from it
        HeaderBar header;
        GlobalSection global;
        ModulationSection modulation;
        ScopeSection scope; // after Modulation, so it lies on top
        SlotMatrix slots;
        ToneSection tone;

        std::unique_ptr<routingHint::Services> routingServices;

        // After the sections, so they go first: their callbacks reach into them.
        std::vector<std::unique_ptr<Overlay>> overlays; // bottom to top
        std::vector<std::unique_ptr<Overlay>> closedOverlays; // hidden, deleted on the next message

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainPanel)
    };
}
