/*  Wave Rider — the one-time hint on how to get MIDI notes into the plugin
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <juce_core/juce_core.h>

#include <memory>

/*  Some hosts make it hard to send notes to an audio effect. In those, the
    editor shows the routing steps once, the first time it opens. "Got it"
    stores a flag per host in a per-user settings file, so the hint never
    comes back on that machine.

    The host and the flags sit behind Services, so the tests can fake both.
*/
namespace ui::routingHint
{
    enum class Host {
        other, // no hint
        abletonLive,
        logic,
        flStudio
    };

    class Services
    {
      public:
        virtual ~Services() = default;

        virtual Host getHost() const = 0;
        virtual bool isDismissed (Host host) const = 0;
        virtual void dismiss (Host host) = 0;
    };

    /** The real host (juce::PluginHostType) and the flags in the user's
        application data folder. The settings file is only opened for a
        host that has a hint. */
    std::unique_ptr<Services> createDefaultServices();

    /** True if the host has a hint and it was not dismissed yet. */
    bool shouldShow (const Services& services);

    /** The hint's title and text for a host; empty for Host::other. */
    juce::String getTitle (Host host);
    juce::String getSteps (Host host);

    /** The plugin's per-user settings folder: ~/.config/Wave Rider on Linux,
        ~/Library/Application Support/Wave Rider on macOS (inside the
        container for the AUv3), %APPDATA%\Wave Rider on Windows. */
    juce::File getSettingsFolder();

    /** The key of a host's flag in the settings file. Never change. */
    juce::String getFlagKey (Host host);
}
