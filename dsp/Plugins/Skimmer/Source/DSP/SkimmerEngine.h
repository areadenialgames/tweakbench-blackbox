// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBPlateReverb.h"
// The filter is Throb's: a change there changes Skimmer too.
#include "../../../Throb/Source/DSP/ThrobFilter.h"

class SkimmerEngine
{
public:
    void prepare(double newSampleRate, float initialSkim)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        for (auto* filter : { &first, &second })
        {
            filter->prepare(sampleRate);
            filter->setType(Throb::ThrobFilter::Type::highPass);
        }
        plate.setSampleRate(sampleRate);
        smoothedSkim.reset(sampleRate, 0.02f);
        smoothedSkim.setCurrentAndTargetValue(initialSkim);
        clear();
    }

    void releaseResources() { clear(); }

    /** The corner at a knob position. */
    static float cutoffHz(float skim) noexcept { return 25.0f * std::pow(140.0f, skim); }

    /** skim 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetSkim)
    {
        smoothedSkim.setTargetValue(targetSkim);
        if (targetSkim < 0.001f && !smoothedSkim.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        idle = false;

        for (int i = 0; i < numSamples; ++i)
        {
            const float skim = smoothedSkim.getNextValue();
            const float hz = cutoffHz(skim);
            first.setParameters(hz, 0.0f);
            second.setParameters(hz, 0.12f + 0.33f * skim);

            const float dryL = left[i], dryR = right[i];
            float l = second.process(0, first.process(0, dryL));
            float r = second.process(1, first.process(1, dryR));

            const float steam = smooth((skim - 0.35f) / 0.65f);
            plate.setAmount(1.0f);
            plate.setDecay(0.35f + 0.45f * steam);
            float wetL = 0.0f, wetR = 0.0f;
            plate.process(l * steam, r * steam, wetL, wetR);

            // What is left comes forward as the bottom goes.
            const float lift = 1.0f + 0.7f * skim * skim;
            l = std::tanh((l * (1.0f - 0.25f * steam) + wetL * 0.8f) * lift);
            r = std::tanh((r * (1.0f - 0.25f * steam) + wetR * 0.8f) * lift);

            const float wet = smooth(skim / 0.04f);
            left[i] = dryL + (l - dryL) * wet;
            if (right != left)
                right[i] = dryR + (r - dryR) * wet;
        }
    }

private:
    void clear()
    {
        first.reset();
        second.reset();
        plate.reset();
        idle = true;
    }

    static float smooth(float x) noexcept
    {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    double sampleRate = 44100.0f;
    Throb::ThrobFilter first, second;
    Tweakbench::TBPlateReverb plate;
    juce::SmoothedValue<float> smoothedSkim;
    bool idle = true;
};
