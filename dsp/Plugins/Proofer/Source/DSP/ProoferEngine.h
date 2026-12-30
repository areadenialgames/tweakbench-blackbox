// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
// The reverb is Pollen's CLOUD stage: a change there changes Proofer too.
#include "../../../Pollen/Source/DSP/PollenCloud.h"

class ProoferEngine
{
public:
    void prepare(double newSampleRate, float initialRise)
    {
        const double sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        cloud.prepare(sampleRate);
        smoothedRise.reset(sampleRate, 0.05f);
        smoothedRise.setCurrentAndTargetValue(initialRise);
        controlCountdown = 0;
        idle = true;
    }

    void releaseResources()
    {
        cloud.reset();
        controlCountdown = 0;
        idle = true;
    }

    /** rise 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetRise)
    {
        smoothedRise.setTargetValue(targetRise);
        if (targetRise < 0.001f && !smoothedRise.isSmoothing())
        {
            // Empty the tank once, or the old tail would come back with the knob.
            if (!idle)
                releaseResources();
            return;
        }
        idle = false;

        for (int i = 0; i < numSamples; ++i)
        {
            const float rise = smoothedRise.getNextValue();
            if (controlCountdown <= 0)
            {
                cloud.update(settingsFor(rise), kControlInterval);
                controlCountdown = kControlInterval;
            }
            --controlCountdown;

            float wetL = 0.0f, wetR = 0.0f;
            cloud.process(left[i], right[i], wetL, wetR);

            const float dry = 1.0f - 0.55f * rise * rise;
            const float wet = 1.1f * std::pow(rise, 0.7f);
            left[i] = left[i] * dry + ceiling(wetL * wet);
            right[i] = right[i] * dry + ceiling(wetR * wet);
        }
    }

private:
    static constexpr int kControlInterval = 32;

    /** Transparent below 0.6, then bends: a stacked shimmer cannot jump out. */
    static float ceiling(float x) noexcept
    {
        const float magnitude = std::abs(x);
        if (magnitude <= 0.6f)
            return x;
        const float bent = 0.6f + 0.4f * std::tanh((magnitude - 0.6f) / 0.4f);
        return x < 0.0f ? -bent : bent;
    }

    static Pollen::Cloud::Settings settingsFor(float rise) noexcept
    {
        const float climb = std::clamp((rise - 0.3f) / 0.7f, 0.0f, 1.0f);
        Pollen::Cloud::Settings s;
        s.attack = 0.1f + 0.45f * climb;
        s.size = 0.4f + 0.5f * rise;
        s.decaySeconds = 0.9f * std::pow(9.0f, rise);
        s.dampHz = 6000.0f + 3500.0f * climb;
        s.lowMult = 1.0f - 0.35f * climb;   // keep the bottom clear under the octaves
        s.highMult = 0.6f + 0.25f * climb;
        s.balance = 0.6f + 0.3f * rise;
        s.diffusion = 0.75f;
        s.preDelayMs = 12.0f;
        s.modDepth = 0.25f + 0.35f * climb;
        s.modRateHz = 0.5f;
        s.shimmer = 0.95f * std::pow(climb, 0.8f);
        s.shimmerA = 12.0f;
        return s;
    }

    Pollen::Cloud cloud;
    juce::SmoothedValue<float> smoothedRise;
    int controlCountdown = 0;
    bool idle = true;
};
