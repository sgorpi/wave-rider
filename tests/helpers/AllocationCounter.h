/*  Wave Rider — counts heap allocations in tests
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

/*  Counts heap allocations made by the calling thread while an instance is
    alive. Works through replaced global operator new / new[] in
    AllocationCounter.cpp, so it sees std::vector, juce::String and so on, but
    not direct malloc calls or over-aligned allocations.

        AllocationCounter counter;
        thing.process();
        CHECK (counter.count() == 0);

    Keep Catch2 assertions out of the counted region; they allocate.
*/
class AllocationCounter
{
public:
    AllocationCounter() noexcept;
    ~AllocationCounter() noexcept;

    int count() const noexcept;

private:
    int countAtStart;
};
