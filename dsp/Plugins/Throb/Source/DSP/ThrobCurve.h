// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../ThrobShapes.h"

namespace Throb
{

/**
 * Segments steeper than this are treated as edges rather than slopes: the
 * curve holds the earlier point and jumps at the later one. A table point is
 * 1/128 of the cycle, so at a 4-bar cycle a linearly interpolated gate edge
 * would smear across 60 ms; holding keeps every drawn edge exactly as sharp
 * as the SMOOTH control says, at any cycle length.
 */
inline constexpr float kEdgeThreshold = 0.35f;

/**
 * Read the curve at a phase in [0, 1).
 *
 * looping: the last point interpolates back round to the first.
 * one-shot: the curve clamps at its last point, which is also the level a
 * triggered Throb rests at between triggers.
 */
inline float evaluateCurve(const CurveTable& table, double phase, bool looping) noexcept
{
    if (!(phase > 0.0f))
        phase = 0.0f;

    const double position = phase * static_cast<double>(kNumPoints);
    int index0 = static_cast<int>(position);
    const float fraction = static_cast<float>(position - static_cast<double>(index0));

    int index1 = 0;
    if (looping)
    {
        index0 &= (kNumPoints - 1);
        index1 = (index0 + 1) & (kNumPoints - 1);
    }
    else
    {
        if (index0 >= kNumPoints - 1)
            return table[static_cast<size_t>(kNumPoints - 1)];
        index1 = index0 + 1;
    }

    const float value0 = table[static_cast<size_t>(index0)];
    const float value1 = table[static_cast<size_t>(index1)];
    if (std::abs(value1 - value0) > kEdgeThreshold)
        return value0;

    return value0 + fraction * (value1 - value0);
}

/** The level a triggered (one-shot) curve holds when it is not playing. */
inline float restLevel(const CurveTable& table) noexcept
{
    return table[static_cast<size_t>(kNumPoints - 1)];
}

} // namespace Throb
