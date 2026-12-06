/*  Wave Rider — the editor's header, scope, global, tone and modulation sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Controls.h"
#include "NoteLight.h"
#include "PresetBar.h"
#include "ScopeView.h"

class PluginProcessor;

namespace ui
{
    /** The title, a decorative wave and Bypass. */
    class HeaderBar : public juce::Component
    {
    public:
        explicit HeaderBar (Apvts& apvts);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        Toggle bypass;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeaderBar)
    };

    /** The scope with its rate selector and Freeze. Both are editor settings
        in the plugin state, not parameters. */
    class ScopeSection : public Section
    {
    public:
        ScopeSection (PluginProcessor& processor, juce::ValueTree& pluginState);

        /** Reads freeze and rate from the state again, e.g. after a state load. */
        void refresh();

        void resized() override;

        ScopeView& getScopeView() noexcept { return scope; }
        juce::TextButton& getFreezeButton() noexcept { return freezeButton; }
        juce::ComboBox& getRateBox() noexcept { return rateBox; }

    private:
        juce::ValueTree& pluginState;
        ScopeView scope;
        juce::TextButton freezeButton { "Freeze" };
        juce::ComboBox rateBox;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeSection)
    };

    /** The preset row, then input, the fit, Lookback, wet mode, mix and
        output, in signal order. */
    class GlobalSection : public Section
    {
    public:
        GlobalSection (PluginProcessor& processor, OverlayHost& overlayHost);
        void resized() override;

        PresetBar& getPresetBar() noexcept { return presetBar; }

    private:
        PresetBar presetBar;
        Knob input, preFilter, degree, window;
        Choice lookback, wetMode;
        Knob mix, output;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlobalSection)
    };

    /** Peak comp and the eval shaper on the sum of the slots, the total
        shaper and the hard clip. */
    class ToneSection : public Section
    {
    public:
        explicit ToneSection (Apvts& apvts);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        Knob peakComp;
        Knob evalDrive;
        Choice evalGritType;
        Knob evalGrit;
        Knob totalDrive;
        Choice totalGritType;
        Knob totalGrit;
        Toggle hardClip;
        Knob clipLevel;

        juce::Rectangle<int> evalCaption, totalCaption, clipCaption;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToneSection)
    };

    /** Glide with the note light, the two LFOs and the two envelopes. An
        LFO shows its Rate knob with Sync off and its Division with Sync on,
        in the same place. The 1 and 2 buttons choose which envelope the
        knobs show; that choice is not saved. */
    class ModulationSection : public Section
    {
    public:
        ModulationSection (Apvts& apvts, NoteLight::Counter noteOnCount);
        void paint (juce::Graphics&) override;
        void resized() override;

        /** 0 for envelope 1, 1 for envelope 2. */
        void showEnvelope (int index);
        int getShownEnvelope() const noexcept { return shownEnvelope; }

        juce::TextButton& getEnvelopeButton (int index) noexcept { return index == 0 ? env1Button : env2Button; }
        NoteLight& getNoteLight() noexcept { return noteLight; }

    private:
        struct LfoControls
        {
            LfoControls (Apvts& apvts, int lfo);

            Knob rate;
            Choice division;
            Knob phase;
            Toggle sync;
            Choice shape;
            Choice restart;
            bool synced = false; // before the watcher, which sets it
            ParameterWatcher syncWatcher; // after the controls it shows and hides

            void updateSync (bool isSynced);
            void addTo (juce::Component& parent);
            void layout (juce::Rectangle<int> area);
        };

        struct EnvelopeControls
        {
            EnvelopeControls (Apvts& apvts, int envelope);

            Knob attack, decay, sustain, release, curve;

            std::array<Knob*, 5> all() noexcept { return { &attack, &decay, &sustain, &release, &curve }; }
        };

        Knob glide;
        NoteLight noteLight;
        LfoControls lfo1, lfo2;
        EnvelopeControls env1, env2;
        juce::TextButton env1Button { "1" }, env2Button { "2" };
        int shownEnvelope = 0;

        juce::Rectangle<int> glideCaption, lfo1Caption, lfo2Caption, envCaption;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulationSection)
    };
}
