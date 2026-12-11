/*  Wave Rider — Catch2 main for the test binary
    Copyright (C) 2026 Hedde Bosman
    Based on the Pamplejuce template, Copyright (c) 2022 Sudara Williams (MIT).
    SPDX-License-Identifier: GPL-3.0-or-later
*/

// All test files are included in the executable via the Glob in CMakeLists.txt

#include "juce_gui_basics/juce_gui_basics.h"
#include <catch2/catch_session.hpp>
#include <ui/WheelSteps.h>

int main (int argc, char* argv[])
{
    // This lets us use JUCE's MessageManager without leaking.
    // PluginProcessor might need this if you use the APVTS for example.
    // You'll also need it for tests that rely on juce::Graphics, juce::Timer, etc.
    // It's nicer DX when placed here vs. manually in Catch2 SECTIONs
    juce::ScopedJuceInitialiser_GUI gui;

    // The tests use the default wheel steps, whatever the user's steps file says.
    ui::wheel::stepsFileEnabled = false;

    const int result = Catch::Session().run (argc, argv);

    return result;
}
#include <catch2/catch_test_macros.hpp>
