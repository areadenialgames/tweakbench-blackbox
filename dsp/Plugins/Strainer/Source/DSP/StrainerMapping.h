// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>

namespace Tweakbench::StrainerMapping
{

/** What one knob position asks of the filter. */
struct FilterSettings
{
    float cutoffHz;
    float resonance;
    float outputGain;
};

inline FilterSettings mapSift(float sift, double sampleRate, bool legacy) noexcept
{
    // Sift controls: cutoff (20kHz down to 80Hz) and resonance (0 to 0.45).
    const float cutoff = 20000.0f * std::pow(0.004f, sift);
    const float resonance = sift * 0.45f;

    if (legacy)
        return { cutoff, resonance, 1.0f };

    constexpr double pi = 3.14159265358979323846f;
    constexpr double fourPoleMinus3dBFactor = 0.43496681f;
    const double fc = std::min(static_cast<double>(std::max(20.0f, std::min(20000.0f, cutoff))) / sampleRate, 0.45f);
    const double p = fc * (1.8f - 0.8f * fc);
    const double k = 2.0f * std::sin(fc * pi * 0.5f) - 1.0f;
    const double g = (1.0f + k) / (1.0f - k);
    const double accurateCutoff = sampleRate / pi * std::atan(fourPoleMinus3dBFactor * g);
    const double stageGain = 2.0f * p / (1.0f + k);
    const double loopGain = stageGain * stageGain * stageGain * stageGain;

    return { static_cast<float>(accurateCutoff),
             static_cast<float>(resonance * loopGain),
             static_cast<float>(loopGain) };
}

} // namespace Tweakbench::StrainerMapping
