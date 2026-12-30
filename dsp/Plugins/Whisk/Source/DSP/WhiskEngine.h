// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBChorus.h"

class WhiskEngine
{
public:

    void prepare(double sampleRate, float initialSwish, double rampSeconds = 0.03f)
    {
        chorus.setSampleRate(sampleRate);
        chorus.reset();
        smoothedSwish.reset(sampleRate, rampSeconds);
        smoothedSwish.setCurrentAndTargetValue(initialSwish);
    }

    void releaseResources() { chorus.reset(); }

    /** swish 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetSwish)
    {
        smoothedSwish.setTargetValue(targetSwish);

        if (targetSwish < 0.001f && !smoothedSwish.isSmoothing()) return;

        for (int i = 0; i < numSamples; ++i)
        {
            float swish = smoothedSwish.getNextValue();

            // Swish controls: amount, rate, and depth together
            chorus.setAmount(swish);
            chorus.setRate(swish);
            chorus.setDepth(swish);
            chorus.setDelay(0.3f + swish * 0.4f);

            float outL, outR;
            chorus.process(left[i], right[i], outL, outR);
            left[i] = outL;
            right[i] = outR;
        }
    }

private:
    Tweakbench::TBChorus chorus;
    juce::SmoothedValue<float> smoothedSwish;
};
