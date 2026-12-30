// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>

namespace Tweakbench {

/** 4-point, third-order Hermite (Catmull-Rom) interpolation.

    Evaluates the cubic through x0 and x1 at `frac` in [0, 1), using xm1 and
    x2 as the neighbouring points that set the end-point slopes. frac = 0
    returns x0 exactly; frac = 1 returns x1 exactly.

    The coefficient form and evaluation order are the ones TBTapeDelay and
    TBDattorroReverb have always used; keep them as-is so hoisted callers stay
    bit-identical.
 */
inline float hermite4(float xm1, float x0, float x1, float x2, float frac) noexcept
{
    const float c0 = x0;
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);

    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

/** Wraps any integer index into [0, size) for a circular buffer. Handles
    negative indices (i = -1 reads the last element). `size` must be > 0. */
inline size_t wrapCircularIndex(int index, int size) noexcept
{
    return static_cast<size_t>((index % size + size) % size);
}

/** Hermite read of a circular buffer at a fractional position.

    `readPos` is an absolute (already wrapped or not) position in samples;
    the integer part selects x0 and the fractional part is the interpolation
    fraction. The four taps xm1..x2 are fetched with wrap-around, so the read
    is safe anywhere in the buffer, including within two samples of either
    end. `size` must be at least 4.
 */
inline float readHermiteCircular(const float* data, int size, float readPos) noexcept
{
    const int idx0 = static_cast<int>(readPos);
    const float frac = readPos - static_cast<float>(idx0);

    const float xm1 = data[wrapCircularIndex(idx0 - 1, size)];
    const float x0  = data[wrapCircularIndex(idx0, size)];
    const float x1  = data[wrapCircularIndex(idx0 + 1, size)];
    const float x2  = data[wrapCircularIndex(idx0 + 2, size)];

    return hermite4(xm1, x0, x1, x2, frac);
}

/** Hermite read of a non-circular sample at integer index `pos0` plus
    `frac`, clamping the outer taps to the sample's edges: xm1 is clamped to
    index 0 and x1/x2 to index `length - 1`. Callers guarantee
    0 <= pos0 < length. */
inline float readHermiteClamped(const float* data, int length, int pos0, float frac) noexcept
{
    const int last = length - 1;
    const int im1 = pos0 > 0 ? pos0 - 1 : 0;
    const int i1 = pos0 + 1 < last ? pos0 + 1 : last;
    const int i2 = pos0 + 2 < last ? pos0 + 2 : last;

    return hermite4(data[im1], data[pos0], data[i1], data[i2], frac);
}

} // namespace Tweakbench
