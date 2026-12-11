/*  Wave Rider — the editor's header, global, scope, tone and modulation sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "Sections.h"

#include "../Parameters.h"
#include "../PluginProcessor.h"
#include "EditorAssets.h"
#include "EditorState.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    namespace id = params::id;

    namespace
    {
        constexpr int captionHeight = 16;

        /** A row of main knobs, each in the middle of its cell, left to right. */
        void layoutKnobs (juce::Rectangle<int> row, std::initializer_list<Knob*> knobs, int cellWidth)
        {
            for (auto* knob : knobs)
                knob->setBounds (row.removeFromLeft (cellWidth).withSizeKeepingCentre (knobSize::mainWidth, knobSize::height));
        }
    }

    //==============================================================================
    HeaderBar::HeaderBar (Apvts& apvts)
        : logo (juce::Drawable::createFromImageData (EditorAssets::icon_svg, EditorAssets::icon_svgSize)),
          lookback (apvts, id::lookback, "Lookback"),
          wetMode (apvts, id::wetMode, "Wet mode"),
          bypass (apvts, id::bypass, "Bypass")
    {
        lookback.setLabelOnLeft (64);
        wetMode.setLabelOnLeft (64);
        lookback.getBox().setTooltip ("Adds latency so slots can place their values in the past. Not automatable.");
        wetMode.getBox().setTooltip ("Residual plays only what the polynomial could not follow.");

        for (auto* c : std::initializer_list<juce::Component*> { &lookback, &wetMode, &bypass })
            addAndMakeVisible (c);
    }

    void HeaderBar::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds();

        // The app icon, tile and all.
        const auto icon = area.removeFromLeft (area.getHeight()).toFloat().reduced (2.0f);

        if (logo != nullptr)
            logo->drawWithin (g, icon, juce::RectanglePlacement::centred, 1.0f);

        area.removeFromLeft (10);

        const juce::Font titleFont (juce::FontOptions (21.0f).withStyle ("Bold"));
        const auto title = juce::String ("WAVE RIDER");
        const auto titleWidth = juce::GlyphArrangement::getStringWidthInt (titleFont, title);
        g.setColour (colours::text);
        g.setFont (titleFont);
        g.drawText (title, area.removeFromLeft (titleWidth + 6), juce::Justification::centredLeft);

        g.setColour (colours::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("polynomial prediction  \xc2\xb7  v")) + VERSION, area.withTrimmedLeft (8), juce::Justification::centredLeft);
    }

    void HeaderBar::resized()
    {
        auto area = getLocalBounds().reduced (0, 5);
        bypass.setBounds (area.removeFromRight (76));
        area.removeFromRight (14);
        wetMode.setBounds (area.removeFromRight (64 + 100));
        area.removeFromRight (14);
        lookback.setBounds (area.removeFromRight (64 + 84));
    }

    //==============================================================================
    ScopeStrip::ScopeStrip (ScopeFeed& feed, juce::ValueTree& state)
        : pluginState (state),
          view (feed),
          expandButton ("Large scope", glyphs::expand)
    {
        modeBox.addItemList (editorState::scopeModeNames, 1);
        modeBox.setTooltip ("What the scope shows. Live: the input around the fit, and where each slot reads and lands. "
                            "Step: how the fit follows a still step. Off: no scope; saves CPU.");
        modeBox.onChange = [this] {
            const auto index = modeBox.getSelectedItemIndex();

            if (index < 0)
                return;

            setMode ((ScopeMode) index);
            editorState::get (pluginState).setProperty (editorState::scopeMode, editorState::scopeModeNames[index], nullptr);
        };

        expandButton.setClickingTogglesState (true);
        expandButton.setTooltip ("Opens a large scope over the Modulation section.");
        expandButton.onClick = [this] {
            if (onExpand != nullptr)
                onExpand (expandButton.getToggleState());
        };

        view.setRegionNamesShown (false);

        addAndMakeVisible (view);
        addAndMakeVisible (modeBox);
        addAndMakeVisible (expandButton);

        refresh();
    }

    void ScopeStrip::refresh()
    {
        const auto index = editorState::getScopeModeIndex (pluginState);
        modeBox.setSelectedItemIndex (index, juce::dontSendNotification);
        setMode ((ScopeMode) index);
    }

    void ScopeStrip::setMode (ScopeMode mode)
    {
        view.getFeed().setMode (mode);

        // Off: there is nothing to show large either.
        const auto off = mode == ScopeMode::off;
        expandButton.setEnabled (!off);

        if (off && expandButton.getToggleState() && onExpand != nullptr)
            onExpand (false);
    }

    void ScopeStrip::resized()
    {
        view.setBounds (getLocalBounds());

        // Over the scope's top corners, which it keeps free of labels.
        auto bar = getLocalBounds().reduced (4).removeFromTop (ScopeView::cornerHeight - 4);
        modeBox.setBounds (bar.removeFromLeft (84));
        expandButton.setBounds (bar.removeFromRight (22));
        view.setTopLeftInset (modeBox.getRight() + 2);
        view.setTopRightInset (getWidth() - expandButton.getX() + 2);
    }

    //==============================================================================
    ScopeSection::ScopeSection (ScopeFeed& feed, juce::ValueTree& state)
        : Section ("Scope"),
          pluginState (state),
          scope (feed),
          closeButton ("Close the large scope", glyphs::close)
    {
        setAccent (*this, colours::foam);

        freezeButton.setClickingTogglesState (true);
        freezeButton.setTooltip ("Holds the scope picture still.");
        freezeButton.onClick = [this] {
            const auto frozen = freezeButton.getToggleState();
            scope.setFrozen (frozen);
            editorState::get (pluginState).setProperty (editorState::scopeFreeze, frozen, nullptr);
        };

        rateBox.addItemList (editorState::scopeRateNames, 1);
        rateBox.setTooltip ("How often the Live input redraws: every 2 seconds, or 1, 5 or 30 times per second. The slot markers always move 30 times per second.");
        rateBox.onChange = [this] {
            const auto index = rateBox.getSelectedItemIndex();

            if (index < 0)
                return;

            scope.setRateHz (editorState::scopeRatesHz[(size_t) index]);
            editorState::get (pluginState).setProperty (editorState::scopeRateHz, editorState::scopeRatesHz[(size_t) index], nullptr);
        };

        closeButton.onClick = [this] {
            if (onClose != nullptr)
                onClose();
        };

        addAndMakeVisible (scope);
        addAndMakeVisible (freezeButton);
        addAndMakeVisible (rateBox);
        addAndMakeVisible (closeButton);

        refresh();
    }

    void ScopeSection::refresh()
    {
        const auto index = editorState::getScopeRateIndex (pluginState);
        rateBox.setSelectedItemIndex (index, juce::dontSendNotification);
        scope.setRateHz (editorState::scopeRatesHz[(size_t) index]);

        const bool frozen = editorState::get (pluginState).getProperty (editorState::scopeFreeze, false);
        freezeButton.setToggleState (frozen, juce::dontSendNotification);
        scope.setFrozen (frozen);
    }

    void ScopeSection::resized()
    {
        auto bar = getTitleBarRight (220);
        closeButton.setBounds (bar.removeFromRight (22));
        bar.removeFromRight (12);
        freezeButton.setBounds (bar.removeFromRight (64));
        bar.removeFromRight (6);
        rateBox.setBounds (bar.removeFromRight (100));

        scope.setBounds (getLocalBounds().withTrimmedTop (titleHeight).reduced (6, 0).withTrimmedBottom (6));
    }

    //==============================================================================
    GlobalSection::GlobalSection (PluginProcessor& processor, OverlayHost& overlayHost, ScopeFeed& feed, juce::Component& popupParent)
        : Section ("Global"),
          presetBar (processor.currentPreset, processor.presetLibrary, overlayHost),
          random (processor.randomiser, popupParent),
          input (processor.apvts, id::inputGainDb, "Input"),
          preFilter (processor.apvts, id::preFilterHz, "Pre-filter"),
          degree (processor.apvts, id::polyDegree, "Degree"),
          window (processor.apvts, id::polyWindowMs, "Window"),
          peakCut (processor.apvts, id::peakCutDb, "Peak Cut"),
          mix (processor.apvts, id::mix, "Mix"),
          output (processor.apvts, id::outputGainDb, "Output"),
          strip (feed, processor.apvts.state)
    {
        setAccent (*this, colours::foam);
        peakCut.getSlider().setTooltip ("Peak Cut: cuts the peak that the fit puts at the same frequency in every slot. It follows Degree and Window.");

        for (auto* c : std::initializer_list<juce::Component*> { &presetBar, &random, &input, &preFilter, &degree, &window, &peakCut, &mix, &output, &strip })
            addAndMakeVisible (c);
    }

    void GlobalSection::resized()
    {
        auto area = getContentBounds();

        auto top = area.removeFromTop (24);
        random.setBounds (top.removeFromRight (156));
        top.removeFromRight (10);
        presetBar.setBounds (top);
        area.removeFromTop (6);

        const auto knobs = { &input, &preFilter, &degree, &window, &peakCut, &mix, &output };
        layoutKnobs (area.removeFromTop (knobSize::height), knobs, area.getWidth() / (int) knobs.size());
        area.removeFromTop (6);

        strip.setBounds (area);
    }

    //==============================================================================
    ToneSection::ToneSection (Apvts& apvts)
        : Section ("Tone"),
          evalDrive (apvts, id::evalDriveDb, "Drive"),
          evalGritType (apvts, id::evalGritType, "Grit type"),
          evalGrit (apvts, id::evalGrit, "Grit"),
          totalDrive (apvts, id::totalDriveDb, "Drive"),
          totalGritType (apvts, id::totalGritType, "Grit type"),
          totalGrit (apvts, id::totalGrit, "Grit"),
          hardClip (apvts, id::hardClipOn, "Clip"),
          clipLevel (apvts, id::hardClipDb, "Level")
    {
        setAccent (*this, colours::slot (1));
        evalGritType.setLabelHeight (0);
        totalGritType.setLabelHeight (0);
        evalDrive.getSlider().setTooltip ("Eval Drive: into the shaper on the sum of the slots, before the mix.");
        totalDrive.getSlider().setTooltip ("Total Drive: into the shaper after the mix.");
        hardClip.setTooltip ("Hard clip: clips the output at Level, after the total shaper.");

        for (auto* c : std::initializer_list<juce::Component*> { &evalDrive, &evalGritType, &evalGrit, &totalDrive, &totalGritType, &totalGrit, &hardClip, &clipLevel })
            addAndMakeVisible (c);
    }

    void ToneSection::paint (juce::Graphics& g)
    {
        Section::paint (g);
        drawCaption (g, evalCaption, "EVAL SHAPER", colours::dimText);
        drawCaption (g, totalCaption, "TOTAL SHAPER", colours::dimText);
        drawCaption (g, clipCaption, "HARD CLIP", colours::dimText);
    }

    void ToneSection::resized()
    {
        auto area = getContentBounds();
        const auto cell = area.getWidth() / 2;

        // Caption, type, then Drive and Grit.
        const auto layoutShaper = [&] (juce::Rectangle<int>& caption, Knob& drive, Choice& type, Knob& grit) {
            caption = area.removeFromTop (captionHeight);
            type.setBounds (area.removeFromTop (22));
            layoutKnobs (area.removeFromTop (knobSize::height), { &drive, &grit }, cell);
            area.removeFromTop (4);
        };

        layoutShaper (evalCaption, evalDrive, evalGritType, evalGrit);
        layoutShaper (totalCaption, totalDrive, totalGritType, totalGrit);

        clipCaption = area.removeFromTop (captionHeight);
        auto row = area.removeFromTop (knobSize::height);
        hardClip.setBounds (row.removeFromLeft (cell).withSizeKeepingCentre (cell - 10, 24).translated (0, 2));
        clipLevel.setBounds (row.withSizeKeepingCentre (knobSize::mainWidth, knobSize::height));
    }

    //==============================================================================
    ModulationSection::LfoControls::LfoControls (Apvts& apvts, int lfo)
        : rate (apvts, lfo == 1 ? id::lfo1RateHz : id::lfo2RateHz, "Rate"),
          division (apvts, lfo == 1 ? id::lfo1Division : id::lfo2Division, "Division"),
          phase (apvts, lfo == 1 ? id::lfo1Phase : id::lfo2Phase, "Phase"),
          sync (apvts, lfo == 1 ? id::lfo1Sync : id::lfo2Sync, "Sync"),
          shape (apvts, lfo == 1 ? id::lfo1Shape : id::lfo2Shape, "Shape"),
          restart (apvts, lfo == 1 ? id::lfo1Restart : id::lfo2Restart, "Restart"),
          syncWatcher (apvts, lfo == 1 ? id::lfo1Sync : id::lfo2Sync, [this] (float v) { updateSync (v >= 0.5f); })
    {
        shape.setLabelHeight (0);
        restart.setLabelHeight (0);
        sync.setTooltip ("Sync: the rate follows the host tempo as a note division.");
        restart.getBox().setTooltip ("Song: the phase follows the host transport. Every note / First note: a note-on restarts the cycle at Phase.");
    }

    void ModulationSection::LfoControls::updateSync (bool isSynced)
    {
        synced = isSynced;
        rate.setVisible (!synced);
        division.setVisible (synced);
    }

    void ModulationSection::LfoControls::addTo (juce::Component& parent)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &rate, &division, &phase, &sync, &shape, &restart })
            parent.addAndMakeVisible (c);

        updateSync (synced);
    }

    void ModulationSection::LfoControls::layout (juce::Rectangle<int> area)
    {
        // The Division box is wider than a knob: the names are long.
        auto rateArea = area.removeFromLeft (90);
        rate.setBounds (rateArea.withSizeKeepingCentre (knobSize::mainWidth, knobSize::height));
        division.setBounds (rateArea.reduced (3, 0).withTrimmedBottom (14));
        phase.setBounds (area.removeFromLeft (knobSize::mainWidth));
        area.removeFromLeft (8);

        // Sync, Shape and Restart stacked.
        auto stack = area.removeFromLeft (112);
        sync.setBounds (stack.removeFromTop (22).withTrimmedRight (stack.getWidth() / 2));
        stack.removeFromTop (2);
        shape.setBounds (stack.removeFromTop (22));
        stack.removeFromTop (2);
        restart.setBounds (stack.removeFromTop (22));
    }

    ModulationSection::EnvelopeControls::EnvelopeControls (Apvts& apvts, int envelope)
        : attack (apvts, envelope == 1 ? id::envAttackMs : id::env2AttackMs, "Attack"),
          decay (apvts, envelope == 1 ? id::envDecayMs : id::env2DecayMs, "Decay"),
          sustain (apvts, envelope == 1 ? id::envSustain : id::env2Sustain, "Sustain"),
          release (apvts, envelope == 1 ? id::envReleaseMs : id::env2ReleaseMs, "Release"),
          curve (apvts, envelope == 1 ? id::envCurve : id::env2Curve, "Curve")
    {
        curve.getSlider().setTooltip ("Curve: 0 is linear. Positive segments start fast and end slow; negative ones start slow.");
    }

    ModulationSection::ModulationSection (Apvts& apvts, NoteLight::Counter noteOnCount)
        : Section ("Modulation"),
          glide (apvts, id::glideMs, "Glide"),
          noteLight (std::move (noteOnCount)),
          lfo1 (apvts, 1),
          lfo2 (apvts, 2),
          env1 (apvts, 1),
          env2 (apvts, 2)
    {
        setAccent (*this, colours::slot (3));
        glide.getSlider().setTooltip ("Glide: how fast the tracked note follows a new note.");

        addAndMakeVisible (glide);
        addAndMakeVisible (noteLight);
        lfo1.addTo (*this);
        lfo2.addTo (*this);

        for (auto* env : { &env1, &env2 })
            for (auto* knob : env->all())
                addAndMakeVisible (knob);
    }

    void ModulationSection::paint (juce::Graphics& g)
    {
        Section::paint (g);
        drawCaption (g, noteCaption, "NOTE", colours::dimText);
        drawCaption (g, lfo1Caption, "LFO 1", colours::dimText);
        drawCaption (g, lfo2Caption, "LFO 2", colours::dimText);
        drawCaption (g, env1Caption, "ENV 1", colours::dimText);
        drawCaption (g, env2Caption, "ENV 2", colours::dimText);
    }

    void ModulationSection::resized()
    {
        auto area = getContentBounds().withTrimmedTop (2);
        constexpr int gap = 24;

        // First row: the note, then the LFOs.
        auto top = area.removeFromTop (captionHeight + knobSize::height);
        area.removeFromTop (8);

        const auto column = [] (juce::Rectangle<int>& row, int width, juce::Rectangle<int>& caption) {
            auto c = row.removeFromLeft (width);
            row.removeFromLeft (gap);
            caption = c.removeFromTop (captionHeight).withTrimmedRight (gap / 2);
            return c;
        };

        glide.setBounds (column (top, knobSize::mainWidth + 10, noteCaption).withWidth (knobSize::mainWidth));

        // The note light right after the NOTE caption's text.
        noteLight.setBounds (noteCaption.getX() + 36, noteCaption.getCentreY() - 6, 12, 12);

        const auto lfoWidth = (top.getWidth() - gap) / 2;
        lfo1.layout (column (top, lfoWidth, lfo1Caption));
        lfo2.layout (column (top, top.getWidth(), lfo2Caption));

        // Second row: the envelopes side by side.
        auto bottom = area.removeFromTop (captionHeight + knobSize::height);
        const auto envWidth = (bottom.getWidth() - gap) / 2;

        layoutKnobs (column (bottom, envWidth, env1Caption), { &env1.attack, &env1.decay, &env1.sustain, &env1.release, &env1.curve }, envWidth / 5);
        layoutKnobs (column (bottom, bottom.getWidth(), env2Caption), { &env2.attack, &env2.decay, &env2.sustain, &env2.release, &env2.curve }, envWidth / 5);
    }
}
