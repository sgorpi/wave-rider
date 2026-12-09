/*  Wave Rider — tests for the degree crossfade
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <catch2/catch_test_macros.hpp>
#include <dsp/DegreeFade.h>

#include <vector>

namespace
{
    bool isSteady (const DegreeMix& m, int degree)
    {
        return m.from == degree && m.to == degree && m.mix == 1.0;
    }
}

TEST_CASE ("The degree fade starts steady", "[degreefade]")
{
    DegreeFade fade;
    fade.prepare (4);
    fade.snap (5);

    CHECK (fade.getTarget() == 5);

    for (int i = 0; i < 10; ++i)
        CHECK (isSteady (fade.advance(), 5));
}

TEST_CASE ("A new degree ramps in over the fade", "[degreefade]")
{
    DegreeFade fade;
    fade.prepare (4);
    fade.snap (2);
    fade.setTarget (5);

    CHECK (fade.getTarget() == 5);

    // The mix is taken before the step, so the first sample is all `from`.
    const std::vector<double> expected { 0.0, 0.25, 0.5, 0.75, 1.0, 1.0 };

    for (const auto mix : expected)
    {
        const auto m = fade.advance();
        CHECK (m.from == 2);
        CHECK (m.to == 5);
        CHECK (m.mix == mix);
    }
}

TEST_CASE ("A degree change during a fade waits for it to end", "[degreefade]")
{
    DegreeFade fade;
    fade.prepare (4);
    fade.snap (2);
    fade.setTarget (5);
    fade.advance();

    fade.setTarget (7);
    CHECK (fade.getTarget() == 5);

    for (int i = 0; i < 3; ++i)
        CHECK (fade.advance().to == 5);

    // The fade has ended: the change is taken now, from 5.
    fade.setTarget (7);
    const auto m = fade.advance();
    CHECK (m.from == 5);
    CHECK (m.to == 7);
    CHECK (m.mix == 0.0);
}

TEST_CASE ("The same degree starts no fade", "[degreefade]")
{
    DegreeFade fade;
    fade.prepare (4);
    fade.snap (3);
    fade.setTarget (3);

    CHECK (isSteady (fade.advance(), 3));
}

TEST_CASE ("Snap ends a fade", "[degreefade]")
{
    DegreeFade fade;
    fade.prepare (4);
    fade.snap (2);
    fade.setTarget (5);
    fade.advance();

    fade.snap (8);
    CHECK (fade.getTarget() == 8);
    CHECK (isSteady (fade.advance(), 8));

    // No fade is left that would hold back a new change.
    fade.setTarget (1);
    CHECK (fade.getTarget() == 1);
}

TEST_CASE ("The fade is at least one sample", "[degreefade]")
{
    DegreeFade fade;
    fade.prepare (0);
    fade.snap (2);
    fade.setTarget (5);

    CHECK (fade.advance().mix == 0.0);

    const auto next = fade.advance();
    CHECK (next.to == 5);
    CHECK (next.mix == 1.0);
}

TEST_CASE ("Blend is exact at the ends and evaluates only what it needs", "[degreefade]")
{
    std::vector<int> calls;
    const auto valueAt = [&calls] (int degree) {
        calls.push_back (degree);
        return 0.1 * degree;
    };

    SECTION ("steady: `to` only, exactly")
    {
        CHECK (DegreeMix::steady (3).blend (valueAt) == 0.1 * 3);
        CHECK (calls == std::vector<int> { 3 });
    }

    SECTION ("mix 1 with two degrees: `to` only, exactly")
    {
        CHECK (DegreeMix { 2, 7, 1.0 }.blend (valueAt) == 0.1 * 7);
        CHECK (calls == std::vector<int> { 7 });
    }

    SECTION ("mix 0: exactly `from`, `to` first")
    {
        CHECK (DegreeMix { 2, 7, 0.0 }.blend (valueAt) == 0.1 * 2);
        CHECK (calls == std::vector<int> { 7, 2 });
    }

    SECTION ("halfway: from + mix (to - from)")
    {
        const double from = 0.1 * 2, to = 0.1 * 7;
        CHECK (DegreeMix { 2, 7, 0.5 }.blend (valueAt) == from + 0.5 * (to - from));
        CHECK (calls == std::vector<int> { 7, 2 });
    }
}
