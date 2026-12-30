// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include "TBMultiModeFilter.h"

#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

namespace FilterRetune {

inline constexpr double pi = M_PI;

//==============================================================================

struct LadderSettings
{
    float cutoffOverFs = 0.0f;       // TBLadderFilter::setCutoffNormalized
    float resonance = 0.0f;          // TBLadderFilter::setResonance
    float bassCompensation = 0.0f;   // TBLadderFilter::setBassCompensation
    float outputGain = 1.0f;
    float thresholdFraction = 0.0f;
};

enum class SelfOscillation
{
    Allow,
    Damped   // stop just short, so a filter with nothing to end it decays
};

inline float legacyOscillationThreshold(float requestHz, double sampleRate) noexcept
{
    constexpr float piF = 3.14159265358979323846f;
    const float clamped = std::max(20.0f, std::min(20000.0f, requestHz));
    const float fc = std::min(clamped / static_cast<float>(std::max(1.0f, sampleRate)), 0.45f);
    const float p = fc * (1.8f - 0.8f * fc);
    const float k = 2.0f * std::sin(fc * piF * 0.5f) - 1.0f;
    const float g = (1.0f + k) / (1.0f - k);
    const float stageGain = 2.0f * p / (1.0f + k);
    const float loopGain = stageGain * stageGain * stageGain * stageGain;
    const float u = g / (g + 1.0f + std::sqrt(2.0f * g + 1.0f));
    const float t = 2.0f * u / (1.0f - u * u);
    const float forward = 1.0f + (t / g) * (t / g);
    return forward * forward / (4.0f * loopGain);
}

inline LadderSettings classicToLadder(float requestHz, float resonance,
                                   float bassCompensation, double sampleRate,
                                   SelfOscillation selfOscillation = SelfOscillation::Allow) noexcept
{
    constexpr float piF = 3.14159265358979323846f;
    constexpr float ladderLoopGainAtMax = 4.1f;   // TBLadderFilter k = 4.1 res at saturation 1
    const float clamped = std::max(20.0f, std::min(20000.0f, requestHz));
    const float fc = std::min(clamped / static_cast<float>(sampleRate), 0.45f);
    const float p = fc * (1.8f - 0.8f * fc);
    const float k = 2.0f * std::sin(fc * piF * 0.5f) - 1.0f;
    const float g = (1.0f + k) / (1.0f - k);
    const float stageGain = 2.0f * p / (1.0f + k);
    const float loopGain = stageGain * stageGain * stageGain * stageGain;

    const float u = g / (g + 1.0f + std::sqrt(2.0f * g + 1.0f));
    const float pole = std::atan(g) / piF;
    const float f180 = 2.0f * std::atan(u) / piF;
    const float threshold = legacyOscillationThreshold(requestHz, sampleRate);

    const float clampedResonance = std::max(0.0f, resonance);
    const float x = clampedResonance / threshold;
    constexpr float kneeLoopGain = 3.8f;            // 4 x at the x = 0.95 knee
    constexpr float ladderStableLoopGain = 3.95f;   // TBLadderFilter oscillates from k = 4
    const float ladderLoop = x < 0.95f
        ? 4.0f * x
        : (selfOscillation == SelfOscillation::Allow
               ? std::min(ladderLoopGainAtMax, kneeLoopGain + (x - 0.95f) * 6.0f)
               : ladderStableLoopGain
                 - (ladderStableLoopGain - kneeLoopGain) / (1.0f + (x - 0.95f) * 6.0f));
    const float ladderResonance = ladderLoop / ladderLoopGainAtMax;
    const float legacyLoop = 4.0f * std::min(clampedResonance, threshold) * loopGain;
    const float outputGain = loopGain * (1.0f + ladderLoop) / (1.0f + legacyLoop);

    LadderSettings s;
    s.cutoffOverFs = pole * std::pow(f180 / pole, std::sqrt(ladderResonance));
    s.resonance = ladderResonance;
    s.bassCompensation = ladderResonance > 0.0f
        ? std::min(1.0f, resonance * bassCompensation / (ladderResonance * outputGain))
        : 0.0f;
    s.outputGain = outputGain;
    s.thresholdFraction = x;
    return s;
}

//==============================================================================

struct MultiModeSettings
{
    double prewarpedCorner;   // TBMultiModeFilter::setPolePair, g
    double damping;           // TBMultiModeFilter::setPolePair, zeta
    float outputGain;
};

inline MultiModeSettings multiModeLegacyToAccurate(float cutoffHz, float resonance, double sampleRate) noexcept
{
    const float clampedHz = std::max(20.0f, std::min(20000.0f, cutoffHz));
    const float normalized = std::min(clampedHz / static_cast<float>(std::max(1.0f, sampleRate)), 0.125f);
    const double f = std::min(2.0f * std::sin(static_cast<float>(pi) * normalized), 0.8f);
    const double q = std::max(0.5f, 2.0f - std::min(std::max(0.0f, std::min(1.0f, resonance)), 0.95f) * 1.5f);

    const double margin = std::sqrt(std::max(1.0e-12f, 4.0f - 2.0f * f * q - f * f));

    return { f / margin, q / margin, static_cast<float>(std::sqrt(q)) };
}

inline float applyMultiMode(TBMultiModeFilter& filter, float cutoffHz, float resonance,
                            double sampleRate, bool legacy) noexcept
{
    if (legacy)
    {
        filter.clearPolePair();
        filter.setCutoff(cutoffHz);
        filter.setResonance(resonance);
        return 1.0f;
    }
    const auto settings = multiModeLegacyToAccurate(cutoffHz, resonance, sampleRate);
    filter.setPolePair(settings.prewarpedCorner, settings.damping);
    return settings.outputGain;
}

} // namespace FilterRetune
} // namespace Tweakbench
