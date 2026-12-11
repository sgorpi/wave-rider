/*  Wave Rider — the editor's main panel and layout
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "MainPanel.h"

#include "../PluginProcessor.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    MainPanel::MainPanel (PluginProcessor& processor)
        : scopeFeed (processor.getScope()),
          header (processor.apvts),
          global (processor, *this, scopeFeed, *this),
          modulation (processor.apvts, [&processor] { return processor.getNoteOnCount(); }),
          scope (scopeFeed, processor.apvts.state),
          slots (processor.apvts),
          tone (processor.apvts)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &header, &global, &modulation, &slots, &tone })
            addAndMakeVisible (c);

        addChildComponent (scope);
        ValueEntry::markAsPopupLayer (*this);

        global.getScopeStrip().onExpand = [this] (bool open) { showLargeScope (open); };
        scope.onClose = [this] { showLargeScope (false); };

        setSize (width, height);
    }

    void MainPanel::showLargeScope (bool shouldShow)
    {
        scope.setVisible (shouldShow);
        modulation.setVisible (!shouldShow);
        global.getScopeStrip().getExpandButton().setToggleState (shouldShow, juce::dontSendNotification);

        if (shouldShow)
            scope.toFront (false);
    }

    MainPanel::~MainPanel()
    {
        cancelPendingUpdate();
    }

    void MainPanel::showOverlay (std::unique_ptr<Overlay> overlay)
    {
        auto& added = *overlays.emplace_back (std::move (overlay));
        addAndMakeVisible (added);
        added.setBounds (getLocalBounds());
        added.toFront (false);
        added.focusFirstField();
    }

    void MainPanel::closeOverlay (Overlay& overlay)
    {
        const auto it = std::find_if (overlays.begin(), overlays.end(), [&overlay] (const auto& o) { return o.get() == &overlay; });

        if (it == overlays.end())
            return;

        // Usually called from one of the overlay's own callbacks, so it is
        // only hidden here and deleted once that callback has returned.
        overlay.setVisible (false);
        removeChildComponent (&overlay);
        closedOverlays.push_back (std::move (*it));
        overlays.erase (it);
        triggerAsyncUpdate();

        if (auto* top = getTopOverlay())
            top->focusFirstField();
    }

    Overlay* MainPanel::getTopOverlay() const
    {
        return overlays.empty() ? nullptr : overlays.back().get();
    }

    void MainPanel::handleAsyncUpdate()
    {
        closedOverlays.clear();
    }

    void MainPanel::refreshFromState()
    {
        scope.refresh();
        global.getScopeStrip().refresh();
        global.getRandomControls().refresh();
    }

    void MainPanel::showRoutingHintIfNeeded (std::unique_ptr<routingHint::Services> services)
    {
        routingServices = std::move (services);

        if (routingServices == nullptr || !routingHint::shouldShow (*routingServices))
            return;

        const auto host = routingServices->getHost();
        auto dialog = std::make_unique<MessageDialog> (routingHint::getTitle (host), routingHint::getSteps (host), "Got it", juce::String(), 560, 290);
        auto& shown = *dialog;

        dialog->onConfirm = [this, host, &shown] {
            routingServices->dismiss (host);
            closeOverlay (shown);
        };

        showOverlay (std::move (dialog));
    }

    void MainPanel::paint (juce::Graphics& g)
    {
        // From the surface down into the deep.
        const auto bounds = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (colours::depthTop, 0.0f, 0.0f, colours::depthBottom, 0.0f, bounds.getBottom(), false));
        g.fillRect (bounds);

        // A few faint swells.
        for (int i = 0; i < 3; ++i)
        {
            juce::Path swell;
            const auto baseY = bounds.getHeight() * (0.3f + 0.25f * (float) i);
            swell.startNewSubPath (0.0f, baseY);

            for (float x = 0.0f; x <= bounds.getWidth(); x += 8.0f)
                swell.lineTo (x, baseY + std::sin (x / bounds.getWidth() * juce::MathConstants<float>::twoPi * (1.5f + (float) i) + (float) i) * 18.0f);

            g.setColour (colours::foam.withAlpha (0.035f));
            g.strokePath (swell, juce::PathStrokeType (2.0f));
        }
    }

    void MainPanel::resized()
    {
        constexpr int margin = 10;
        constexpr int gap = 8;
        constexpr int modulationWidth = 680;
        constexpr int bandHeight = 208;

        auto area = getLocalBounds().reduced (margin, 0).withTrimmedTop (8);

        header.setBounds (area.removeFromTop (34));

        // Global and Modulation side by side; the large scope covers Modulation.
        auto band = area.removeFromTop (bandHeight);
        modulation.setBounds (band.removeFromRight (modulationWidth));
        scope.setBounds (modulation.getBounds());
        band.removeFromRight (gap);
        global.setBounds (band);
        area.removeFromTop (gap);

        // The slot matrix, and Tone after it in signal order.
        auto bottom = area.removeFromTop (SlotMatrix::height);
        slots.setBounds (bottom.removeFromLeft (SlotMatrix::width));
        bottom.removeFromLeft (gap);
        tone.setBounds (bottom);

        for (auto& overlay : overlays)
            overlay->setBounds (getLocalBounds());
    }
}
