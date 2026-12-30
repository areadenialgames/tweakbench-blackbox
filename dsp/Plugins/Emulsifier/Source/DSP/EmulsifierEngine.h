// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

class EmulsifierEngine
{
public:
    void prepare(double newSampleRate, float initialBlend)
    {
        sampleRate = newSampleRate;
        // Max 1 second delay
        auto maxSamples = static_cast<size_t>(newSampleRate * 0.45f);
        delayBufferL.resize(maxSamples, 0.0f);
        delayBufferR.resize(maxSamples, 0.0f);
        writePos = 0;
        feedbackL = feedbackR = 0.0f;
        smoothedBlend.reset(newSampleRate, 0.05f);  // 50ms smoothing for delay
        smoothedBlend.setCurrentAndTargetValue(initialBlend);
        currentDelaySamples = 100.0f * static_cast<float>(newSampleRate) / 1000.0f;  // Initial 100ms
    }

    void releaseResources()
    {
        std::fill(delayBufferL.begin(), delayBufferL.end(), 0.0f);
        std::fill(delayBufferR.begin(), delayBufferR.end(), 0.0f);
    }

    /** blend 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetBlend)
    {
        smoothedBlend.setTargetValue(targetBlend);

        if (targetBlend < 0.001f && !smoothedBlend.isSmoothing()) return;
        if (delayBufferL.empty()) return;

        int bufSize = static_cast<int>(delayBufferL.size());

        // Delay time smoothing coefficient (for interpolated read position)
        float delaySmooth = 0.001f;  // Very smooth delay time changes

        for (int i = 0; i < numSamples; ++i)
        {
            float blend = smoothedBlend.getNextValue();

            // Blend controls: delay time (100ms to 400ms), feedback, and mix
            float blendCurved = std::sqrt(blend);
            float delayMs = 100.0f + blendCurved * 300.0f;
            float feedback = blendCurved * 0.65f;
            float wetMix = 0.3f + blend * 0.5f;

            float targetDelaySamples = delayMs * static_cast<float>(sampleRate) / 1000.0f;
            targetDelaySamples = std::min(targetDelaySamples, static_cast<float>(bufSize) - 1.0f);

            // Smooth delay time changes to avoid clicks
            currentDelaySamples += delaySmooth * (targetDelaySamples - currentDelaySamples);

            // Interpolated read from delay buffer
            float readPosF = static_cast<float>(writePos) - currentDelaySamples;
            if (readPosF < 0.0f) readPosF += static_cast<float>(bufSize);

            int readPos0 = static_cast<int>(readPosF);
            int readPos1 = (readPos0 + 1) % bufSize;
            float frac = readPosF - static_cast<float>(readPos0);

            float delayedL = delayBufferL[static_cast<size_t>(readPos0)] * (1.0f - frac) + delayBufferL[static_cast<size_t>(readPos1)] * frac;
            float delayedR = delayBufferR[static_cast<size_t>(readPos0)] * (1.0f - frac) + delayBufferR[static_cast<size_t>(readPos1)] * frac;

            float inputL = left[i] + feedbackL * feedback;
            float inputR = right[i] + feedbackR * feedback;

            delayBufferL[static_cast<size_t>(writePos)] = std::tanh(inputL);
            delayBufferR[static_cast<size_t>(writePos)] = std::tanh(inputR);

            feedbackL = delayedL;
            feedbackR = delayedR;

            left[i] = left[i] * (1.0f - wetMix) + delayedL * wetMix;
            right[i] = right[i] * (1.0f - wetMix) + delayedR * wetMix;

            writePos = (writePos + 1) % bufSize;
        }
    }

private:
    double sampleRate = 44100.0f;
    std::vector<float> delayBufferL, delayBufferR;
    int writePos = 0;
    float feedbackL = 0.0f, feedbackR = 0.0f;
    juce::SmoothedValue<float> smoothedBlend;
    float currentDelaySamples = 0.0f;  // For interpolated delay time
};
