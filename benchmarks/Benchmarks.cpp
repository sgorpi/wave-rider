/*  Wave Rider — benchmarks for start-up and block processing
    Copyright (C) 2026 Hedde Bosman
    Based on the Pamplejuce template, Copyright (c) 2022 Sudara Williams (MIT).
    SPDX-License-Identifier: GPL-3.0-or-later
*/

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
