/*  Wave Rider — the editor's header, scope, global, tone and modulation sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "Sections.h"

#include "../Parameters.h"
#include "../PluginProcessor.h"
#include "EditorState.h"
#include "OceanLookAndFeel.h"

namespace ui
{
    namespace id = params::id;

    //==============================================================================
    HeaderBar::HeaderBar (Apvts& apvts)
        : bypass (apvts, id::bypass, "Bypass")
    {
        addAndMakeVisible (bypass);
    }

    void HeaderBar::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds();

        // A small wave with a rider's crest in front of the name.
        const auto icon = area.removeFromLeft (44).toFloat().reduced (4.0f, 6.0f);
        juce::Path wave;
        wave.startNewSubPath (icon.getX(), icon.getCentreY() + 4.0f);

        for (float x = 0.0f; x <= 1.0f; x += 0.02f)
            wave.lineTo (icon.getX() + x * icon.getWidth(), icon.getCentreY() + 4.0f - std::sin (x * juce::MathConstants<float>::twoPi * 1.25f) * icon.getHeight() * 0.38f);

        g.setColour (colours::foam);
        g.strokePath (wave, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (colours::pearl);
        g.setFont (juce::FontOptions (21.0f).withStyle ("Bold"));
        const auto title = juce::String ("WAVE RIDER");
        const auto titleWidth = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (21.0f).withStyle ("Bold")), title);
        g.drawText (title, area.removeFromLeft (titleWidth + 6), juce::Justification::centredLeft);

        g.setColour (colours::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("polynomial prediction  \xc2\xb7  v")) + VERSION, area.withTrimmedLeft (8), juce::Justification::centredLeft);
    }

    void HeaderBar::resized()
    {
        bypass.setBounds (getLocalBounds().removeFromRight (84).reduced (0, 4));
    }

    //==============================================================================
    ScopeSection::ScopeSection (PluginProcessor& processor, juce::ValueTree& state)
        : Section ("Scope"),
          pluginState (state),
          scope (processor)
    {
        setAccent (*this, colours::foam);

        freezeButton.setClickingTogglesState (true);
        freezeButton.setTooltip ("Holds the scope picture still.");
        freezeButton.onClick = [this] {
            const auto frozen = freezeButton.getToggleState();
            scope.setFrozen (frozen);
            scope.repaint();
            editorState::get (pluginState).setProperty (editorState::scopeFreeze, frozen, nullptr);
        };

        rateBox.addItemList (editorState::scopeRateNames, 1);
        rateBox.setTooltip ("How often the scope redraws: once, 5, 15 or 30 times per second.");
        rateBox.onChange = [this] {
            const auto index = rateBox.getSelectedItemIndex();

            if (index < 0)
                return;

            scope.setRateHz (editorState::scopeRatesHz[(size_t) index]);
            editorState::get (pluginState).setProperty (editorState::scopeRateHz, editorState::scopeRatesHz[(size_t) index], nullptr);
        };

        addAndMakeVisible (scope);
        addAndMakeVisible (freezeButton);
        addAndMakeVisible (rateBox);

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
        scope.repaint();
    }

    void ScopeSection::resized()
    {
        auto bar = getTitleBarRight (170);
        freezeButton.setBounds (bar.removeFromRight (64));
        bar.removeFromRight (8);
        rateBox.setBounds (bar);

        scope.setBounds (getLocalBounds().withTrimmedTop (titleHeight).reduced (6, 0).withTrimmedBottom (6));
    }

    //==============================================================================
    GlobalSection::GlobalSection (PluginProcessor& processor, OverlayHost& overlayHost)
        : Section ("Global"),
          presetBar (processor, overlayHost),
          input (processor.apvts, id::inputGainDb, "Input"),
          preFilter (processor.apvts, id::preFilterHz, "Pre-filter"),
          degree (processor.apvts, id::polyDegree, "Degree"),
          window (processor.apvts, id::polyWindowMs, "Window"),
          lookback (processor.apvts, id::lookback, "Lookback"),
          wetMode (processor.apvts, id::wetMode, "Wet mode"),
          mix (processor.apvts, id::mix, "Mix"),
          output (processor.apvts, id::outputGainDb, "Output")
    {
        setAccent (*this, colours::foam);
        addAndMakeVisible (presetBar);
        lookback.getBox().setTooltip ("Adds latency so slots can place their values in the past. Not automatable.");
        wetMode.getBox().setTooltip ("Residual plays only what the polynomial could not follow.");

        for (auto* c : std::initializer_list<juce::Component*> { &input, &preFilter, &degree, &window, &lookback, &wetMode, &mix, &output })
            addAndMakeVisible (c);
    }

    void GlobalSection::resized()
    {
        auto area = getContentBounds();
        presetBar.setBounds (area.removeFromTop (26).withTrimmedTop (2));
        area.removeFromTop (6);
        const auto rowHeight = area.getHeight() / 2;

        auto top = area.removeFromTop (rowHeight).reduced (0, 2);
        const auto cell = top.getWidth() / 4;

        for (auto* knob : { &input, &preFilter, &degree, &window })
            knob->setBounds (top.removeFromLeft (cell).reduced (3, 0));

        auto bottom = area.reduced (0, 2);
        lookback.setBounds (bottom.removeFromLeft (cell).reduced (4, 0).withSizeKeepingCentre (cell - 8, 40));
        wetMode.setBounds (bottom.removeFromLeft (cell).reduced (4, 0).withSizeKeepingCentre (cell - 8, 40));
        mix.setBounds (bottom.removeFromLeft (cell).reduced (3, 0));
        output.setBounds (bottom.reduced (3, 0));
    }

    //==============================================================================
    ToneSection::ToneSection (Apvts& apvts)
        : Section ("Tone"),
          peakComp (apvts, id::peakCompDb, "Peak comp"),
          evalDrive (apvts, id::evalDriveDb, "Drive"),
          evalGritType (apvts, id::evalGritType, "Grit type"),
          evalGrit (apvts, id::evalGrit, "Grit"),
          totalDrive (apvts, id::totalDriveDb, "Drive"),
          totalGritType (apvts, id::totalGritType, "Grit type"),
          totalGrit (apvts, id::totalGrit, "Grit"),
          hardClip (apvts, id::hardClipOn, "Hard clip"),
          clipLevel (apvts, id::hardClipDb, "Clip level")
    {
        setAccent (*this, colours::slot (1));
        peakComp.getSlider().setTooltip ("Cuts the peak that the fit puts at the same frequency in every slot. It follows Degree and Window.");

        for (auto* c : std::initializer_list<juce::Component*> { &peakComp, &evalDrive, &evalGritType, &evalGrit, &totalDrive, &totalGritType, &totalGrit, &hardClip, &clipLevel })
            addAndMakeVisible (c);
    }

    void ToneSection::paint (juce::Graphics& g)
    {
        Section::paint (g);
        drawCaption (g, evalCaption, "PEAK COMP AND EVAL SHAPER  (sum of the slots)", colours::dimText);
        drawCaption (g, totalCaption, "TOTAL SHAPER  (after the mix)", colours::dimText);
        drawCaption (g, clipCaption, "HARD CLIP", colours::dimText);
    }

    void ToneSection::resized()
    {
        auto area = getContentBounds();
        const auto rowHeight = area.getHeight() / 3;

        // Four cells per row; the total shaper's row leaves the first one empty,
        // so each control sits under its counterpart.
        const auto layoutShaper = [&] (juce::Rectangle<int>& caption, Knob* peak, Knob& drive, Choice& type, Knob& grit) {
            auto row = area.removeFromTop (rowHeight);
            caption = row.removeFromTop (16);
            const auto cell = row.getWidth() / 4;
            const auto first = row.removeFromLeft (cell);

            if (peak != nullptr)
                peak->setBounds (first.reduced (8, 0));

            drive.setBounds (row.removeFromLeft (cell).reduced (8, 0));
            type.setBounds (row.removeFromLeft (cell).reduced (4, 0).withSizeKeepingCentre (cell - 8, 40));
            grit.setBounds (row.reduced (8, 0));
        };

        layoutShaper (evalCaption, &peakComp, evalDrive, evalGritType, evalGrit);
        layoutShaper (totalCaption, nullptr, totalDrive, totalGritType, totalGrit);

        auto row = area;
        clipCaption = row.removeFromTop (16);
        const auto cell = row.getWidth() / 4;
        hardClip.setBounds (row.removeFromLeft (cell).withSizeKeepingCentre (cell - 8, 24));
        clipLevel.setBounds (row.removeFromLeft (cell).reduced (4, 0));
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
        sync.setTooltip ("Sync: the rate follows the host tempo as a note division.");
        restart.getBox().setTooltip ("Song: the phase follows the host transport. Every note / First note: a note-on restarts the cycle at Phase.");
    }

    void ModulationSection::LfoControls::updateSync (bool isSynced)
    {
        synced = isSynced;
        rate.setVisible (! synced);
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
        auto rateArea = area.removeFromLeft (80).withTrimmedBottom (14);
        rate.setBounds (rateArea);
        division.setBounds (rateArea.withSizeKeepingCentre (rateArea.getWidth(), 40));
        phase.setBounds (area.removeFromLeft (64).withTrimmedBottom (14));
        area.removeFromLeft (6);

        sync.setBounds (area.removeFromTop (22).withTrimmedRight (area.getWidth() / 2));
        area.removeFromTop (4);
        shape.setBounds (area.removeFromTop (38));
        area.removeFromTop (2);
        restart.setBounds (area.removeFromTop (38));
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
                addChildComponent (knob);

        for (auto* button : { &env1Button, &env2Button })
        {
            button->setTooltip ("The envelope the knobs show. Both start on every note-on.");
            addAndMakeVisible (button);
        }

        env1Button.onClick = [this] { showEnvelope (0); };
        env2Button.onClick = [this] { showEnvelope (1); };
        showEnvelope (0);
    }

    void ModulationSection::showEnvelope (int index)
    {
        shownEnvelope = juce::jlimit (0, 1, index);

        for (auto* knob : env1.all())
            knob->setVisible (shownEnvelope == 0);

        for (auto* knob : env2.all())
            knob->setVisible (shownEnvelope == 1);

        env1Button.setToggleState (shownEnvelope == 0, juce::dontSendNotification);
        env2Button.setToggleState (shownEnvelope == 1, juce::dontSendNotification);
        repaint();
    }

    void ModulationSection::paint (juce::Graphics& g)
    {
        Section::paint (g);
        drawCaption (g, glideCaption, "NOTE", colours::dimText);
        drawCaption (g, lfo1Caption, "LFO 1", colours::dimText);
        drawCaption (g, lfo2Caption, "LFO 2", colours::dimText);
        drawCaption (g, envCaption, shownEnvelope == 0 ? "ENVELOPE 1" : "ENVELOPE 2", colours::dimText);
    }

    void ModulationSection::resized()
    {
        auto area = getContentBounds();
        constexpr int gap = 10;

        const auto column = [&] (int width, juce::Rectangle<int>& caption) {
            auto c = area.removeFromLeft (width);
            area.removeFromLeft (gap);
            caption = c.removeFromTop (16).withTrimmedRight (6);
            return c.reduced (0, 2);
        };

        glide.setBounds (column (60, glideCaption).withTrimmedBottom (14));

        // The note light at the end of the NOTE caption.
        noteLight.setBounds (glideCaption.removeFromRight (12).withSizeKeepingCentre (12, 12));
        glideCaption.removeFromRight (2);

        lfo1.layout (column (250, lfo1Caption));
        lfo2.layout (column (250, lfo2Caption));

        auto env = column (area.getWidth(), envCaption).withTrimmedBottom (14);

        // The 1 and 2 buttons at the end of the caption.
        env2Button.setBounds (envCaption.removeFromRight (26).withSizeKeepingCentre (26, 15));
        envCaption.removeFromRight (4);
        env1Button.setBounds (envCaption.removeFromRight (26).withSizeKeepingCentre (26, 15));
        envCaption.removeFromRight (6);

        // Both envelopes in the same place; one of them shows.
        const auto first = env1.all();
        const auto second = env2.all();
        const auto cell = env.getWidth() / (int) first.size();

        for (size_t i = 0; i < first.size(); ++i)
        {
            const auto bounds = env.removeFromLeft (cell);
            first[i]->setBounds (bounds);
            second[i]->setBounds (bounds);
        }
    }
}
