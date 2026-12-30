// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBFreezeBuffer.h"

class IceboxEngine
{
public:
    static constexpr float kHoldAt = 0.90f;
    static constexpr float kReleaseAt = 0.86f;

    void prepare(double newSampleRate, float initialFrost)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        cloud.prepare(sampleRate, 2.3f);
        cloud.setSeed(0x49434542u);   // "ICEB"
        smoothedFrost.reset(sampleRate, 0.05f);
        smoothedFrost.setCurrentAndTargetValue(initialFrost);
        levelRelease = static_cast<float>(std::exp(-1.0f / (0.15f * sampleRate)));
        clearTracking();
    }

    void releaseResources()
    {
        cloud.reset();
        clearTracking();
    }

    bool isHolding() const noexcept { return cloud.isFrozen(); }

    /** frost 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetFrost)
    {
        smoothedFrost.setTargetValue(targetFrost);

        for (int i = 0; i < numSamples; ++i)
        {
            const float frost = smoothedFrost.getNextValue();
            const float inL = left[i];
            const float inR = right[i];
            trackInput(std::max(std::abs(inL), std::abs(inR)));

            if (controlCountdown <= 0)
            {
                updateCloud(frost);
                controlCountdown = kControlInterval;
            }
            --controlCountdown;

            if (frost <= 0.0f)
            {
                cloud.recordOnly(inL, inR);
                continue;
            }

            float wetL = 0.0f, wetR = 0.0f;
            cloud.process(inL, inR, wetL, wetR);

            const float creep = std::min(1.0f, frost / kReleaseAt);
            const float hold = std::max(0.0f, (frost - kHoldAt) / (1.0f - kHoldAt));
            const float wetGain = 1.15f * std::pow(creep, 1.2f);
            // Until there is something to hold, 100 % must not mean silence.
            const float dryOut = cloud.isFrozen() ? hold : 0.0f;
            dryDuck += (dryOut - dryDuck) * 0.002f;
            const float dryGain = (1.0f - 0.35f * creep) * (1.0f - dryDuck);

            left[i] = inL * dryGain + wetL * wetGain;
            right[i] = inR * dryGain + wetR * wetGain;
        }
    }

private:
    static constexpr int kControlInterval = 32;
    static constexpr float kRegionSeconds = 1.5f;

    void clearTracking()
    {
        level = 0.0f;
        heard = 0.0f;
        dryDuck = 0.0f;
        controlCountdown = 0;
    }

    /** Seconds of recent signal, so a freeze never locks onto silence: a
        project that opens at 100 %, or a knob slammed up in a gap, waits until
        there is a moment worth keeping. */
    void trackInput(float magnitude) noexcept
    {
        level = std::max(magnitude, level * levelRelease);
        const float step = 1.0f / static_cast<float>(sampleRate);
        heard = std::clamp(heard + (level > 0.003f ? step : -step), 0.0f, kRegionSeconds);
    }

    void updateCloud(float frost) noexcept
    {
        const float creep = std::min(1.0f, frost / kReleaseAt);
        cloud.setRegionSeconds(0.45f + (kRegionSeconds - 0.45f) * creep);
        cloud.setDensity(12.0f + 8.0f * creep);
        cloud.setGrainMs(130.0f + 230.0f * creep);
        cloud.setSpray(0.4f + 0.6f * creep);
        cloud.setStereoSpread(0.2f + 0.6f * creep);

        if (cloud.isFrozen())
        {
            if (frost < kReleaseAt)
                cloud.setFrozen(false);
        }
        else if (frost >= kHoldAt && heard >= 0.6f * kRegionSeconds)
        {
            cloud.setFrozen(true);
        }
    }

    double sampleRate = 44100.0f;
    Tweakbench::TBFreezeBuffer cloud;
    juce::SmoothedValue<float> smoothedFrost;
    float levelRelease = 0.999f;
    float level = 0.0f;
    float heard = 0.0f;
    float dryDuck = 0.0f;
    int controlCountdown = 0;
};
