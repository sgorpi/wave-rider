/*  Wave Rider — whole-sample delay for the dry path
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

/*  A plain whole-sample delay for the dry path, so that dry and wet stay
    aligned at every Lookback setting. A delay of 0 returns the sample that
    was just pushed, unchanged.
*/
class SampleDelay
{
public:
    void prepare (int maxDelaySamples)
    {
        buffer.assign ((size_t) (std::max (0, maxDelaySamples) + 1), 0.0f);
        writeIndex = 0;
    }

    void clear() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
    }

    /** Stores `in` and returns the sample from `delaySamples` ago
        (0 .. maxDelaySamples). */
    float process (float in, int delaySamples) noexcept
    {
        const int size = (int) buffer.size();
        buffer[(size_t) writeIndex] = in;

        int readIndex = writeIndex - delaySamples;

        if (readIndex < 0)
            readIndex += size;

        if (++writeIndex >= size)
            writeIndex = 0;

        return buffer[(size_t) readIndex];
    }

private:
    std::vector<float> buffer { 0.0f };
    int writeIndex = 0;
};
