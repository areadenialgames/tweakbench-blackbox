// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>

namespace Throb
{

/**
 * ThrobTransientDetector - fires once per onset in an audio signal.
 *
 * Two envelope followers watch the rectified input: a fast one that jumps with
 * a hit, and a slow one that settles on the programme level. An onset is the
 * fast envelope clearing the slow one by a ratio, above an absolute floor, and
 * outside a hold-off window. Comparing against the slow envelope rather than a
 * fixed threshold is what lets one SENS setting follow a kick through a quiet
 * verse and a loud drop.
 *
 * Zero latency: the trigger lands on the sample that crosses, which is within
 * a millisecond of the onset. There is deliberately no lookahead in v1.
 */
class ThrobTransientDetector
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        fastAttack = coefficientFor(0.0004f);
        fastRelease = coefficientFor(0.015f);
        slowAttack = coefficientFor(0.030f);
        slowRelease = coefficientFor(0.250f);
        reset();
    }

    void reset() noexcept
    {
        fastEnvelope = 0.0f;
        slowEnvelope = 0.0f;
        holdOffSamples = 0;
    }

    /** 0 = only the hardest hits, 1 = nearly anything. */
    void setSensitivity(float sensitivity) noexcept
    {
        sensitivity = std::clamp(sensitivity, 0.0f, 1.0f);
        ratio = 3.2f - 2.05f * sensitivity;                          // 3.2 .. 1.15
        floorLevel = std::pow(10.0f, (-18.0f - 38.0f * sensitivity) / 20.0f); // -18 .. -56 dBFS
    }

    /** Minimum gap between triggers. */
    void setHoldOffSeconds(double seconds) noexcept
    {
        holdOffLength = std::max(1, static_cast<int>(seconds * sampleRate));
    }

    /** Feed one mono sample; true on the sample an onset is detected. */
    bool process(float sample) noexcept
    {
        const float level = std::abs(sample);

        fastEnvelope += (level - fastEnvelope) * (level > fastEnvelope ? fastAttack : fastRelease);
        slowEnvelope += (level - slowEnvelope) * (level > slowEnvelope ? slowAttack : slowRelease);

        if (holdOffSamples > 0)
        {
            --holdOffSamples;
            return false;
        }

        if (fastEnvelope > floorLevel && fastEnvelope > slowEnvelope * ratio)
        {
            holdOffSamples = holdOffLength;
            return true;
        }
        return false;
    }

private:
    float coefficientFor(double seconds) const noexcept
    {
        return static_cast<float>(1.0f - std::exp(-1.0f / (seconds * sampleRate)));
    }

    double sampleRate = 44100.0f;
    float fastAttack = 0.05f, fastRelease = 0.0015f;
    float slowAttack = 0.00075f, slowRelease = 0.00009f;
    float fastEnvelope = 0.0f, slowEnvelope = 0.0f;
    float ratio = 2.2f;
    float floorLevel = 0.015f;
    int holdOffLength = 2205;
    int holdOffSamples = 0;
};

} // namespace Throb
