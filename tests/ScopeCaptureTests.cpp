/*  Wave Rider — tests for the scope's capture timing
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <dsp/ScopeCapture.h>

#include <memory>
#include <vector>

// The scope's capture on its own, docs/architecture.md "Scope data". The
// input is a ramp: each sample's value is its index, so a snapshot shows
// exactly which samples it holds.

namespace
{
    struct Published
    {
        int at = 0; // the sample after which it was fetched
        int captured = 0; // the sample the moment was taken at
        int numSamples = 0;
        int futureSamples = 0;
        int atCapture = 0; // inputAt (0)
        int newest = 0; // inputAt (futureSamples)
        int oldest = 0; // the first sample
        bool contiguous = false; // every sample one step after the one before
        double sampleRate = 0.0;
    };

    // Drives the module as the processor does: beginBlock per block,
    // pushInput every sample, then advance while active.
    class Rig
    {
      public:
        explicit Rig (double rate, int block = 512)
            : blockSize (block)
        {
            scope->prepare (rate);
        }

        void run (int numSamples)
        {
            for (int done = 0; done < numSamples;)
            {
                scope->beginBlock();

                for (const auto end = std::min (numSamples, done + blockSize); done < end; ++done)
                    step();

                if (fetchPerBlock)
                    fetch();
            }
        }

        std::unique_ptr<ScopeCapture> scope = std::make_unique<ScopeCapture>(); // too large for the stack
        std::vector<int> taken; // the samples moments were taken at
        std::vector<Published> published;
        bool fetchPerBlock = false; // else after every sample

      private:
        void step()
        {
            const auto now = next++;
            scope->pushInput ((float) now);

            if (scope->isActive())
                scope->advance ([&] (ScopeMoment& moment) {
                    moment.coefficients[0] = (double) now;
                    taken.push_back (now);
                });

            if (! fetchPerBlock)
                fetch();
        }

        void fetch()
        {
            auto& exchange = scope->getExchange();

            if (! exchange.fetch())
                return;

            const auto& snapshot = exchange.getReadBuffer();
            Published p;
            p.at = next - 1;
            p.captured = (int) snapshot.coefficients[0];
            p.numSamples = snapshot.numSamples;
            p.futureSamples = snapshot.getFutureSamples();
            p.atCapture = (int) snapshot.inputAt (0);
            p.newest = (int) snapshot.inputAt (snapshot.getFutureSamples());
            p.oldest = (int) snapshot.samples[0];
            p.sampleRate = snapshot.sampleRate;
            p.contiguous = true;

            for (int i = 1; i < snapshot.numSamples; ++i)
                if (! juce::exactlyEqual (snapshot.samples[(size_t) i] - snapshot.samples[(size_t) i - 1], 1.0f))
                    p.contiguous = false;

            published.push_back (p);
        }

        int blockSize;
        int next = 0;
    };
}

TEST_CASE ("The scope captures nothing without a viewer", "[scope]")
{
    Rig rig (48000.0);
    rig.run (20 * 512);
    CHECK (rig.taken.empty());
    CHECK (rig.published.empty());

    rig.scope->addViewer();
    rig.run (20 * 512);
    CHECK_FALSE (rig.published.empty());

    SECTION ("nothing after the last viewer left")
    {
        rig.scope->removeViewer();
        rig.published.clear();
        rig.taken.clear();
        rig.run (20 * 512);
        CHECK (rig.taken.empty());
        CHECK (rig.published.empty());
    }
}

TEST_CASE ("The scope takes no more than the maximum rate", "[scope]")
{
    constexpr double sampleRate = 48000.0;
    Rig rig (sampleRate);
    rig.scope->addViewer();

    SECTION ("one moment every sampleRate / maxRateHz samples")
    {
        // The first moment is the first sample with a viewer. The countdown
        // starts on that sample, so the first interval is one sample short.
        rig.run ((int) sampleRate);
        REQUIRE (rig.taken.size() == 31);
        CHECK (rig.taken[0] == 0);
        CHECK (rig.taken[1] == 1599);

        for (size_t i = 2; i < rig.taken.size(); ++i)
            CHECK (rig.taken[i] - rig.taken[i - 1] == 1600);
    }

    SECTION ("fetched once per block, for a second")
    {
        rig.fetchPerBlock = true;
        rig.run (20 * 512);
        rig.published.clear();

        const auto numBlocks = (int) sampleRate / 512;
        rig.run (numBlocks * 512);
        const auto fetched = (int) rig.published.size();

        CHECK (fetched >= 25);
        CHECK (fetched <= (int) ScopeCapture::maxRateHz + 1);
    }
}

TEST_CASE ("The scope publishes each moment with the input after it", "[scope]")
{
    SECTION ("48 kHz: 150 ms of input, 50 ms of it after the moment")
    {
        Rig rig (48000.0);
        rig.scope->addViewer();
        rig.run (20 * 512);
        REQUIRE_FALSE (rig.published.empty());

        for (const auto& p : rig.published)
        {
            CHECK (p.numSamples == 7200);
            CHECK (p.futureSamples == 2400);
            CHECK (p.numSamples - 1 - p.futureSamples == 4799);
            CHECK (juce::exactlyEqual (p.sampleRate, 48000.0));
        }
    }

    SECTION ("at any rate")
    {
        const auto sampleRate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
        INFO (sampleRate);

        const auto futureSamples = juce::roundToInt (ScopeCapture::futureSeconds * sampleRate);
        const auto historySamples = (int) std::ceil (ScopeCapture::historySeconds * sampleRate);

        // The ring is full before the viewer comes, so every snapshot is all ramp.
        Rig rig (sampleRate);
        rig.run (historySamples);
        rig.scope->addViewer();
        rig.run ((int) sampleRate / 2);
        const auto last = historySamples + (int) sampleRate / 2 - 1;

        // Every moment taken long enough ago was published, in order.
        size_t due = 0;

        for (const auto at : rig.taken)
            if (at + futureSamples <= last)
                ++due;

        REQUIRE (rig.published.size() == due);

        for (size_t i = 0; i < rig.published.size(); ++i)
        {
            const auto& p = rig.published[i];
            CHECK (p.captured == rig.taken[i]);
            CHECK (p.at - p.captured == futureSamples); // published futureSeconds later
            CHECK (p.futureSamples == futureSamples);
            CHECK (p.numSamples == historySamples);
            CHECK (p.atCapture == p.captured); // the input at the moment
            CHECK (p.newest == p.at); // and up to the publishing sample
            CHECK (p.contiguous);
        }
    }
}

TEST_CASE ("A scope that opens has the history from before", "[scope]")
{
    Rig rig (48000.0);
    rig.run (10000);

    rig.scope->addViewer();
    rig.run (2401);

    REQUIRE (rig.published.size() == 1);
    const auto& p = rig.published.front();
    CHECK (p.captured == 10000);
    CHECK (p.contiguous);
    CHECK (p.newest == 12400);
    CHECK (p.oldest == 12400 - 7199); // from before the viewer
}

TEST_CASE ("A scope that opens again starts afresh", "[scope]")
{
    Rig rig (48000.0);
    rig.scope->addViewer();
    rig.run (4 * 512); // two moments, not yet published
    REQUIRE (rig.taken == std::vector<int> { 0, 1599 });
    REQUIRE (rig.published.empty());

    rig.scope->removeViewer();
    rig.run (10 * 512);
    CHECK (rig.published.empty());

    rig.scope->addViewer();
    rig.taken.clear();
    rig.run (8 * 512);

    // The first moment is the first sample with the viewer back; the
    // moments from before are dropped.
    REQUIRE_FALSE (rig.taken.empty());
    CHECK (rig.taken.front() == 14 * 512);
    REQUIRE_FALSE (rig.published.empty());
    CHECK (rig.published.front().captured == 14 * 512);
    CHECK (rig.published.front().at == 14 * 512 + 2400);
}

TEST_CASE ("The scope's FIFO holds every waiting moment", "[scope]")
{
    // The FIFO never fills with these constants: moments are at least
    // sampleRate / maxRateHz apart and wait futureSeconds. Its worst case is
    // a moment every sample, at a sample rate so low that the interval
    // rounds to one.
    Rig rig (40.0, 8);
    rig.scope->addViewer();
    rig.run (100);

    REQUIRE (rig.taken.size() == 100);
    REQUIRE (rig.published.size() == 98);

    for (size_t i = 0; i < rig.published.size(); ++i)
    {
        CHECK (rig.published[i].captured == (int) i);
        CHECK (rig.published[i].at - rig.published[i].captured == 2);
    }
}
