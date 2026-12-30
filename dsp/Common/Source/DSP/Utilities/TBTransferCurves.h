// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>

namespace Tweakbench::TransferCurves
{

/**
 * Identity below the knee, then a C1-continuous rational approach to the
 * ceiling. Preconditions: 0 <= knee < ceiling.
 */
inline float identityKneeLimit(float input, float knee, float ceiling) noexcept
{
    const float magnitude = std::abs(input);
    if (magnitude <= knee)
        return input;

    const float headroom = ceiling - knee;
    const float excess = magnitude - knee;
    // Equivalent to knee + headroom * excess / (headroom + excess), but this
    // form maps finite values and infinity cleanly to the requested ceiling.
    const float limited = ceiling - (headroom * headroom) / (headroom + excess);
    return std::copysign(limited, input);
}

/**
 * Odd-symmetric tape saturation with a cubic core and exponential tails.
 * Value and first derivative match at +/-1; the tails approach +/-1.
 */
inline float tapeSaturation(float input) noexcept
{
    // Preserve the old curve's finite result for infinite input. NaN continues
    // to propagate through the arithmetic below.
    if (std::isinf(input))
        return std::copysign(1.0f, input);

    if (input > 1.0f)
        return 1.0f - (input * std::exp(1.0f - input)) / 3.0f;
    if (input < -1.0f)
        return -1.0f - (input * std::exp(1.0f + input)) / 3.0f;

    return input - (input * input * input) / 3.0f;
}

/**
 * Cubic soft knee into a hard ceiling. The cubic reaches +/-1 with zero slope,
 * so clamping beyond the knee is monotonic and C1-continuous.
 */
inline float cubicHardClip(float input) noexcept
{
    if (input > 1.0f)
        return 1.0f;
    if (input < -1.0f)
        return -1.0f;

    return input * (1.5f - 0.5f * input * input);
}

} // namespace Tweakbench::TransferCurves
