/*  Wave Rider — writes the README screenshot
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <PluginEditor.h>
#include <PluginProcessor.h>
#include <catch2/catch_test_macros.hpp>
#include <presets/PresetState.h>
#include <ui/MainPanel.h>
#include <ui/ScopeView.h>

#include <array>
#include <cmath>

namespace
{
    template <typename T>
    T* findChild (juce::Component& root)
    {
        if (auto* match = dynamic_cast<T*> (&root))
            return match;

        for (auto* child : root.getChildren())
            if (auto* found = findChild<T> (*child))
                return found;

        return nullptr;
    }
}

/*  Writes docs/images/wave-rider.png: the editor at its layout size, drawn at
    2x, with the factory preset Tidal Flange playing a sawtooth chord. Run it
    from the repository root:

      ./build/Tests "[.screenshot]" */
TEST_CASE ("Write the README screenshot", "[.screenshot]")
{
    const auto target = juce::File::getCurrentWorkingDirectory().getChildFile ("docs/images/wave-rider.png");
    INFO ("Run from the repository root: " << target.getFullPathName());
    REQUIRE (target.getParentDirectory().getParentDirectory().isDirectory());
    REQUIRE (target.getParentDirectory().createDirectory());

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;

    PluginProcessor plugin;

    // Before prepareToPlay, so the load applies at once, without the dip.
    REQUIRE (plugin.currentPreset.load (presets::Identity::factory ("Tidal Flange")));
    REQUIRE_FALSE (plugin.currentPreset.isLoadPending());

    auto* editor = plugin.createEditorIfNeeded();
    REQUIRE (editor != nullptr);
    editor->setSize (ui::MainPanel::width, ui::MainPanel::height);

    auto* scope = findChild<ui::ScopeView> (*editor);
    REQUIRE (scope != nullptr);

    plugin.prepareToPlay (sampleRate, blockSize);

    // A minor chord of naive sawtooths, and a held MIDI note.
    constexpr std::array<double, 3> frequencies { 110.0, 130.81, 164.81 };
    std::array<double, 3> phases {};
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);

    // About 1 s of audio, in steps of the scope's frame rate. The scope
    // fetches after each step, so its view settles as it does on screen.
    const auto blocksPerFrame = (int) std::ceil (sampleRate / ScopeCapture::maxRateHz / blockSize);

    for (int frame = 0; frame < 30; ++frame)
    {
        for (int b = 0; b < blocksPerFrame; ++b)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                float x = 0.0f;

                for (size_t v = 0; v < frequencies.size(); ++v)
                {
                    x += 0.2f * (float) (2.0 * phases[v] - 1.0);
                    phases[v] += frequencies[v] / sampleRate;
                    phases[v] -= std::floor (phases[v]);
                }

                buffer.setSample (0, i, x);
                buffer.setSample (1, i, x);
            }

            plugin.processBlock (buffer, midi);
            midi.clear();
        }

        scope->update();
    }

    REQUIRE (scope->getSnapshot() != nullptr);

    // Let the controls catch up with the preset's values.
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    target.deleteFile();
    juce::FileOutputStream stream (target);
    REQUIRE (stream.openedOk());
    juce::PNGImageFormat png;
    REQUIRE (png.writeImageToStream (image, stream));

    plugin.editorBeingDeleted (editor);
    delete editor;
    plugin.releaseResources();
}
