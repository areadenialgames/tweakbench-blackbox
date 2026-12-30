// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace Throb
{

/**
 * ThrobFilter - stereo zero-delay-feedback state-variable filter (the
 * Zavalishin / Cytomic trapezoidal form).
 *
 * Chosen over the shared TBMultiModeFilter because Throb sweeps the cutoff at
 * audio-adjacent rates with a drawn curve: the ZDF form stays stable and keeps
 * its tuning under fast modulation where a Chamberlin SVF does not. Both
 * channels share one set of coefficients.
 */
class ThrobFilter
{
public:
    enum class Type : int { lowPass = 0, highPass, bandPass };

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        lastCutoff = -1.0f;
        lastResonance = -1.0f;
        reset();
    }

    void reset() noexcept
    {
        for (auto& channel : state)
            channel = {};
    }

    void setType(Type newType) noexcept { type = newType; }

    /** cutoff in Hz, resonance 0..1. Cheap to call every sample: the tan() is
        only recomputed when either value has actually moved. */
    void setParameters(float cutoffHz, float resonance) noexcept
    {
        cutoffHz = std::clamp(cutoffHz, 20.0f, static_cast<float>(sampleRate * 0.45f));
        resonance = std::clamp(resonance, 0.0f, 1.0f);

        if (std::abs(cutoffHz - lastCutoff) < 0.05f
            && std::abs(resonance - lastResonance) < 0.0005f)
            return;

        lastCutoff = cutoffHz;
        lastResonance = resonance;

        constexpr float pi = 3.14159265358979f;
        const float g = std::tan(pi * cutoffHz / static_cast<float>(sampleRate));
        // Q from a gentle 0.707 up to ~9.7, squared so the first half of the
        // knob stays musical.
        const float q = 0.707f + 9.0f * resonance * resonance;
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        // Trim the level as the peak grows so a resonant sweep does not jump
        // out of the mix.
        makeup = 1.0f / (1.0f + 0.9f * resonance * resonance);
    }

    float process(int channel, float input) noexcept
    {
        auto& s = state[static_cast<size_t>(channel & 1)];

        const float v3 = input - s.ic2;
        const float v1 = a1 * s.ic1 + a2 * v3;
        const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;

        float output = v2;                                   // low pass
        if (type == Type::highPass)
            output = input - k * v1 - v2;
        else if (type == Type::bandPass)
            output = k * v1;                                 // unity peak gain

        return output * makeup;
    }

private:
    struct ChannelState
    {
        float ic1 = 0.0f;
        float ic2 = 0.0f;
    };

    double sampleRate = 44100.0f;
    Type type = Type::lowPass;
    std::array<ChannelState, 2> state {};
    float lastCutoff = -1.0f, lastResonance = -1.0f;
    float k = 1.414f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float makeup = 1.0f;
};

} // namespace Throb
