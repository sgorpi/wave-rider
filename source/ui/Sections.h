/*  Wave Rider — the editor's header, global, scope, tone and modulation sections
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "Controls.h"
#include "NoteLight.h"
#include "PresetBar.h"
#include "RandomControls.h"
#include "ScopeView.h"

class PluginProcessor;

namespace ui
{
    /** The logo and name, then Lookback, Wet mode and Bypass on the right. */
    class HeaderBar : public juce::Component
    {
      public:
        explicit HeaderBar (Apvts& apvts);

        void paint (juce::Graphics&) override;
        void resized() override;

      private:
        std::unique_ptr<juce::Drawable> logo;
        Choice lookback, wetMode;
        Toggle bypass;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeaderBar)
    };

    /** The small scope under the global knobs, with the scope's mode and a
        button that opens the large view. The mode is shared with the large
        view and saved in the plugin state. */
    class ScopeStrip : public juce::Component
    {
      public:
        ScopeStrip (ScopeFeed& feed, juce::ValueTree& pluginState);

        /** Reads the mode from the state again, e.g. after a state load. */
        void refresh();

        void resized() override;

        ScopeView& getScopeView() noexcept { return view; }
        juce::ComboBox& getModeBox() noexcept { return modeBox; }
        juce::Button& getExpandButton() noexcept { return expandButton; }

        /** Called with the expand button's new state. */
        std::function<void (bool)> onExpand;

      private:
        /** Sets the feed's mode. Off disables the expand button and closes
            the large view. */
        void setMode (ScopeMode mode);

        juce::ValueTree& pluginState;
        ScopeView view;
        juce::ComboBox modeBox;
        GlyphButton expandButton;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeStrip)
    };

    /** The large scope, with its rate selector, Freeze and a close button.
        Rate and Freeze are editor settings in the plugin state, not
        parameters; they act on the feed, so on the strip as well. */
    class ScopeSection : public Section
    {
      public:
        ScopeSection (ScopeFeed& feed, juce::ValueTree& pluginState);

        /** Reads freeze and rate from the state again, e.g. after a state load. */
        void refresh();

        void resized() override;

        ScopeView& getScopeView() noexcept { return scope; }
        juce::TextButton& getFreezeButton() noexcept { return freezeButton; }
        juce::ComboBox& getRateBox() noexcept { return rateBox; }
        juce::Button& getCloseButton() noexcept { return closeButton; }

        std::function<void()> onClose;

      private:
        juce::ValueTree& pluginState;
        ScopeView scope;
        juce::TextButton freezeButton { "Freeze" };
        juce::ComboBox rateBox;
        GlyphButton closeButton;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeSection)
    };

    /** The preset row and the randomiser, then input, the fit, Peak Cut,
        mix and output in signal order, then the scope strip. */
    class GlobalSection : public Section
    {
      public:
        GlobalSection (PluginProcessor& processor, OverlayHost& overlayHost, ScopeFeed& feed, juce::Component& popupParent);
        void resized() override;

        PresetBar& getPresetBar() noexcept { return presetBar; }
        RandomControls& getRandomControls() noexcept { return random; }
        ScopeStrip& getScopeStrip() noexcept { return strip; }

      private:
        PresetBar presetBar;
        RandomControls random;
        Knob input, preFilter, degree, window, peakCut, mix, output;
        ScopeStrip strip;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlobalSection)
    };

    /** After the slots, in signal order: the eval shaper on the sum of the
        slots, the total shaper after the mix, and the hard clip. */
    class ToneSection : public Section
    {
      public:
        explicit ToneSection (Apvts& apvts);
        void paint (juce::Graphics&) override;
        void resized() override;

      private:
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

    /** Glide with the note light and the two LFOs on the first row, the two
        envelopes on the second. An LFO shows its Rate knob with Sync off and
        its Division with Sync on, in the same place. */
    class ModulationSection : public Section
    {
      public:
        ModulationSection (Apvts& apvts, NoteLight::Counter noteOnCount);
        void paint (juce::Graphics&) override;
        void resized() override;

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

        juce::Rectangle<int> noteCaption, lfo1Caption, lfo2Caption, env1Caption, env2Caption;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulationSection)
    };
}
