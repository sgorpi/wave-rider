/*  Wave Rider — counts heap allocations in tests
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "AllocationCounter.h"

#include <cstdlib>
#include <new>

namespace
{
    thread_local int allocationsOnThisThread = 0;

    void* countedAllocate (std::size_t size)
    {
        ++allocationsOnThisThread;

        if (auto* p = std::malloc (size != 0 ? size : 1))
            return p;

        throw std::bad_alloc();
    }
}

AllocationCounter::AllocationCounter() noexcept : countAtStart (allocationsOnThisThread) {}
AllocationCounter::~AllocationCounter() noexcept = default;

int AllocationCounter::count() const noexcept { return allocationsOnThisThread - countAtStart; }

// Replacements for the whole test binary. The nothrow forms forward to these
// by default; the over-aligned forms keep their own matching new/delete pair.
void* operator new (std::size_t size) { return countedAllocate (size); }
void* operator new[] (std::size_t size) { return countedAllocate (size); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
