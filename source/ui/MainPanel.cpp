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
        : header (processor.apvts),
          scope (processor, processor.apvts.state),
          global (processor, *this),
          tone (processor.apvts),
          modulation (processor.apvts, [&processor] { return processor.getNoteOnCount(); }),
          random (processor.randomiser)
    {
        static_assert (params::numSlots == 4);

        for (int n = 0; n < params::numSlots; ++n)
            slots[(size_t) n] = std::make_unique<SlotStrip> (processor.apvts, n + 1);

        for (auto* c : std::initializer_list<juce::Component*> { &header, &scope, &global, &tone, &modulation, &random })
            addAndMakeVisible (c);

        for (auto& slot : slots)
            addAndMakeVisible (*slot);

        setSize (width, height);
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
        random.refresh();
    }

    void MainPanel::showRoutingHintIfNeeded (std::unique_ptr<routingHint::Services> services)
    {
        routingServices = std::move (services);

        if (routingServices == nullptr || ! routingHint::shouldShow (*routingServices))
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
        constexpr int gap = 10;
        constexpr int rightWidth = 380;

        auto area = getLocalBounds().reduced (margin, 8);

        header.setBounds (area.removeFromTop (32));
        area.removeFromTop (8);

        auto right = area.removeFromRight (rightWidth);
        area.removeFromRight (gap);
        auto& left = area;

        constexpr int topHeight = 260;
        constexpr int middleHeight = 390;

        scope.setBounds (left.removeFromTop (topHeight));
        global.setBounds (right.removeFromTop (topHeight));
        left.removeFromTop (gap);
        right.removeFromTop (gap);

        auto strips = left.removeFromTop (middleHeight);
        const auto stripWidth = (strips.getWidth() - 3 * gap) / 4;

        for (auto& slot : slots)
        {
            slot->setBounds (strips.removeFromLeft (stripWidth));
            strips.removeFromLeft (gap);
        }

        tone.setBounds (right.removeFromTop (middleHeight));
        left.removeFromTop (gap);
        right.removeFromTop (gap);

        modulation.setBounds (left);
        random.setBounds (right);

        for (auto& overlay : overlays)
            overlay->setBounds (getLocalBounds());
    }
}
