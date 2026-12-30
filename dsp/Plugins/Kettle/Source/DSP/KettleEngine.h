// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBPlateReverb.h"

class KettleEngine
{
public:
    void prepare(double sampleRate, float initialSteam)
    {
        reverb.setSampleRate(sampleRate);
        reverb.reset();
        smoothedSteam.reset(sampleRate, 0.02f);  // 20ms smoothing
        smoothedSteam.setCurrentAndTargetValue(initialSteam);
    }

    void releaseResources() { reverb.reset(); }

    /** steam 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetSteam)
    {
        smoothedSteam.setTargetValue(targetSteam);

        if (targetSteam < 0.001f && !smoothedSteam.isSmoothing()) return;

        for (int i = 0; i < numSamples; ++i)
        {
            float steam = smoothedSteam.getNextValue();

            // Steam controls both mix and decay
            // Push harder in the last 10% for more intensity
            float steamCurved = steam;
            if (steam > 0.9f)
            {
                float excess = (steam - 0.9f) / 0.1f;
                steamCurved = 0.9f + excess * excess * 0.1f + excess * 0.15f;
            }
            reverb.setAmount(std::min(1.0f, steamCurved * 1.1f));
            reverb.setDecay(std::min(1.0f, steamCurved * 1.15f));

            float outL, outR;
            reverb.process(left[i], right[i], outL, outR);
            left[i] = outL;
            right[i] = outR;
        }
    }

private:
    juce::SmoothedValue<float> smoothedSteam;
    Tweakbench::TBPlateReverb reverb;
};
