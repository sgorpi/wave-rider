/*  Wave Rider — benchmarks for start-up, block processing and the scope's response
    Copyright (C) 2026 Hedde Bosman
    Based on the Pamplejuce template, Copyright (c) 2022 Sudara Williams (MIT).
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <dsp/WetResponse.h>

TEST_CASE ("Boot performance")
{
    BENCHMARK_ADVANCED ("Processor constructor")
    (Catch::Benchmark::Chronometer meter)
    {
        std::vector<Catch::Benchmark::storage_for<PluginProcessor>> storage (size_t (meter.runs()));
        meter.measure ([&] (int i) { storage[(size_t) i].construct(); });
    };

    BENCHMARK_ADVANCED ("Processor destructor")
    (Catch::Benchmark::Chronometer meter)
    {
        std::vector<Catch::Benchmark::destructable_object<PluginProcessor>> storage (size_t (meter.runs()));
        for (auto& s : storage)
            s.construct();
        meter.measure ([&] (int i) { storage[(size_t) i].destruct(); });
    };

    BENCHMARK_ADVANCED ("Editor open and close")
    (Catch::Benchmark::Chronometer meter)
    {
        PluginProcessor plugin;

        // due to complex construction logic of the editor, let's measure open/close together
        meter.measure ([&] (int /* i */) {
            auto editor = plugin.createEditorIfNeeded();
            plugin.editorBeingDeleted (editor);
            delete editor;
            return plugin.getActiveEditor();
        });
    };
}

TEST_CASE ("Processing performance")
{
    // One 512-sample stereo block at 48 kHz is 10.67 ms of audio.
    PluginProcessor plugin;

    const auto set = [&plugin] (const juce::String& id, float value) {
        auto* p = plugin.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    };

    set ("polyDegree", 8.0f);
    set ("lfo1RateHz", 5.0f);

    // Both shapers working, with the costliest type (Bias: three tanh per
    // sample), and the hard clip.
    set ("evalDriveDb", 18.0f);
    set ("evalGrit", 50.0f);
    set ("totalDriveDb", 12.0f);
    set ("totalGrit", 50.0f);
    set ("hardClipOn", 1.0f);

    for (int n = 1; n <= 4; ++n)
    {
        const auto id = "slot" + juce::String (n);
        set (id + "On", 1.0f);
        set (id + "PosMs", 0.5f * (float) n);
        set (id + "InjectMs", 10.0f + (float) n);
        set (id + "InjectLfo1Depth", 15.0f);
    }

    plugin.prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::Random random (1);
    juce::MidiBuffer midi;

    BENCHMARK_ADVANCED ("processBlock, 512 stereo samples, four slots with inject modulation, both shapers")
    (Catch::Benchmark::Chronometer meter)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buffer.setSample (ch, i, random.nextFloat() - 0.5f);

        meter.measure ([&] { plugin.processBlock (buffer, midi); });
    };
}

TEST_CASE ("Scope response performance")
{
    // The Response view rebuilds its basis when the window changes, and
    // computes the curves on every frame.
    ScopeMoment moment;
    moment.degree = 8;

    for (size_t n = 0; n < moment.slots.size(); ++n)
        moment.slots[n] = { true, 20.0 * (double) n, 10.0 * (double) n, 1.0, 0.0, 40.0, 0.0, 40.0 };

    for (const auto window : { 2400, 9600 }) // 50 ms at 48 and 192 kHz
    {
        BENCHMARK_ADVANCED ("WetResponse::prepare, window " + std::to_string (window)) (Catch::Benchmark::Chronometer meter)
        {
            std::vector<WetResponse> responses ((size_t) meter.runs());
            meter.measure ([&] (int i) { responses[(size_t) i].prepare (192000.0, window); });
        };
    }

    WetResponse response;
    response.prepare (48000.0, 2400);
    moment.windowSamples = 2400;

    BENCHMARK ("WetResponse::compute, four slots, degree 8")
    {
        response.compute (moment);
        return response.getHighestDb();
    };
}
