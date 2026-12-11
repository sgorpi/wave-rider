/*  Wave Rider — the one-time hint on how to get MIDI notes into the plugin
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "RoutingHint.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace ui::routingHint
{
    namespace
    {
        Host detectHost()
        {
            const juce::PluginHostType hostType;

            if (hostType.isAbletonLive())
                return Host::abletonLive;

            if (hostType.isLogic())
                return Host::logic;

            if (hostType.isFruityLoops())
                return Host::flStudio;

            return Host::other;
        }

        class DefaultServices final : public Services
        {
          public:
            Host getHost() const override { return host; }

            bool isDismissed (Host h) const override
            {
                auto* settings = getFile();
                return settings == nullptr || settings->getBoolValue (getFlagKey (h), false);
            }

            void dismiss (Host h) override
            {
                if (auto* settings = getFile())
                {
                    settings->setValue (getFlagKey (h), true);
                    settings->saveIfNeeded();
                }
            }

          private:
            juce::PropertiesFile* getFile() const
            {
                if (file == nullptr)
                {
                    // The file is named here: on Linux, JUCE's own choice of
                    // folder would be ~/Wave Rider.
                    juce::PropertiesFile::Options options;
                    options.applicationName = "Wave Rider";
                    options.osxLibrarySubFolder = "Application Support";
                    file = std::make_unique<juce::PropertiesFile> (getSettingsFolder().getChildFile ("Wave Rider.settings"), options);
                }

                return file.get();
            }

            const Host host = detectHost();
            mutable std::unique_ptr<juce::PropertiesFile> file;
        };
    }

    juce::File getSettingsFolder()
    {
#if JUCE_MAC || JUCE_IOS
        return juce::File ("~/Library/Application Support/Wave Rider");
#else
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Wave Rider");
#endif
    }

    std::unique_ptr<Services> createDefaultServices()
    {
        return std::make_unique<DefaultServices>();
    }

    bool shouldShow (const Services& services)
    {
        const auto host = services.getHost();
        return host != Host::other && !services.isDismissed (host);
    }

    juce::String getTitle (Host host)
    {
        switch (host)
        {
            case Host::abletonLive:
                return "Playing notes into Wave Rider in Live";
            case Host::logic:
                return "Playing notes into Wave Rider in Logic";
            case Host::flStudio:
                return "Playing notes into Wave Rider in FL Studio";
            case Host::other:
                break;
        }

        return {};
    }

    juce::String getSteps (Host host)
    {
        const juce::String intro = "Wave Rider works as a plain effect. MIDI notes add the Note mode, the envelopes and the LFO restarts.\n\n";

        switch (host)
        {
            case Host::abletonLive:
                return intro
                       + "Live does not send MIDI to audio effects in the usual way:\n"
                         "1. Put Wave Rider as the first effect on its own audio track, and send the sound to process to that track.\n"
                         "2. On a MIDI track, set \"MIDI To\" to that audio track, and choose Wave Rider in the box below it.";

            case Host::logic:
                return intro
                       + "Logic sends notes only to MIDI-controlled effects:\n"
                         "1. On an instrument track, load Wave Rider in the instrument slot, under AU MIDI-controlled Effects.\n"
                         "2. Choose the audio to process in the Side Chain menu at the top of the plugin window.\n"
                         "3. Play or record the notes on that track.";

            case Host::flStudio:
                return intro
                       + "FL Studio sends notes to an effect through a MIDI port:\n"
                         "1. In the plugin wrapper's settings (the gear icon), set a MIDI input port.\n"
                         "2. Add a MIDI Out channel, set its port to the same number, and play the notes there.";

            case Host::other:
                break;
        }

        return {};
    }

    juce::String getFlagKey (Host host)
    {
        switch (host)
        {
            case Host::abletonLive:
                return "routingHintDismissed.abletonLive";
            case Host::logic:
                return "routingHintDismissed.logic";
            case Host::flStudio:
                return "routingHintDismissed.flStudio";
            case Host::other:
                break;
        }

        return {};
    }
}
