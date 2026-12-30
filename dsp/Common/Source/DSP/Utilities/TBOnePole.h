// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace Tweakbench {

inline bool isOnePoleReferenceSampleRate(double sampleRate) noexcept
{
    constexpr double referenceSampleRate = 44100.0f;
    return std::isfinite(sampleRate)
        && std::abs(sampleRate - referenceSampleRate)
            <= std::numeric_limits<double>::epsilon() * referenceSampleRate;
}

inline float rateMatchOnePoleCoefficient(float referenceCoefficient,
                                         double sampleRate) noexcept
{
    const float coefficient = std::clamp(referenceCoefficient, 0.0f, 1.0f);
    constexpr double referenceSampleRate = 44100.0f;

    if (!std::isfinite(sampleRate) || sampleRate <= 0.0f
        || isOnePoleReferenceSampleRate(sampleRate)
        || coefficient <= 0.0f
        || coefficient >= 1.0f)
    {
        return coefficient;
    }

    const double complement = 1.0f - static_cast<double>(coefficient);
    const double exponent = referenceSampleRate / sampleRate;
    return std::clamp(static_cast<float>(1.0f - std::pow(complement, exponent)),
                      0.0f, 1.0f);
}

} // namespace Tweakbench
