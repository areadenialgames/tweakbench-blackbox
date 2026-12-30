// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBBitcrusher.h"

class GrinderEngine
{
public:

    void prepare(double sampleRate, float initialGrit, double rampSeconds = 0.03f)
    {
        smoothedGrit.reset(sampleRate, rampSeconds);
        smoothedGrit.setCurrentAndTargetValue(initialGrit);
    }

    void releaseResources() {}   // the crusher holds no tail

    /** grit 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetGrit)
    {
        smoothedGrit.setTargetValue(targetGrit);

        if (targetGrit < 0.001f && !smoothedGrit.isSmoothing()) return;

        for (int i = 0; i < numSamples; ++i)
        {
            float grit = smoothedGrit.getNextValue();

            // Use exponential curve so effect is more noticeable earlier
            float crushAmount = std::pow(grit, 0.4f);
            crusher.setCrush(crushAmount);

            // Process single sample
            left[i] = crusher.processSample(left[i]);
            right[i] = crusher.processSample(right[i]);
        }
    }

private:
    Tweakbench::TBBitcrusher crusher;
    juce::SmoothedValue<float> smoothedGrit;
};
