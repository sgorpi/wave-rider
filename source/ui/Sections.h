/*  Wave Rider — the editor's header, scope, global, tone and modulation sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Controls.h"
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

    /** Glide, the two LFOs and the envelope. An LFO shows its Rate knob with
        Sync off and its Division with Sync on, in the same place. */
    class ModulationSection : public Section
    {
    public:
        explicit ModulationSection (Apvts& apvts);
        void paint (juce::Graphics&) override;
        void resized() override;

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

        Knob glide;
        LfoControls lfo1, lfo2;
        Knob attack, decay, sustain, release;

        juce::Rectangle<int> glideCaption, lfo1Caption, lfo2Caption, envCaption;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulationSection)
    };
}
